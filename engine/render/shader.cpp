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


// The file system Slang reads through, so that the bytes in a key are the bytes it compiled. It
// reads each file once and remembers what it gave.
struct Reader : ISlangFileSystem {
    explicit Reader(const disk::path& folder) : folder(folder) {}

    const disk::path& folder;
    Files files;

    // A file from the folder, as it was when first asked for.
    const std::optional<std::string>& read(const std::string& name) {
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
        bool ours = id == ISlangUnknown::getTypeGuid() || id == ISlangCastable::getTypeGuid() ||
                    id == ISlangFileSystem::getTypeGuid();
        return ours ? this : nullptr;
    }

    SlangResult queryInterface(const SlangUUID& id, void** out) override {
        *out = castAs(id);
        return *out ? SLANG_OK : SLANG_E_NO_INTERFACE;
    }

    // It lives on the stack and outlasts the session that reads through it, so nothing is counted.
    uint32_t addRef() override {
        return 1;
    }
    uint32_t release() override {
        return 1;
    }
};


// The key for what was made from these files. A length goes in front of each part, so that text
// can't move from the end of one into the start of the next and give the same key.
static std::string keyed(std::string_view kind, const std::string& file, const std::string& entry,
                         const Files& files) {
    std::string joined;
    auto add = [&](std::string_view part) {
        joined += std::format("{}:", part.size());
        joined += part;
    };

    add(std::to_string(revision));
    add(profile);
    add(file);
    add(entry);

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
static Result<std::vector<uint8_t>> compile(slang::IGlobalSession& global, Reader& reader,
                                            const std::string& file, const std::string& entry) {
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
    auto module =
        session->loadModuleFromSource(file.c_str(), file.c_str(), source, said.writeRef());
    if (!module) {
        return refusal(file, said);
    }

    ComPtr<slang::IEntryPoint> point;
    if (SLANG_FAILED(module->findEntryPointByName(entry.c_str(), point.writeRef()))) {
        auto detail = std::format(
            "{} has no entry point called {}. Mark the function with [shader(\"...\")].", file,
            entry);
        return Error{"invalid", file, detail, "", ""};
    }

    slang::IComponentType* parts[] = {module, point};
    ComPtr<slang::IComponentType> program;
    ComPtr<slang::IComponentType> linked;
    ComPtr<slang::IBlob> code;

    if (SLANG_FAILED(session->createCompositeComponentType(parts, std::size(parts),
                                                           program.writeRef(), said.writeRef())) ||
        SLANG_FAILED(program->link(linked.writeRef(), said.writeRef())) ||
        SLANG_FAILED(linked->getEntryPointCode(0, 0, code.writeRef(), said.writeRef()))) {
        return refusal(file, said);
    }

    auto bytes = static_cast<const uint8_t*>(code->getBufferPointer());
    return std::vector<uint8_t>(bytes, bytes + code->getBufferSize());
}


Shaders::Shaders(disk::path folder, Cache& cache) : folder(std::move(folder)), cache(cache) {}


// The shader from the cache, or compiled and kept. A cache that's busy, full or damaged only means
// compiling, so none of its errors come out of here.
Result<std::vector<uint8_t>> Shaders::find(std::string_view file, std::string_view entry) {
    std::string name(file);
    std::string point(entry);
    Files& last = tried[{name, point}];

    Reader reader(folder);
    const auto& main = reader.read(name);
    if (!main) {
        last = reader.files;
        auto detail = std::format("There's no shader of this name that can be read. Looked in {}.",
                                  platform::spell(folder));
        return Error{"notFound", name, detail, "", ""};
    }

    auto listKey = keyed("shaderlist", name, point, reader.files);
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

            auto kept = cache.find(keyed("shader", name, point, listed.files));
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

    auto code = compile(*global, reader, name, point);
    last = reader.files;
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
    cache.keep(keyed("shader", name, point, reader.files), code.value());
    cache.keep(listKey, std::vector<uint8_t>(written.begin(), written.end()));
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
