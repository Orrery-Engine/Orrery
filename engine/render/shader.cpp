// Finds a shader in the cache, or compiles it with Slang and keeps it.
//
// Two entries are kept. Only a compile finds out which files a shader includes, so one lists the
// files the last compile read, under a key made from the main file. The other holds the compiled
// shader, under a key made from the names and bytes of everything on that list. A second start
// reads the files and finds both without loading Slang.
#include "render/shader.h"

#include "core/json.h"
#include "core/platform.h"

#include <slang-com-helper.h>
#include <slang-com-ptr.h>
#include <slang-tag-version.h>
#include <slang.h>

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>

namespace orrery::render {

namespace disk = std::filesystem;

using Slang::ComPtr;
using Bytes = std::vector<uint8_t>;

// Shader model 6.5, the first with the ray queries that shadows are traced with.
constexpr const char* profile = "sm_6_5";

// Goes into both keys. Raise it when compile asks Slang for something else or cmake/deps.cmake pins
// another DXC, as either can change the DXIL and Slang's version says nothing of it.
constexpr int revision = 1;


// A file's bytes, or nothing when there's none to read.
static std::optional<std::string> slurp(const disk::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }

    return std::string(std::istreambuf_iterator<char>(in), {});
}


// A file's bytes as Slang takes them. It makes no blob of no bytes, and an empty line compiles to
// what an empty file does.
static ISlangBlob* blob(const std::string& text) {
    if (text.empty()) {
        return slang_createBlob("\n", 1);
    }

    return slang_createBlob(text.data(), text.size());
}


bool inside(std::string_view name) {
    // A colon is a drive or a hidden stream. A slash in front starts at the top of a drive or names
    // another machine.
    if (name.find(':') != name.npos || name.starts_with('/') || name.starts_with('\\')) {
        return false;
    }

    int depth = 0;
    size_t start = 0;
    while (start < name.size()) {
        size_t end = std::min(name.find_first_of("/\\", start), name.size());
        auto part = name.substr(start, end - start);
        start = end + 1;

        if (part == "..") {
            depth--;
        } else if (!part.empty() && part != ".") {
            // Windows drops a dot or a space from the end of a name, so ".. " is read as "..".
            if (part.ends_with('.') || part.ends_with(' ')) {
                return false;
            }
            depth++;
        }

        // Out of the folder, even if a later part would lead back in.
        if (depth < 0) {
            return false;
        }
    }

    return true;
}


// The file system Slang reads through, so that the bytes in a key are the bytes it compiled. It
// reads each file once and remembers what it gave. A name that leads out of the folder is neither
// opened nor remembered as a file, only noted as refused.
struct Reader : ISlangFileSystem {
    explicit Reader(const disk::path& folder) : folder(folder) {}

    const disk::path& folder;
    Files files;
    std::optional<std::string> outside; // the first name that was refused

    // A file from the folder, as it was when first asked for.
    const std::optional<std::string>& read(const std::string& name) {
        if (!inside(name)) {
            static const std::optional<std::string> nothing;
            if (!outside) {
                outside = name;
            }
            return nothing;
        }

        auto found = files.find(name);
        if (found == files.end()) {
            found = files.emplace(name, slurp(folder / name)).first;
        }

        return found->second;
    }

    SlangResult loadFile(const char* path, ISlangBlob** out) override {
        const auto& text = read(path);
        if (!text) {
            return SLANG_E_NOT_FOUND;
        }

        *out = blob(*text);
        return SLANG_OK;
    }

    void* castAs(const SlangUUID& id) override {
        bool base = id == ISlangUnknown::getTypeGuid() || id == ISlangCastable::getTypeGuid();
        bool ours = base || id == ISlangFileSystem::getTypeGuid();
        return ours ? this : nullptr;
    }

    SlangResult queryInterface(const SlangUUID& id, void** out) override {
        *out = castAs(id);
        return *out ? SLANG_OK : SLANG_E_NO_INTERFACE;
    }

    // It lives on the stack and outlasts the session that reads through it, so nothing is counted.
    uint32_t addRef() override { return 1; }
    uint32_t release() override { return 1; }
};


// The key for what was made from these files. A length goes in front of each part, so that text
// can't move from the end of one into the start of the next and give the same key.
static std::string keyed(std::string_view kind, const Asked& shader, const Files& files) {
    std::string joined;
    auto add = [&](std::string_view part) {
        joined += std::format("{}:", part.size());
        joined += part;
    };

    add(std::to_string(revision));
    add(profile);
    add(shader.first);
    add(shader.second);

    for (const auto& [name, text] : files) {
        add(name);
        joined += text ? '+' : '-';
        add(text.value_or(""));
    }

    auto bytes = reinterpret_cast<const uint8_t*>(joined.data());
    return key(kind, SLANG_TAG_VERSION, {bytes, joined.size()});
}


// A compile's failure, in the compiler's words, with the place of the first mistake said up front.
static Error refusal(const std::string& file, slang::IBlob* said) {
    std::string detail = "Slang gave no reason.";
    if (said) {
        detail = {static_cast<const char*>(said->getBufferPointer()), said->getBufferSize()};
    }

    // Slang starts each complaint on a line of its own, and gives a warning a place as it does an
    // error, so the search begins at the first error.
    auto first = detail.starts_with("error[") ? 0 : detail.find("\nerror[");

    // Slang writes a place as " --> name:line:column". It's read from the end, as a name given as a
    // full path has a colon of its own.
    std::string_view arrow = " --> ";
    auto start = detail.find(arrow, first);
    if (start != std::string::npos) {
        start += arrow.size();
        auto place = detail.substr(start, detail.find('\n', start) - start);

        auto column = place.rfind(':');
        auto line = place.rfind(':', column - 1);
        auto name = place.substr(0, line);
        auto number = place.substr(line + 1, column - line - 1);

        detail = std::format("{}, line {}.\n{}", name, number, detail);
    }

    return {"invalid", file, detail, "", ""};
}


// Compiles one entry point of a file the reader has already read.
static Result<Bytes> compile(slang::IGlobalSession& global, Reader& reader, const Asked& shader) {
    const auto& [file, entry] = shader;

    slang::TargetDesc target;
    target.format = SLANG_DXIL;
    target.profile = global.findProfile(profile);

    slang::SessionDesc description;
    description.targets = &target;
    description.targetCount = 1;
    description.fileSystem = &reader;

    ComPtr<slang::ISession> session;
    if (SLANG_FAILED(global.createSession(description, session.writeRef()))) {
        return refusal(file, nullptr);
    }

    ComPtr<ISlangBlob> source(Slang::INIT_ATTACH, blob(*reader.read(file)));

    ComPtr<slang::IBlob> said;
    auto path = file.c_str();
    auto module = session->loadModuleFromSource(path, path, source, said.writeRef());
    if (!module) {
        return refusal(file, said);
    }

    ComPtr<slang::IEntryPoint> point;
    if (SLANG_FAILED(module->findEntryPointByName(entry.c_str(), point.writeRef()))) {
        auto advice = "Mark the function with [shader(\"...\")].";
        auto detail = std::format("{} has no entry point called {}. {}", file, entry, advice);
        return Error{"invalid", file, detail, "", ""};
    }

    slang::IComponentType* parts[] = {module, point};
    ComPtr<slang::IComponentType> program;
    ComPtr<slang::IComponentType> linked;
    ComPtr<slang::IBlob> code;

    auto whole = program.writeRef();
    auto composed = session->createCompositeComponentType(parts, 2, whole, said.writeRef());
    if (SLANG_FAILED(composed) || SLANG_FAILED(program->link(linked.writeRef(), said.writeRef())) ||
        SLANG_FAILED(linked->getEntryPointCode(0, 0, code.writeRef(), said.writeRef()))) {
        return refusal(file, said);
    }

    auto bytes = static_cast<const uint8_t*>(code->getBufferPointer());
    return Bytes(bytes, bytes + code->getBufferSize());
}


Shaders::Shaders(disk::path folder, Cache& cache) : folder(std::move(folder)), cache(cache) {}


// The shader from the cache, or compiled and kept. A cache that's busy, full or damaged only means
// compiling, so none of its errors come out of here.
Result<Bytes> Shaders::find(std::string_view file, std::string_view entry) {
    std::string name(file);
    Asked asked{name, entry};
    Files& last = tried[asked];

    Reader reader(folder);
    const auto& main = reader.read(name);
    if (!main) {
        last = reader.files;
        auto looked = platform::spell(folder);
        auto detail = std::format("There's no shader called {} to read. "
                                  "Looked in {}.",
                                  name, looked);
        return Error{"notFound", name, detail, "", ""};
    }

    auto listKey = keyed("shaderlist", asked, reader.files);
    auto list = cache.find(listKey);
    if (list.ok()) {
        auto names = parse(std::string(list.value().begin(), list.value().end()));
        if (names.ok()) {
            // Apart from the reader above, as a file on an old list may no longer be included.
            Reader listed(folder);
            listed.files = reader.files;
            for (const auto& each : names.value().asList()) {
                listed.read(each.asText());
            }

            auto kept = cache.find(keyed("shader", asked, listed.files));
            if (kept.ok()) {
                last = listed.files;
                return kept;
            }
        }
    }

    if (!global) {
        slang::IGlobalSession* made = nullptr;
        if (SLANG_FAILED(slang::createGlobalSession(&made))) {
            return Error{"invalid", name, "Slang couldn't start.", "", ""};
        }

        global = {made, [](slang::IGlobalSession* session) { session->release(); }};
    }

    auto code = compile(*global, reader, asked);
    last = reader.files;

    // Said in place of Slang's words, which only have it that the file couldn't be opened.
    if (reader.outside) {
        auto detail = std::format("{} leads to an include of {}, which is outside the shaders "
                                  "folder. An include has to stay in the shaders folder.",
                                  name, *reader.outside);
        return Error{"invalid", name, detail, "", ""};
    }

    if (!code.ok()) {
        return code;
    }

    Json::List names;
    for (const auto& each : reader.files) {
        names.push_back(each.first);
    }

    auto written = write(Json(std::move(names)));

    // The shader goes first, so that a list is never found without it. A refusal is let go, as the
    // bytes are in hand and the next start tries to keep them again.
    cache.keep(keyed("shader", asked, reader.files), code.value());
    cache.keep(listKey, Bytes(written.begin(), written.end()));
    return code;
}


// The files that have changed since they were last tried, each named once. It only reads.
std::vector<std::string> Shaders::stale() const {
    std::vector<std::string> names;

    for (const auto& [shader, files] : tried) {
        const auto& file = shader.first;
        auto changed = [&](const auto& each) { return slurp(folder / each.first) != each.second; };

        // The map is in order of file, so a file named for one entry point is the last one named.
        bool named = !names.empty() && names.back() == file;
        if (!named && std::ranges::any_of(files, changed)) {
            names.push_back(file);
        }
    }

    return names;
}

} // namespace orrery::render
