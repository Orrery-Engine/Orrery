# Stage 0 Foundation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the engine's foundation: the text project format, the hub that takes commands from many makers at once, the CLI, and a headless runner with deterministic replay, with no rendering.

**Architecture:** One static library (`engine`) holds everything. Three programs link it: `orrery-hub` holds a workspace's project state and serves commands over local HTTP, `orrery` is the CLI, and `orrery-run` runs the simulation on a fixed step. Every change, from any client, is a command applied by one function and validated against component descriptions. The hub writes one small JSON file per object after each command.

**Tech Stack:** C++20, MSVC from Visual Studio 2026, CMake 4.3 with Ninja, flecs (object storage), yyjson (JSON parsing), cpp-httplib (HTTP), enkiTS (jobs), doctest (unit tests), Tracy (profiling zones, off by default).

**Spec:** `docs/2026-12-24-engine-vision-and-design.md`. Read sections 6, 8 and 12 before starting any task.

**Name:** Orrery, chosen by the owner on 24 December 2026. An orrery is a clockwork model in which many parts move in step. The repository lives at `C:\Orrery`. In code the name is the lowercase token `orrery`: the C++ namespace, the three program names and the `.orrery` folder.

## Global Constraints

- C++20. No C++23 library features. Warnings are errors (`/W4 /WX`).
- Windows 11 first. Every Windows API call lives in `engine/core/windows.cpp` behind `engine/core/platform.h`. No other file includes `<windows.h>`.
- Dependencies come through CMake `FetchContent`, each pinned to a release tag and its commit hash. All must be MIT, BSD, zlib, Apache-2.0 or public domain.
- Before using any library call, look it up with Context7. Don't write library calls from memory.
- The hub listens on `127.0.0.1` only, and every request needs the bearer token from `.orrery/hub.json`.
- Spec rule 1, file format: one file per object, UTF-8, LF line endings, two-space indent, keys sorted bytewise at every level, one property per line, defaults omitted, a collection inside a file is a map keyed by ID and never a list.
- Spec rule 2: the hub, the CLI without a hub, and the file watcher all change the world through `Commands::apply` and nothing else.
- Spec rule 8: a read command changes no file and no state. Every failure is an `Error` with a `code` from this list: `notFound`, `unknown`, `mismatch`, `range`, `stale`, `cycle`, `taken`, `invalid`, `conflict`, `busy`.
- Spec rule 10 budgets for this stage: hub memory 200 MB of RAM, command round trip 1 ms median and 16.6 ms at the 99th percentile, headless runner start 300 ms to first tick, C++ rebuild after a one-file change 5 seconds. These are guesses until Task 16 measures them. If a first measurement misses, stop and report the numbers to the owner. Don't change a budget and don't restructure to chase one.
- The code follows `.claude/skills/how-we-write-code/SKILL.md`. Read it before the first task. Its main points: one-word names where one reads clearly and whole words always, PascalCase for classes and structs and camelCase with no underscores for everything else, a function or class only when it has earned its place, one topic per file, comments for why. JSON keys follow the same naming.
- Includes point one way: `core`, `describe`, `world`, `project`, `command`, `hub`. `sim` uses `world` and `command`.
- Every task's review reads the change against the "Reading it back" list in that page, and sends back a class that only passes calls along, an interface or template with one user, an option nobody asked for, or a file doing two jobs.
- Tests are named after what happens, for example `"setting a light's colour writes one line in its file"`.
- Positions and all simulation maths use `double`.
- Commit after each task with a plain-sentence message, and end it with the attribution line the session requires.

## Review Focus

Conditions the spec implies and a person would hit, most likely first. Each has a test in the task named.

1. A git checkout or merge changes hundreds of files while the hub is running. Expected: the hub applies every valid change, reports every invalid file, and keeps answering. (Task 12)
2. A person edits an object file in an editor that saves CRLF line endings or a byte order mark. Expected: the file loads, and the next write puts it back in canonical form. (Task 3, Task 6)
3. A second hub is started on a workspace that already has one. Expected: it exits with code 2 and names the running hub's process ID, and the first hub is unaffected. (Task 11)
4. The hub is killed halfway through writing a file. Expected: the object file is either the old version or the new one, never a partial file, and a leftover temporary file is removed on the next open. (Task 7)
5. A maker sends a command for an object another maker deleted a moment earlier. Expected: a `notFound` error, no crash, and no file recreated. (Task 9, Task 10)

## Not in this plan

- The MCP endpoint. The protocol changed in July 2026 (no initialize handshake, a new discovery method) and older clients still use the previous shape. It gets its own plan once this stage's `describe` command exists, since MCP will wrap it.
- A semantic merge driver for two makers editing different properties of the same object in separate workspaces. Git merges those when the lines aren't adjacent and conflicts when they are.
- Scripts, checks, rendering, the editor.

## File Structure

```text
CMakeLists.txt  CMakePresets.json  AGENTS.md  .gitignore  .gitattributes
cmake/deps.cmake            pinned dependencies
tools/dev.ps1               build, test and bench from a plain PowerShell
engine/pch.h
engine/core/                error.h  id.{h,cpp}  random.h  json.{h,cpp}  hash.h
                            jobs.{h,cpp}  platform.h  windows.cpp
engine/describe/            describe.{h,cpp}  builtin.{h,cpp}
engine/world/               world.{h,cpp}
engine/project/             files.{h,cpp}  project.{h,cpp}  migrate.{h,cpp}
                            validate.{h,cpp}  prefab.{h,cpp}
engine/command/             command.{h,cpp}
engine/hub/                 hub.{h,cpp}  notices.{h,cpp}  undo.{h,cpp}  server.{h,cpp}  watch.{h,cpp}
engine/sim/                 sim.{h,cpp}  replay.{h,cpp}  link.{h,cpp}  sample.{h,cpp}
apps/hub/main.cpp  apps/cli/main.cpp  apps/runner/main.cpp
tests/unit/*.cpp            one file per engine file, same name
tests/together/*.cpp        tests that start a hub or a runner
tests/merge.ps1  tests/cli.ps1
bench/bench.cpp
samples/minimal/            a project with one scene and three objects
docs/budgets.md             measured figures, written by Task 16
```

A project on disk:

```text
project.json                              {"name": "...", "v": 1}
settings/simulation.json                  {"seed": 1, "tickRate": 60, "v": 1}
scenes/<sceneId>/scene.json               {"id": "...", "name": "...", "v": 1}
scenes/<sceneId>/objects/<objectId>.json
prefabs/<prefabId>.json
.gitattributes                            *.json text eol=lf
.gitignore                                .orrery/
.orrery/hub.json                           {"pid": 0, "port": 0, "token": "..."}
```

Scene folders and object files are named by ID, so two makers creating things at once never pick the same file name.

---

### Task 1: Repository, build and conventions

**Files:**
- Create: `CMakeLists.txt`, `CMakePresets.json`, `cmake/deps.cmake`, `tools/dev.ps1`, `AGENTS.md`, `.gitignore`, `.gitattributes`, `engine/pch.h`, `engine/core/error.h`, `tests/unit/main.cpp`, `tests/unit/error.cpp`

**Interfaces:**
- Produces: CMake targets `engine` (static library), `tests` (doctest program), and later `orrery`, `orrery-hub`, `orrery-run`.
- Produces: `tools/dev.ps1 build`, `tools/dev.ps1 test [name]`, `tools/dev.ps1 bench [name]`. Each enters the Visual Studio developer shell first. `test` with no name builds and runs everything through `ctest`. `test <name>` builds, then runs `tests --source-file=*<name>.cpp`, or the script `tests/<name>.ps1` when one exists.
- Produces, in `engine/core/error.h`:

```cpp
namespace orrery {
struct Error { std::string code, path, detail, want, got; };
struct Ok {};
template <class T> class Result {
public:
    Result(T value); Result(Error error);
    bool ok() const; const T& value() const; T& value(); const Error& error() const;
};
}
```

- [ ] **Step 1: Initialise the repository**

Run `git init`, then set `.gitignore` to `build/` and `.orrery/`, and `.gitattributes` to `*.json text eol=lf`.

- [ ] **Step 2: Pin the dependencies in `cmake/deps.cmake`**

For each of flecs (`SanderMertens/flecs`), yyjson (`ibireme/yyjson`), cpp-httplib (`yhirose/cpp-httplib`), enkiTS (`dougbinks/enkiTS`), doctest (`doctest/doctest`) and Tracy (`wolfpld/tracy`), find the newest release tag with `git ls-remote --tags https://github.com/<repo>`, and declare it with `FetchContent_Declare(... GIT_TAG <commit hash> # <tag>)`. Tracy is fetched but its `TRACY_ENABLE` option stays off.

- [ ] **Step 3: Write the build files**

`CMakePresets.json` has one configure preset `dev`: generator `Ninja`, build type `RelWithDebInfo`, binary dir `build/dev`. `CMakeLists.txt` sets `CMAKE_CXX_STANDARD 20`, `/W4 /WX /permissive- /utf-8`, a precompiled header from `engine/pch.h` on `engine`, and `enable_testing()` with `add_test(NAME unit COMMAND tests)`. `tools/dev.ps1` runs `& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation` (with `$vs` found through `vswhere -latest -property installationPath`), then `cmake --preset dev` and `cmake --build --preset dev` for `build`, and `ctest --preset dev --output-on-failure` for `test`.

- [ ] **Step 4: Write `AGENTS.md`**

It holds the Global Constraints above word for word, the three `tools/dev.ps1` commands, the rule that a task is finished only when `tools/dev.ps1 test` passes, and pointers to the spec and to `.claude/skills/how-we-write-code/SKILL.md`. Add a `.clang-format` (LLVM base, four-space indent, 140 columns, `PointerAlignment: Left`), so layout is never a review topic.

- [ ] **Step 5: Write the failing test in `tests/unit/error.cpp`**

```cpp
TEST_CASE("a result holds either a value or an error") {
    orrery::Result<int> good(7);
    CHECK(good.ok());
    CHECK(good.value() == 7);
    orrery::Result<int> bad(orrery::Error{"notFound", "light.colour", "no such object", "", ""});
    CHECK_FALSE(bad.ok());
    CHECK(bad.error().code == "notFound");
    CHECK(bad.error().path == "light.colour");
}
```

- [ ] **Step 6: Run it and see it fail**

Run: `tools/dev.ps1 test`
Expected: the build fails with `Result` undefined.

- [ ] **Step 7: Implement `Result` in `engine/core/error.h`**

A `std::variant<T, Error>` underneath.

- [ ] **Step 8: Run the tests**

Run: `tools/dev.ps1 test`
Expected: `100% tests passed`.

- [ ] **Step 9: Commit**

```bash
git add -A
git commit -m "Set up the build, the conventions and the Result type"
```

---

### Task 2: IDs and random numbers

**Files:**
- Create: `engine/core/random.h`, `engine/core/id.h`, `engine/core/id.cpp`, `tests/unit/id.cpp`

**Interfaces:**
- Consumes: `Result`, `Error`.
- Produces:

```cpp
class Random {                       // PCG-XSH-RR 64/32
public:
    explicit Random(uint64_t seed);
    static Random fresh();           // seeded from the operating system
    uint32_t next();
    double unit();                   // 0 up to but not including 1
    uint64_t state() const;
};
struct Id {
    enum class Kind : uint8_t { object, scene, prefab };
    uint64_t bits = 0;               // top 4 bits the kind, low 60 random
    static Id make(Kind kind, Random& random);
    static Result<Id> parse(std::string_view text);
    std::string text() const;        // "e_" + 12 characters
    Kind kind() const;
    explicit operator bool() const;  // false for the empty ID
    auto operator<=>(const Id&) const = default;
};
```

The text form is a kind letter (`e` object, `s` scene, `p` prefab), an underscore, and 12 characters from `0123456789abcdefghjkmnpqrstvwxyz`.

- [ ] **Step 1: Write the failing tests in `tests/unit/id.cpp`**

```cpp
TEST_CASE("an object ID reads as e, an underscore and twelve characters") {
    orrery::Random random(1);
    auto text = orrery::Id::make(orrery::Id::Kind::object, random).text();
    CHECK(text.size() == 14);
    CHECK(text.substr(0, 2) == "e_");
    CHECK(text.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz", 2) == std::string::npos);
}
TEST_CASE("an ID survives being written and read back") {
    orrery::Random random(2);
    auto id = orrery::Id::make(orrery::Id::Kind::scene, random);
    CHECK(orrery::Id::parse(id.text()).value() == id);
    CHECK(id.kind() == orrery::Id::Kind::scene);
}
TEST_CASE("a malformed ID is refused as invalid") {
    for (auto text : {"", "e_", "e_7f3k2m9q", "x_7f3k2m9q4d1x", "e_7f3k2m9q4d1i", "e-7f3k2m9q4d1x"})
        CHECK(orrery::Id::parse(text).error().code == "invalid");
}
TEST_CASE("a million fresh IDs are all different") {
    auto random = orrery::Random::fresh();
    std::unordered_set<uint64_t> seen;
    for (int each = 0; each < 1000000; each++) seen.insert(orrery::Id::make(orrery::Id::Kind::object, random).bits);
    CHECK(seen.size() == 1000000);
}
TEST_CASE("the same seed gives the same numbers") {
    orrery::Random first(42), second(42), other(43);
    CHECK(first.next() == second.next());
    CHECK(first.state() == second.state());
    CHECK(first.next() != other.next());
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test id`
Expected: build fails, `Id` undefined.

- [ ] **Step 3: Implement `Random` and `Id`**

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test id`
Expected: all five pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Add permanent IDs and a seeded random source"
```

---

### Task 3: Canonical JSON

**Files:**
- Create: `engine/core/json.h`, `engine/core/json.cpp`, `engine/core/hash.h`, `tests/unit/json.cpp`

**Interfaces:**
- Produces:

```cpp
class Json;   // null, bool, int64_t, double, std::string, std::vector<Json>, std::map<std::string, Json>
              // Accessors: isNull/isBool/isInt/isNumber/isText/isList/isMap, asBool/asInt/asNumber/asText/asList/asMap,
              // has(key), operator[](key) for maps, operator[](index) for lists, and operator==
Result<Json> parse(std::string_view text);   // yyjson underneath
std::string write(const Json& value);        // the canonical form
uint64_t fnv(std::string_view bytes);        // FNV-1a, 64 bit
std::string hex(uint64_t value);             // 16 lowercase digits
```

Writing rules: two-space indent, LF, one trailing LF, keys in bytewise order, each map entry on its own line, an array of numbers on one line as `[1.2, 0.0, 2.1]`, any other array one element per line. An integer writes with no point. A double writes with the fewest digits that read back to the same value (`std::to_chars`). It writes in plain digits when its size is at least 1e-7 and under 1e21, so 100000 lumens is `100000.0` in a file somebody edits by hand, and with an exponent outside that range. `.0` is added when the plain form has no point. Negative zero writes as `0.0`.

Reading rules: a byte order mark and CRLF are accepted. A comment, a trailing comma or a duplicate key is `invalid`, with the line number in `detail`. `NaN`, `Infinity` and a number outside `double` are `range`. Text over 8 MiB is `invalid`.

- [ ] **Step 1: Write the failing tests in `tests/unit/json.cpp`**

```cpp
const char* lamp =
"{\n"
"  \"id\": \"e_7f3k2m9q4d1x\",\n"
"  \"light\": {\n"
"    \"colour\": [1.0, 0.72, 0.4]\n"
"  },\n"
"  \"name\": \"Lamp\",\n"
"  \"parent\": \"e_2b8d1x0c9k3m\",\n"
"  \"transform\": {\n"
"    \"position\": [1.2, 0.0, 2.1]\n"
"  },\n"
"  \"v\": 1\n"
"}\n";

TEST_CASE("writing sorts the keys and puts one property on each line") {
    auto loose = orrery::parse(R"({"v":1,"transform":{"position":[1.2,0,2.1]},"name":"Lamp",
        "parent":"e_2b8d1x0c9k3m","light":{"colour":[1,0.72,0.4]},"id":"e_7f3k2m9q4d1x"})");
    // The vectors are read as doubles by Task 4. Here the integers stay integers.
    CHECK(orrery::write(orrery::parse(lamp).value()) == lamp);
    CHECK(loose.ok());
}
TEST_CASE("a file saved with CRLF and a byte order mark still loads") {
    std::string windows = "\xEF\xBB\xBF{\r\n  \"v\": 1\r\n}\r\n";
    CHECK(orrery::write(orrery::parse(windows).value()) == "{\n  \"v\": 1\n}\n");
}
TEST_CASE("a comment or a trailing comma is refused with its line") {
    auto commented = orrery::parse("{\n  // lamp\n  \"v\": 1\n}\n");
    CHECK(commented.error().code == "invalid");
    CHECK(commented.error().detail.find("line 2") != std::string::npos);
    CHECK(orrery::parse("{\"v\": 1,}").error().code == "invalid");
    CHECK(orrery::parse("{\"v\": 1, \"v\": 2}").error().code == "invalid");
}
TEST_CASE("a number that is not finite is refused as out of range") {
    CHECK(orrery::parse("{\"x\": NaN}").error().code == "range");
    CHECK(orrery::parse("{\"x\": 1e999}").error().code == "range");
}
TEST_CASE("numbers keep their exact value and their kind") {
    CHECK(orrery::write(orrery::Json(1)) == "1\n");
    CHECK(orrery::write(orrery::Json(1.0)) == "1.0\n");
    CHECK(orrery::write(orrery::Json(0.1 + 0.2)) == "0.30000000000000004\n");
    CHECK(orrery::write(orrery::Json(-0.0)) == "0.0\n");
}
TEST_CASE("a name in any script comes back byte for byte") {
    std::string text = "{\n  \"name\": \"Lámpara 灯 🕯\"\n}\n";
    CHECK(orrery::write(orrery::parse(text).value()) == text);
}
TEST_CASE("text over eight mebibytes is refused") {
    CHECK(orrery::parse(std::string(8 * 1024 * 1024 + 1, ' ')).error().code == "invalid");
}
TEST_CASE("the hash of the same bytes is always the same") {
    CHECK(orrery::hex(orrery::fnv("")) == "cbf29ce484222325");
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test json`
Expected: build fails, `parse` undefined.

- [ ] **Step 3: Implement `Json`, `parse`, `write`, `fnv` and `hex`**

yyjson's reader has no duplicate-key check, so `parse` checks while it converts. Line numbers come from counting LF up to the byte offset yyjson reports.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test json`
Expected: all eight pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Read JSON strictly and write it in one canonical form"
```

---

### Task 4: Component descriptions

**Files:**
- Create: `engine/describe/describe.h`, `engine/describe/describe.cpp`, `engine/describe/builtin.h`, `engine/describe/builtin.cpp`, `tests/unit/describe.cpp`

**Interfaces:**
- Consumes: `Json`, `Result`, `Id`.
- Produces:

```cpp
struct Field {                                   // one field of a component
    enum class Kind { boolean, integer, number, text, vec2, vec3, vec4, quat, colour, ref, choice };
    std::string name;
    Kind kind;
    Json fallback;                               // the default, already normalised
    std::optional<double> least, most;
    std::vector<std::string> choices;
    std::string note;
    std::function<Json(const void*)> read;       // from a component in memory
    std::function<void(void*, const Json&)> write;
};
template <class T, class Member> Field field(std::string name, Member T::* member);   // kind, default and accessors from the member
struct Component {                               // the one description of a component
    std::string name, note;
    int version = 1;
    size_t size = 0, align = 0;
    std::vector<Field> fields;                   // sorted by name
    const Field* field(std::string_view name) const;
};
class Schema {                                   // every component the engine knows
public:
    template <class T> void add(std::string name, std::string note, std::vector<Field> fields);
    const Component* find(std::string_view name) const;
    std::vector<const Component*> all() const;   // sorted by name
};
Result<Json> check(const Field& field, const Json& given);   // validated and normalised
Json describe(const Component& component);
void builtin(Schema& schema);                    // registers transform and light

struct Transform { double position[3]{0, 0, 0}; double rotation[4]{0, 0, 0, 1}; double scale[3]{1, 1, 1}; };
struct Light { int kind = 0; double colour[3]{1, 1, 1}; double lumens = 800; };   // kind: point, spot, sun
```

`check` turns an integer given for a `number` or a vector into a double, so `[1, 0.72, 0.4]` normalises to `[1.0, 0.72, 0.4]`. The default of a field is read from a default-constructed `T`. The names `id`, `name`, `parent`, `prefab`, `overrides` and `v` can't be component names.

- [ ] **Step 1: Write the failing tests in `tests/unit/describe.cpp`**

```cpp
TEST_CASE("a vector of the right length is accepted and made of doubles") {
    orrery::Schema schema; orrery::builtin(schema);
    auto position = schema.find("transform")->field("position");
    CHECK(orrery::write(orrery::check(*position, orrery::parse("[1, 0, 2.5]").value()).value()) == "[1.0, 0.0, 2.5]\n");
    CHECK(orrery::check(*position, orrery::parse("[1, 2]").value()).error().code == "mismatch");
    CHECK(orrery::check(*position, orrery::parse("\"here\"").value()).error().code == "mismatch");
}
TEST_CASE("a value outside a field's range is refused") {
    orrery::Schema schema; orrery::builtin(schema);
    auto lumens = schema.find("light")->field("lumens");
    auto dark = orrery::check(*lumens, orrery::Json(-1));
    CHECK(dark.error().code == "range");
    CHECK(dark.error().want == "at least 0.0");
}
TEST_CASE("a choice outside the list is refused and the list is given") {
    orrery::Schema schema; orrery::builtin(schema);
    auto kind = schema.find("light")->field("kind");
    auto laser = orrery::check(*kind, orrery::Json("laser"));
    CHECK(laser.error().code == "mismatch");
    CHECK(laser.error().want == "point, spot or sun");
}
TEST_CASE("a description lists every field with its kind and default") {
    orrery::Schema schema; orrery::builtin(schema);
    CHECK(orrery::write(orrery::describe(*schema.find("light"))) ==
"{\n"
"  \"fields\": {\n"
"    \"colour\": {\n"
"      \"default\": [1.0, 1.0, 1.0],\n"
"      \"kind\": \"colour\"\n"
"    },\n"
"    \"kind\": {\n"
"      \"choices\": [\n"
"        \"point\",\n"
"        \"spot\",\n"
"        \"sun\"\n"
"      ],\n"
"      \"default\": \"point\",\n"
"      \"kind\": \"choice\"\n"
"    },\n"
"    \"lumens\": {\n"
"      \"default\": 800.0,\n"
"      \"kind\": \"number\",\n"
"      \"least\": 0.0\n"
"    }\n"
"  },\n"
"  \"name\": \"light\",\n"
"  \"v\": 1\n"
"}\n");
}
TEST_CASE("a component can't take a name the object file already uses") {
    orrery::Schema schema;
    struct Empty {};
    for (auto name : {"id", "name", "parent", "prefab", "overrides", "v"})
        CHECK_THROWS(schema.add<Empty>(name, "", {}));
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test describe`
Expected: build fails, `Schema` undefined.

- [ ] **Step 3: Implement the descriptions and the two built-in components**

`describe` leaves out `note` when it is empty. A reserved name is a programmer error, so `add` throws `std::logic_error`. A component is registered as a plain list, with no builder class:

```cpp
auto lumens = field("lumens", &Light::lumens);
lumens.least = 0;
schema.add<Light>("light", "", {field("colour", &Light::colour), field("kind", &Light::kind), lumens});
```

`field` works out the kind from the member's type. `Light::colour` and `Light::kind` need their kind and choices set the same way `least` is, since a `double[3]` could be a vector or a colour.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test describe`
Expected: all five pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Describe each component once, with validation and a schema"
```

---

### Task 5: The world

**Files:**
- Create: `engine/world/world.h`, `engine/world/world.cpp`, `tests/unit/world.cpp`

**Interfaces:**
- Consumes: `Schema`, `Component`, `Field`, `Id`, `Json`, `Result`.
- Produces:

```cpp
class World {                                       // one scene's objects, stored in flecs
public:
    explicit World(const Schema& schema);
    Result<Ok> create(Id id, std::string name, Id parent = {});   // taken, notFound (parent)
    bool has(Id id) const;
    std::vector<Id> destroy(Id id);                 // the object and everything under it, sorted
    std::string name(Id id) const;
    void rename(Id id, std::string name);
    Id parent(Id id) const;
    Result<Ok> reparent(Id id, Id parent);          // cycle, notFound
    Result<Ok> add(Id id, std::string_view component);       // unknown, notFound
    Result<Ok> remove(Id id, std::string_view component);
    std::vector<std::string> components(Id id) const;        // sorted
    Result<Json> get(Id id, std::string_view component, std::string_view field) const;
    Result<Ok> set(Id id, std::string_view component, std::string_view field, const Json& checked);
    template <class T> T* edit(Id id);              // typed access for systems, null when absent
    std::vector<Id> all() const;                    // sorted by ID
    std::vector<Id> children(Id id) const;          // sorted by ID
    size_t count() const;
};
uint64_t hash(const World& world);             // over every object in ID order
```

`set` takes a value that already passed `check`. `hash` is the `fnv` of every object's name, parent and component values written canonically in ID order, so two worlds holding the same objects hash the same whatever order they were built in.

- [ ] **Step 1: Write the failing tests in `tests/unit/world.cpp`**

```cpp
struct Fixture {
    orrery::Schema schema; orrery::Random random{7};
    Fixture() { orrery::builtin(schema); }
    orrery::Id fresh() { return orrery::Id::make(orrery::Id::Kind::object, random); }
};
TEST_CASE_FIXTURE(Fixture, "destroying an object destroys everything under it") {
    orrery::World world(schema);
    auto room = fresh(), lamp = fresh(), bulb = fresh();
    world.create(room, "Room"); world.create(lamp, "Lamp", room); world.create(bulb, "Bulb", lamp);
    CHECK(world.destroy(lamp).size() == 2);
    CHECK(world.has(room));
    CHECK_FALSE(world.has(bulb));
}
TEST_CASE_FIXTURE(Fixture, "an object can't be put under itself or its own child") {
    orrery::World world(schema);
    auto lamp = fresh(), bulb = fresh();
    world.create(lamp, "Lamp"); world.create(bulb, "Bulb", lamp);
    CHECK(world.reparent(lamp, bulb).error().code == "cycle");
    CHECK(world.reparent(lamp, lamp).error().code == "cycle");
}
TEST_CASE_FIXTURE(Fixture, "creating an object with an ID in use is refused") {
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp");
    CHECK(world.create(lamp, "Again").error().code == "taken");
}
TEST_CASE_FIXTURE(Fixture, "a field reads back as its default until it is set") {
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp"); world.add(lamp, "light");
    CHECK(world.get(lamp, "light", "lumens").value() == orrery::Json(800.0));
    world.set(lamp, "light", "lumens", orrery::Json(450.0));
    CHECK(world.edit<orrery::Light>(lamp)->lumens == 450.0);
    CHECK(world.get(lamp, "light", "mass").error().code == "unknown");
}
TEST_CASE_FIXTURE(Fixture, "two worlds with the same objects hash the same whatever the build order") {
    orrery::World first(schema), second(schema);
    auto lamp = fresh(), door = fresh();
    first.create(lamp, "Lamp"); first.create(door, "Door");
    second.create(door, "Door"); second.create(lamp, "Lamp");
    CHECK(orrery::hash(first) == orrery::hash(second));
    second.rename(door, "Gate");
    CHECK(orrery::hash(first) != orrery::hash(second));
}
TEST_CASE_FIXTURE(Fixture, "ten thousand objects list in ID order") {
    orrery::World world(schema);
    for (int each = 0; each < 10000; each++) world.create(fresh(), "Thing");
    auto all = world.all();
    CHECK(all.size() == 10000);
    CHECK(std::is_sorted(all.begin(), all.end()));
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test world`
Expected: build fails, `World` undefined.

- [ ] **Step 3: Implement `World` on flecs**

Each `Component` is registered as a flecs component by size and alignment. Parent and child use flecs's `ChildOf`. Keep a `std::map<Id, flecs entity>` for lookup and ordered listing. If flecs can't pass these six tests, stop and report which one and why. The spec names EnTT as the replacement, and that's the owner's call.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test world`
Expected: all six pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Store a scene's objects and components in a world"
```

---

### Task 6: Object files

**Files:**
- Create: `engine/project/files.h`, `engine/project/files.cpp`, `engine/project/migrate.h`, `engine/project/migrate.cpp`, `tests/unit/files.cpp`

**Interfaces:**
- Consumes: `World`, `Schema`, `check`, `parse`, `write`.
- Produces:

```cpp
struct Record {                                   // one object as it is on disk
    Id id; std::string name; Id parent; Id prefab;
    Json overrides;                               // empty unless prefab is set
    std::map<std::string, Json> components;       // only the fields that differ from the default
    int version = 1;
};
class Migrations {
public:
    void add(std::string kind, int from, std::function<void(Json&)> lift);   // kind: "object", "scene", "prefab", "settings"
    int latest(std::string_view kind) const;                                 // 1 when nothing is registered
    Result<Ok> lift(std::string_view kind, Json& file) const;                // in memory only
};
Result<Record> readObject(std::string_view text, const Schema& schema, const Migrations& migrations);
std::string writeObject(const Record& record);
Record take(const World& world, Id id);
Result<Ok> put(World& world, const Record& record);
```

`readObject` runs every value through `check`, so a `Record` it returns is valid. A component with every field at its default writes as `{}`. `v` in the file is the object file's schema version.

- [ ] **Step 1: Write the failing tests in `tests/unit/files.cpp`**

`lamp` is the same text as in Task 3.

```cpp
TEST_CASE("an object writes only what differs from the defaults") {
    orrery::Schema schema; orrery::builtin(schema); orrery::Migrations migrations;
    orrery::World world(schema);
    auto room = orrery::Id::parse("e_2b8d1x0c9k3m").value(), id = orrery::Id::parse("e_7f3k2m9q4d1x").value();
    world.create(room, "Room"); world.create(id, "Lamp", room);
    world.add(id, "light"); world.add(id, "transform");
    world.set(id, "light", "colour", orrery::parse("[1.0, 0.72, 0.4]").value());
    world.set(id, "transform", "position", orrery::parse("[1.2, 0.0, 2.1]").value());
    CHECK(orrery::writeObject(orrery::take(world, id)) == lamp);
}
TEST_CASE("a component left at its defaults writes as an empty map") {
    orrery::Record record; record.id = orrery::Id::parse("e_7f3k2m9q4d1x").value(); record.name = "Lamp";
    record.components["light"] = orrery::parse("{}").value();
    CHECK(orrery::writeObject(record) == "{\n  \"id\": \"e_7f3k2m9q4d1x\",\n  \"light\": {},\n  \"name\": \"Lamp\",\n  \"v\": 1\n}\n");
}
TEST_CASE("a file edited by hand with CRLF reads the same and writes back canonical") {
    orrery::Schema schema; orrery::builtin(schema); orrery::Migrations migrations;
    std::string windows = lamp; 
    for (size_t at = 0; (at = windows.find('\n', at)) != std::string::npos; at += 2) windows.replace(at, 1, "\r\n");
    CHECK(orrery::writeObject(orrery::readObject(windows, schema, migrations).value()) == lamp);
}
TEST_CASE("an unknown component or field is refused with its path") {
    orrery::Schema schema; orrery::builtin(schema); orrery::Migrations migrations;
    auto wings = orrery::readObject("{\"id\": \"e_7f3k2m9q4d1x\", \"name\": \"Lamp\", \"v\": 1, \"wings\": {}}", schema, migrations);
    CHECK(wings.error().code == "unknown");
    CHECK(wings.error().path == "wings");
    auto mass = orrery::readObject("{\"id\": \"e_7f3k2m9q4d1x\", \"light\": {\"mass\": 2}, \"name\": \"Lamp\", \"v\": 1}", schema, migrations);
    CHECK(mass.error().path == "light.mass");
}
TEST_CASE("an old file is lifted in memory and the text is left alone") {
    orrery::Schema schema; orrery::builtin(schema); orrery::Migrations migrations;
    migrations.add("object", 0, [](orrery::Json& file) { /* renames light.color to light.colour and sets v to 1 */ });
    std::string old = "{\"id\": \"e_7f3k2m9q4d1x\", \"light\": {\"color\": [1, 0, 0]}, \"name\": \"Lamp\", \"v\": 0}";
    auto record = orrery::readObject(old, schema, migrations).value();
    CHECK(record.version == 1);
    CHECK(orrery::write(record.components["light"]["colour"]) == "[1.0, 0.0, 0.0]\n");
}
TEST_CASE("a world saved to records and loaded again hashes the same") {
    // Build a world of 100 objects with random parents and values, take every record,
    // put them into a fresh world in reverse order, and compare hash.
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test files`
Expected: build fails, `Record` undefined.

- [ ] **Step 3: Implement the records and migrations**

`put` creates parents before children, so the caller may pass records in any order when it calls `put` for each after sorting with parents first. Provide `std::vector<Record> ordered(std::vector<Record>)` for that, and return `notFound` for a parent that isn't in the set.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test files`
Expected: all six pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Read and write one object per file, with migrations in memory"
```

---

### Task 7: The project folder

**Files:**
- Create: `engine/core/jobs.h`, `engine/core/jobs.cpp`, `engine/core/platform.h`, `engine/core/windows.cpp`, `engine/project/project.h`, `engine/project/project.cpp`, `samples/minimal/**`, `tests/unit/project.cpp`

**Interfaces:**
- Consumes: `Record`, `readObject`, `writeObject`, `Migrations`, `Schema`.
- Produces:

```cpp
void each(size_t count, const std::function<void(size_t)>& work);   // runs on every core, returns when all are done
namespace platform {
    Result<Ok> replace(const std::filesystem::path& from, const std::filesystem::path& to);   // atomic
    uint32_t pid(); bool alive(uint32_t pid);
    uint64_t memory();        // this process's working set, in bytes
    double now();             // seconds on a monotonic clock
}
struct Scene { Id id; std::string name; };
class Project {
public:
    static Result<Project> create(const std::filesystem::path& root, std::string name);
    static Result<Project> open(const std::filesystem::path& root);       // removes leftover *.tmp files
    const std::filesystem::path& root() const;
    std::vector<Scene> scenes() const;                                // sorted by ID
    Result<Id> addScene(std::string name);
    Result<std::vector<Record>> read(Id scene, const Schema&, const Migrations&) const;   // parses in parallel
    Result<Ok> save(Id scene, const Record& record);                      // writes <id>.json.tmp, then replace
    Result<Ok> erase(Id scene, Id object);
    std::filesystem::path file(Id scene, Id object) const;
    Json settings(std::string_view topic) const;                          // defaults when the file is absent
};
```

`read` fails on the first invalid file, naming it in `Error::path`. The hub needs the lenient version, which Task 8 adds.

- [ ] **Step 1: Write the failing tests in `tests/unit/project.cpp`**

Each test works in a fresh folder under `std::filesystem::temp_directory_path()`.

```cpp
TEST_CASE("a new project has the settings, the ignore rule and the line-ending rule") {
    auto project = orrery::Project::create(folder, "Low Water").value();
    CHECK(slurp(folder / "project.json") == "{\n  \"name\": \"Low Water\",\n  \"v\": 1\n}\n");
    CHECK(slurp(folder / "settings/simulation.json") == "{\n  \"seed\": 1,\n  \"tickRate\": 60,\n  \"v\": 1\n}\n");
    CHECK(slurp(folder / ".gitattributes") == "*.json text eol=lf\n");
    CHECK(slurp(folder / ".gitignore") == ".orrery/\n");
}
TEST_CASE("an object is saved in a file named by its ID") {
    auto project = orrery::Project::create(folder, "Test").value();
    auto scene = project.addScene("House").value();
    orrery::Record lampRecord = record("e_7f3k2m9q4d1x", "Lamp");
    project.save(scene, lampRecord);
    CHECK(project.file(scene, lampRecord.id) == folder / "scenes" / scene.text() / "objects" / "e_7f3k2m9q4d1x.json");
    CHECK(std::filesystem::exists(project.file(scene, lampRecord.id)));
}
TEST_CASE("a thousand saved objects read back the same") {
    // save 1000 records, read(scene), compare each field of each record
}
TEST_CASE("a half-written file from a killed hub is removed and the old object survives") {
    auto project = orrery::Project::create(folder, "Test").value();
    auto scene = project.addScene("House").value();
    project.save(scene, record("e_7f3k2m9q4d1x", "Lamp"));
    spill(project.file(scene, id("e_7f3k2m9q4d1x")).string() + ".tmp", "{\"id\": \"e_7f3k");
    auto again = orrery::Project::open(folder).value();
    CHECK(again.read(scene, schema, migrations).value().size() == 1);
    CHECK_FALSE(std::filesystem::exists(project.file(scene, id("e_7f3k2m9q4d1x")).string() + ".tmp"));
}
TEST_CASE("missing settings read as their defaults") {
    auto project = orrery::Project::create(folder, "Test").value();
    std::filesystem::remove(folder / "settings/simulation.json");
    CHECK(project.settings("simulation")["tickRate"] == orrery::Json(60));
}
TEST_CASE("work handed to the job system all gets done") {
    std::atomic<int> sum = 0;
    orrery::each(10000, [&](size_t index) { sum += int(index); });
    CHECK(sum == 49995000);
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test project`
Expected: build fails, `Project` undefined.

- [ ] **Step 3: Implement the job wrapper, the platform layer and `Project`**

`each` is enkiTS's parallel task set. `platform::replace` is `MoveFileExW` with `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`.

- [ ] **Step 4: Create `samples/minimal`**

A project named `Minimal` with one scene `Room` holding `Room` (transform), `Lamp` (transform, light, under Room) and `Door` (transform, under Room). Generate it with a throwaway test that calls `Project::create`, then commit the files it wrote.

- [ ] **Step 5: Run the tests**

Run: `tools/dev.ps1 test project`
Expected: all six pass.

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "Keep a project as a folder of small files, written atomically"
```

---

### Task 8: Validation and migration of a whole project

**Files:**
- Create: `engine/project/validate.h`, `engine/project/validate.cpp`, `tests/unit/validate.cpp`
- Modify: `engine/project/migrate.h`, `engine/project/migrate.cpp`

**Interfaces:**
- Consumes: `Project`, `Schema`, `Migrations`, `readObject`, `each`.
- Produces:

```cpp
struct Problem { std::string file; int line = 0; std::string code, path, detail; };
struct Loaded { std::vector<Record> records; std::vector<Problem> problems; };
Loaded gather(const Project& project, Id scene, const Schema&, const Migrations&);   // every valid record, every problem
std::vector<Problem> validate(const Project& project, const Schema&, const Migrations&);   // all scenes, sorted by file
Result<int> migrate(Project& project, const Schema&, const Migrations&);             // files rewritten
```

`validate` reports, beyond what `readObject` rejects: an ID that differs from the file name (`invalid`), the same ID in two files (`taken`), a parent that doesn't exist (`notFound`), a parent chain that loops (`cycle`), and a file that isn't in canonical form (`invalid`, detail `not canonical`). `gather` drops an object whose parent is missing or invalid and reports it. `validate` never writes.

- [ ] **Step 1: Write the failing tests in `tests/unit/validate.cpp`**

```cpp
TEST_CASE("a clean project has no problems") {
    CHECK(orrery::validate(sample(), schema, migrations).empty());
}
TEST_CASE("an object whose parent was deleted in a merge is reported") {
    auto project = sample(); std::filesystem::remove(project.file(scene, roomId));
    auto problems = orrery::validate(project, schema, migrations);
    CHECK(problems.size() == 2);                       // Lamp and Door both pointed at Room
    CHECK(problems[0].code == "notFound");
    CHECK(problems[0].path == "parent");
}
TEST_CASE("two objects that are each other's parent are reported as a cycle") { /* edit both files, expect code cycle on both */ }
TEST_CASE("a file whose name and ID disagree is reported") { /* copy lamp's file to another valid ID name, expect invalid and taken */ }
TEST_CASE("a file with the keys out of order is reported as not canonical and nothing is rewritten") {
    auto before = snapshot(project.root());            // every file's bytes and write time
    // rewrite Lamp's file with name before id
    CHECK(orrery::validate(project, schema, migrations)[0].detail == "not canonical");
    CHECK(changed(before, project.root()) == std::vector<std::string>{"<the file edited by the test>"});
}
TEST_CASE("gathering a scene with one broken file still loads the others") {
    spill(project.file(scene, doorId), "{ not json");
    auto loaded = orrery::gather(project, scene, schema, migrations);
    CHECK(loaded.records.size() == 2);
    CHECK(loaded.problems.size() == 1);
    CHECK(loaded.problems[0].line == 1);
}
TEST_CASE("migrating rewrites only the files that were behind") {
    // register the object 0 to 1 lift from Task 6, write one object at v 0
    CHECK(orrery::migrate(project, schema, migrations).value() == 1);
    CHECK(orrery::validate(project, schema, migrations).empty());
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test validate`
Expected: build fails, `validate` undefined.

- [ ] **Step 3: Implement `gather`, `validate` and `migrate`**

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test validate`
Expected: all seven pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Validate and migrate a whole project without touching valid files"
```

---

### Task 9: Commands

**Files:**
- Create: `engine/command/command.h`, `engine/command/command.cpp`, `tests/unit/command.cpp`

**Interfaces:**
- Consumes: `World`, `Schema`, `check`, `describe`, `Random`, `Id`.
- Produces:

```cpp
struct Command { std::string method; Json params; std::string maker; };
struct Touch { Id object; std::string path; };            // path is "" for the whole object
struct Applied {
    Json result;
    std::vector<Command> inverse;                         // applying these undoes the command
    std::vector<Touch> touched;
    std::vector<Id> saved, erased;                        // object files to write and to remove
};
class Commands {
public:
    explicit Commands(const Schema& schema);
    Result<Applied> apply(World& world, const Command& command, Random& ids) const;   // no file or network access
    Json describe(const Json& params) const;
    bool writes(std::string_view method) const;
};
```

The methods `apply` handles in this stage:

| Method | Params | Result | Errors |
| --- | --- | --- | --- |
| `object.create` | `name`, optional `parent`, `id`, `components` (map of component to fields) | `id` | `taken`, `notFound`, `unknown`, `mismatch`, `range`, `invalid` |
| `object.delete` | `id` | `deleted` (IDs, sorted) | `notFound` |
| `object.set` | `id`, `path`, `value`, optional `expect` | `was` (the value replaced) | `notFound`, `unknown`, `mismatch`, `range`, `stale`, `cycle` |
| `object.add` | `id`, `component` | none | `notFound`, `unknown`, `taken` |
| `object.remove` | `id`, `component` | none | `notFound`, `unknown` |
| `object.get` | `id` | the object as its file would read, parsed | `notFound` |
| `object.list` | optional `under` | `objects` (ID and name, sorted by ID) | `notFound` |

`path` is `name`, `parent`, or `component.field`. Setting `parent` to `null` moves the object to the top. `stale` carries the current value in `Error::got` and the expected one in `Error::want`. `describe` with no params returns every method with a one-line note and every component name. With `method` or `component` it returns that one's params or schema. A command with no `maker` is `invalid`, with `path` set to `maker`.

- [ ] **Step 1: Write the failing tests in `tests/unit/command.cpp`**

```cpp
struct Desk {
    orrery::Schema schema; orrery::Random ids{3}; orrery::World world; orrery::Commands commands;
    Desk() : schema(withBuiltin()), world(schema), commands(schema) {}
    orrery::Result<orrery::Applied> run(const char* method, const char* params, const char* maker = "remy") {
        return commands.apply(world, {method, orrery::parse(params).value(), maker}, ids);
    }
};
TEST_CASE_FIXTURE(Desk, "creating an object with a light gives it an ID and its values") {
    auto made = run("object.create", R"({"name": "Lamp", "components": {"light": {"lumens": 450}}})").value();
    auto id = orrery::Id::parse(made.result["id"].asText()).value();
    CHECK(world.get(id, "light", "lumens").value() == orrery::Json(450.0));
    CHECK(made.saved == std::vector<orrery::Id>{id});
}
TEST_CASE_FIXTURE(Desk, "setting a value reports the one it replaced") {
    auto id = lamp();
    auto set = run("object.set", params(id, "light.lumens", "450")).value();
    CHECK(set.result["was"] == orrery::Json(800.0));
    CHECK(set.touched[0].path == "light.lumens");
}
TEST_CASE_FIXTURE(Desk, "a set that expected a different value is refused as stale and changes nothing") {
    auto id = lamp(); auto before = orrery::hash(world);
    auto set = run("object.set", params(id, "light.lumens", "450", "100"));
    CHECK(set.error().code == "stale");
    CHECK(set.error().got == "800.0");
    CHECK(orrery::hash(world) == before);
}
TEST_CASE_FIXTURE(Desk, "a bad value is refused with the path and what was wanted") {
    auto id = lamp();
    CHECK(run("object.set", params(id, "light.lumens", "-1")).error().code == "range");
    CHECK(run("object.set", params(id, "light.mass", "2")).error().path == "light.mass");
    CHECK(run("object.set", params(id, "wings.span", "2")).error().code == "unknown");
}
TEST_CASE_FIXTURE(Desk, "a command for an object that was just deleted is refused and nothing is created") {
    auto id = lamp();
    run("object.delete", idOnly(id));
    auto late = run("object.set", params(id, "light.lumens", "450"));
    CHECK(late.error().code == "notFound");
    CHECK(world.count() == 0);
}
TEST_CASE_FIXTURE(Desk, "applying a command's inverse puts the world back") {
    auto room = make("Room"), id = lamp(room);
    for (auto [method, text] : cases(room, id)) {      // one of each writing method, delete of a subtree included
        auto before = orrery::hash(world);
        auto done = commands.apply(world, {method, orrery::parse(text).value(), "remy"}, ids).value();
        for (auto& undo : done.inverse) commands.apply(world, undo, ids);
        CHECK(orrery::hash(world) == before);
    }
}
TEST_CASE_FIXTURE(Desk, "a command without a maker is refused") {
    CHECK(run("object.create", R"({"name": "Lamp"})", "").error().path == "maker");
}
TEST_CASE_FIXTURE(Desk, "describing with no params lists every method and component") {
    auto all = commands.describe(orrery::parse("{}").value());
    CHECK(all["methods"].asMap().size() == 7);
    CHECK(all["components"].asList().size() == 2);
    CHECK(commands.describe(orrery::parse(R"({"component": "light"})").value()) == orrery::describe(*schema.find("light")));
}
TEST_CASE_FIXTURE(Desk, "reading commands are marked as not writing") {
    CHECK_FALSE(commands.writes("object.get"));
    CHECK_FALSE(commands.writes("object.list"));
    CHECK(commands.writes("object.set"));
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test command`
Expected: build fails, `Commands` undefined.

- [ ] **Step 3: Implement `Commands`**

The inverse of `object.delete` is one `object.create` per deleted object, parents first, each with its ID and full values.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test command`
Expected: all nine pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Apply every change through one validated command function"
```

---

### Task 10: The hub

**Files:**
- Create: `engine/hub/hub.h`, `engine/hub/hub.cpp`, `engine/hub/notices.h`, `engine/hub/notices.cpp`, `engine/hub/undo.h`, `engine/hub/undo.cpp`, `tests/unit/hub.cpp`

The hub has three jobs you can name, so it is three files. `hub.cpp` opens the workspace, orders commands and writes files. `notices.cpp` remembers who last wrote each property and what each maker has seen, and works out who to tell. `undo.cpp` keeps each maker's stack. `Hub` owns one of each and calls them. Neither of the other two includes `hub.h`.

**Interfaces:**
- Consumes: `Project`, `gather`, `Commands`, `World`, `Record`, `take`.
- Produces:

```cpp
class Hub {
public:
    static Result<std::unique_ptr<Hub>> open(const std::filesystem::path& workspace, const Schema&, const Migrations&);
    Result<Json> run(const Command& command);      // safe to call from any thread
    uint64_t seq() const;                          // goes up by one for each applied writing command
    uint64_t hash(Id scene) const;
    std::vector<Problem> problems() const;
};
```

Methods the hub adds to the ones in Task 9. Every Task 9 method also takes `scene` when it creates a top-level object, and the hub finds the scene of any other object from its ID.

| Method | Params | Result |
| --- | --- | --- |
| `scene.list` | none | `scenes` (ID, name, object count) |
| `scene.create` | `name` | `id` |
| `undo`, `redo` | none | `seq`, or `conflict`, or `notFound` when the stack is empty |
| `changes` | `since`, optional `wait` in ms (at most 30000) | `seq`, `changes` (each with `seq`, `maker`, `method`, `params`) |
| `notices` | none | `notices`, and clears them |
| `status` | none | `seq`, `makers`, `problems`, `memory` in bytes |

Rules:
- A `scene` param is a scene's ID or its name.
- One mutex guards the worlds. A writing command applies, writes its files through `Project::save` and `Project::erase`, takes the next `seq`, and wakes anyone waiting in `changes`, all before `run` returns.
- A writing result also carries `seq`.
- The hub remembers, for each maker, the `seq` it had seen at its previous request. When maker B's `object.set` replaces a value last written by maker A at a `seq` later than that, B's result carries `replaced` with `by` and `value`, and A gets a notice with `object`, `path`, `yours`, `theirs`, `by` and `seq`.
- A maker's waiting notices ride on its next result as `notices`, and are cleared.
- Undo is per maker. It applies the inverse of that maker's last command. If another maker has written any of the touched paths since, it returns `conflict` and changes nothing.
- A reading method changes no file, no `seq` and no world.

- [ ] **Step 1: Write the failing tests in `tests/unit/hub.cpp`**

Each test copies `samples/minimal` to a temporary folder and opens a hub on it. `call(maker, method, params)` wraps `hub->run`.

```cpp
TEST_CASE("each applied change takes the next number and reaches the disk before the call returns") {
    auto set = call("remy", "object.set", params(lampId, "light.lumens", "450")).value();
    CHECK(set["seq"] == orrery::Json(1));
    CHECK(slurp(project.file(scene, lampId)).find("\"lumens\": 450.0") != std::string::npos);
    CHECK(reloadedHash(folder, scene) == hub->hash(scene));
}
TEST_CASE("a later value stands and the earlier maker is told both values") {
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    auto second = call("otis", "object.set", params(lampId, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == orrery::Json("remy"));
    CHECK(second["replaced"]["value"] == orrery::Json(450.0));
    auto told = call("remy", "notices", "{}").value()["notices"].asList();
    CHECK(told.size() == 1);
    CHECK(told[0]["yours"] == orrery::Json(450.0));
    CHECK(told[0]["theirs"] == orrery::Json(300.0));
    CHECK(told[0]["by"] == orrery::Json("otis"));
}
TEST_CASE("a maker who had seen the earlier value replaces it without a notice") {
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    call("otis", "object.get", idOnly(lampId));
    auto second = call("otis", "object.set", params(lampId, "light.lumens", "300")).value();
    CHECK_FALSE(second.has("replaced"));
    CHECK(call("remy", "notices", "{}").value()["notices"].asList().empty());
}
TEST_CASE("two makers setting different properties of one object both keep their value") {
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    call("otis", "object.set", params(lampId, "transform.position", "[0, 2, 0]"));
    auto lamp = call("kit", "object.get", idOnly(lampId)).value();
    CHECK(lamp["light"]["lumens"] == orrery::Json(450.0));
    CHECK(orrery::write(lamp["transform"]["position"]) == "[0.0, 2.0, 0.0]\n");
    CHECK(call("remy", "notices", "{}").value()["notices"].asList().empty());
}
TEST_CASE("undo puts back a maker's own change and refuses when someone else wrote since") {
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    CHECK(call("remy", "undo", "{}").ok());
    CHECK(call("kit", "object.get", idOnly(lampId)).value().has("light") == true);
    CHECK(value(lampId, "light.lumens") == orrery::Json(800.0));
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    call("otis", "object.set", params(lampId, "light.lumens", "300"));
    CHECK(call("remy", "undo", "{}").error().code == "conflict");
    CHECK(value(lampId, "light.lumens") == orrery::Json(300.0));
}
TEST_CASE("a command for an object another maker just deleted is refused and its file stays gone") {
    call("remy", "object.delete", idOnly(lampId));
    CHECK(call("otis", "object.set", params(lampId, "light.lumens", "300")).error().code == "notFound");
    CHECK_FALSE(std::filesystem::exists(project.file(scene, lampId)));
}
TEST_CASE("a reading command changes no file and no number") {
    auto before = snapshot(folder);
    call("remy", "object.get", idOnly(lampId)); call("remy", "object.list", "{}");
    call("remy", "scene.list", "{}"); call("remy", "status", "{}");
    CHECK(changed(before, folder).empty());
    CHECK(hub->seq() == 0);
}
TEST_CASE("waiting for changes returns as soon as one is applied") {
    auto waiting = std::async([&] { return call("kit", "changes", R"({"since": 0, "wait": 5000})").value(); });
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    auto got = waiting.get();
    CHECK(got["changes"].asList().size() == 1);
    CHECK(got["changes"][0]["maker"] == orrery::Json("remy"));
}
TEST_CASE("a project with one broken file opens with the rest and lists the problem") {
    spill(project.file(scene, doorId), "{ not json");
    auto opened = orrery::Hub::open(folder, schema, migrations).value();
    CHECK(opened->problems().size() == 1);
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test hub`
Expected: build fails, `Hub` undefined.

- [ ] **Step 3: Implement `Hub`**

`changes` waits on a condition variable outside the world mutex. Keep the last 100,000 changes, and answer an older `since` with `stale` so the client reloads.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test hub`
Expected: all nine pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Hold a workspace in a hub that orders changes and tells makers what they replaced"
```

---

### Task 11: The server, the hub program and the CLI

**Files:**
- Create: `engine/hub/server.h`, `engine/hub/server.cpp`, `apps/hub/main.cpp`, `apps/cli/main.cpp`, `tests/together/server.cpp`, `tests/cli.ps1`
- Modify: `CMakeLists.txt` (targets `orrery-hub`, `orrery`, test `cli`)

**Interfaces:**
- Consumes: `Hub`, `Commands`, `Project`, `validate`, `migrate`, `platform::pid`, `platform::alive`.
- Produces:

```cpp
class Server {
public:
    Server(Hub& hub, std::string token);
    Result<int> listen(int port = 0);     // binds 127.0.0.1, returns the port chosen
    void stop();
};
Result<Json> ask(int port, std::string_view token, const Command& command);   // the client the CLI and tests use
```

The wire is JSON-RPC 2.0 over `POST /rpc`. The request's `params` carry `maker` beside the method's own params. A method error is JSON-RPC error code `-32000` with `data` holding `code`, `path`, `detail`, `want` and `got`. Malformed JSON is `-32700`, an unknown method `-32601`. A missing or wrong `Authorization: Bearer <token>` is HTTP 401. A request with an `Origin` header other than `http://127.0.0.1:<port>` or `http://localhost:<port>` is HTTP 403.

`orrery-hub <workspace>` opens the hub, picks a port, writes `.orrery/hub.json` with `pid`, `port` and a 32-character random `token`, serves until Ctrl+C, then deletes the file. If `hub.json` names a live process it prints `a hub is already running here (process <pid>)` and exits with code 2.

`orrery <method> [key=value ...]` finds the workspace by walking up to `project.json`, takes the maker from `--maker` or the `ORRERY_MAKER` variable, and sends the command to the hub in `hub.json`. A value that parses as JSON is sent as JSON, anything else as text. With no live hub it applies the command to the files through `Project` and `Commands`, and `undo`, `redo`, `changes` and `notices` return `busy` with detail `needs a running hub`. It prints the result as canonical JSON and exits 0, or prints the error and exits 1. It also has `orrery new <folder> name=<name>`, `orrery validate`, `orrery migrate` and `orrery describe [method=...|component=...]`.

- [ ] **Step 1: Write the failing tests in `tests/together/server.cpp`**

```cpp
TEST_CASE("a command sent over HTTP gives the same result as one run in the hub") {
    auto set = orrery::ask(port, token, {"object.set", params(lampId, "light.lumens", "450"), "remy"}).value();
    CHECK(set["was"] == orrery::Json(800.0));
}
TEST_CASE("a method error arrives with its code, path and wanted value") {
    auto bad = orrery::ask(port, token, {"object.set", params(lampId, "light.lumens", "-1"), "remy"});
    CHECK(bad.error().code == "range");
    CHECK(bad.error().path == "light.lumens");
    CHECK(bad.error().want == "at least 0.0");
}
TEST_CASE("a request without the token is turned away") { CHECK(status(post(port, "", body)) == 401); }
TEST_CASE("a request from a web page's origin is turned away") { CHECK(status(post(port, token, body, "https://example.com")) == 403); }
TEST_CASE("malformed JSON and an unknown method get their JSON-RPC codes") {
    CHECK(rpcCode(post(port, token, "{ not json")) == -32700);
    CHECK(rpcCode(post(port, token, R"({"jsonrpc":"2.0","id":1,"method":"object.fly","params":{"maker":"remy"}})")) == -32601);
}
TEST_CASE("the server answers only on the loopback address") { /* connect to the machine's LAN address on the port, expect refusal */ }
```

- [ ] **Step 2: Write `tests/cli.ps1`**

It copies `samples/minimal` to a temporary folder and checks, exiting 1 on the first failure:
1. With no hub, `orrery object.set id=<lamp> path=light.lumens value=450 --maker remy` exits 0, and the lamp's file contains `"lumens": 450.0`.
2. With no hub, `orrery undo --maker remy` exits 1 and prints `needs a running hub`.
3. After starting `orrery-hub` in the background, the same `object.set` with `value=300` exits 0, and the file contains `"lumens": 300.0`.
4. A second `orrery-hub` on the same folder exits with code 2 and prints `a hub is already running here`. The first hub still answers `orrery status`.
5. `orrery validate` exits 0 and prints `no problems`.
6. With no `--maker` and no `ORRERY_MAKER`, a writing command exits 1 and names `maker`.
7. Stopping the first hub removes `.orrery/hub.json`.

- [ ] **Step 3: Run both and see them fail**

Run: `tools/dev.ps1 test server` and `tools/dev.ps1 test cli`
Expected: build fails, `Server` undefined.

- [ ] **Step 4: Implement the server, `orrery-hub` and `orrery`**

cpp-httplib serves the requests from its thread pool, sized to the core count. `changes` with `wait` holds its thread, so add 16 threads to the pool for waiters.

- [ ] **Step 5: Run the tests**

Run: `tools/dev.ps1 test`
Expected: `100% tests passed`, the `cli` test included.

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "Serve the hub over local HTTP and add the command line tool"
```

---

### Task 12: Edits made outside the hub

**Files:**
- Create: `engine/hub/watch.h`, `engine/hub/watch.cpp`, `tests/together/watch.cpp`
- Modify: `engine/core/platform.h`, `engine/core/windows.cpp`, `engine/hub/hub.h`, `engine/hub/hub.cpp`, `apps/hub/main.cpp`

**Interfaces:**
- Consumes: `Hub`, `readObject`, `take`, `Commands`.
- Produces:

```cpp
namespace platform {
class Watcher {                    // ReadDirectoryChangesW with overlapped reads, one thread
public:
    Watcher(std::filesystem::path root, std::function<void(std::vector<std::filesystem::path> changed, bool lost)> tell);
    ~Watcher();
};
}
// On Hub:
void outside(const std::vector<std::filesystem::path>& changed);   // reconcile these files
void rescan();                                                     // reconcile every file, used when the watcher lost events
```

Rules:
- The hub keeps the `fnv` of every file it wrote. A changed file whose bytes hash the same is the hub's own write and is skipped.
- A changed object file is read and validated. The difference from the world becomes `object.create`, `object.set`, `object.add` or `object.remove` commands with maker `outside`, applied through `Commands::apply`. They take `seq` numbers and appear in `changes`. They don't write the file again, and they have no undo.
- A removed file becomes `object.delete`.
- A file that fails validation is listed in `problems`, and the world keeps what it had. When the file is fixed, the problem is removed.
- When the watcher reports lost events, the hub calls `rescan`.
- Files under `.orrery/` and `*.tmp` files are ignored.

- [ ] **Step 1: Write the failing tests in `tests/together/watch.cpp`**

`settle()` waits until the hub's `seq` has been still for 200 ms, up to 5 seconds.

```cpp
TEST_CASE("a file edited by hand shows in the hub as a change from outside") {
    spill(project.file(scene, lampId), withLumens(450));
    settle();
    CHECK(value(lampId, "light.lumens") == orrery::Json(450.0));
    auto changes = call("kit", "changes", R"({"since": 0})").value()["changes"].asList();
    CHECK(changes.back()["maker"] == orrery::Json("outside"));
}
TEST_CASE("the hub's own writes don't come back as changes from outside") {
    call("remy", "object.set", params(lampId, "light.lumens", "450"));
    settle();
    CHECK(hub->seq() == 1);
}
TEST_CASE("a broken file is reported and the object keeps its last valid state") {
    spill(project.file(scene, lampId), "{ not json");
    settle();
    CHECK(value(lampId, "light.lumens") == orrery::Json(800.0));
    CHECK(hub->problems().size() == 1);
    spill(project.file(scene, lampId), withLumens(450));
    settle();
    CHECK(hub->problems().empty());
    CHECK(value(lampId, "light.lumens") == orrery::Json(450.0));
}
TEST_CASE("a file deleted outside removes the object") {
    std::filesystem::remove(project.file(scene, doorId));
    settle();
    CHECK(call("kit", "object.get", idOnly(doorId)).error().code == "notFound");
}
TEST_CASE("five hundred files changed at once, as a git checkout does, all arrive and the hub keeps answering") {
    auto ids = createMany(500);                     // through the hub
    std::atomic<bool> answered = true;
    std::thread asker([&] { for (int each = 0; each < 50; each++) answered = answered && call("kit", "status", "{}").ok(); });
    for (auto id : ids) spill(project.file(scene, id), withNameChanged(id));
    spill(project.file(scene, ids[7]), "{ not json");
    asker.join(); settle();
    CHECK(answered);
    CHECK(renamedCount(ids) == 499);
    CHECK(hub->problems().size() == 1);
}
TEST_CASE("a rescan finds a change the watcher never reported") {
    // open the hub without a watcher, edit a file, call rescan(), expect the new value
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test watch`
Expected: build fails, `Watcher` undefined.

- [ ] **Step 3: Implement the watcher and the reconcile**

Editors and git write a file in several steps. Wait until a changed file's size and write time have been still for 50 ms before reading it.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test watch`
Expected: all six pass.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Pick up files changed outside the hub through the same validation"
```

---

### Task 13: Prefabs

**Files:**
- Create: `engine/project/prefab.h`, `engine/project/prefab.cpp`, `tests/unit/prefab.cpp`
- Modify: `engine/project/project.h`, `engine/project/project.cpp`, `engine/project/validate.cpp`, `engine/command/command.cpp`, `engine/hub/hub.cpp`

**Interfaces:**
- Consumes: `Record`, `World`, `Commands`, `Project`.
- Produces:

```cpp
struct Prefab { Id id; std::string name; Id root; std::map<Id, Record> objects; int version = 1; };
Result<Prefab> readPrefab(std::string_view text, const Schema&, const Migrations&);
std::string writePrefab(const Prefab& prefab);
Id derive(Id instance, Id inner);                 // the ID of a prefab's object inside one instance, always the same
Result<Ok> place(World& world, const Prefab& prefab, const Record& instance);
// On Project:
std::vector<Id> prefabs() const;
Result<Prefab> prefab(Id id, const Schema&, const Migrations&) const;
Result<Ok> savePrefab(const Prefab& prefab);
```

A prefab file is `prefabs/<prefabId>.json` with `id`, `name`, `root`, `v` and `objects`, a map from object ID to that object's `name`, `parent` and components. An instance is an ordinary object file with `prefab` set and `overrides`, a map from an inner object's ID to the component fields that differ. `place` creates the instance's object from the prefab's root and creates every other inner object under it with ID `derive(instance, inner)`, then applies the overrides. Derived objects have no file. `object.set` on a derived object writes the value into its instance's `overrides` and saves the instance's file. `object.delete` on a derived object is `invalid`. Commands add `prefab.create` (`from`, an object ID, turning it and its children into a prefab and the original into an instance) and `object.create` gains an optional `prefab` param.

- [ ] **Step 1: Write the failing tests in `tests/unit/prefab.cpp`**

```cpp
TEST_CASE("a prefab file keeps its objects in a map keyed by ID") {
    CHECK(orrery::writePrefab(lampPrefab()) ==
"{\n"
"  \"id\": \"p_4n8t1v6w2y5z\",\n"
"  \"name\": \"Lamp\",\n"
"  \"objects\": {\n"
"    \"e_3c5g7j9m1p2r\": {\n"
"      \"light\": {},\n"
"      \"name\": \"Bulb\",\n"
"      \"parent\": \"e_7f3k2m9q4d1x\"\n"
"    },\n"
"    \"e_7f3k2m9q4d1x\": {\n"
"      \"name\": \"Lamp\",\n"
"      \"transform\": {}\n"
"    }\n"
"  },\n"
"  \"root\": \"e_7f3k2m9q4d1x\",\n"
"  \"v\": 1\n"
"}\n");
}
TEST_CASE("two instances of one prefab get different objects with stable IDs") {
    orrery::World world(schema);
    orrery::place(world, lampPrefab(), instance("e_0a1b2c3d4e5f"));
    orrery::place(world, lampPrefab(), instance("e_6g7h8j9k0m1n"));
    CHECK(world.count() == 4);
    auto bulb = orrery::derive(id("e_0a1b2c3d4e5f"), id("e_3c5g7j9m1p2r"));
    CHECK(world.name(bulb) == "Bulb");
    CHECK(world.parent(bulb) == id("e_0a1b2c3d4e5f"));
    CHECK(orrery::derive(id("e_0a1b2c3d4e5f"), id("e_3c5g7j9m1p2r")) == bulb);
}
TEST_CASE("an override changes one instance and leaves the other at the prefab's value") {
    // instance A with overrides {"e_3c5g7j9m1p2r": {"light": {"lumens": 300}}}, instance B with none
    CHECK(world.get(bulbOfA, "light", "lumens").value() == orrery::Json(300.0));
    CHECK(world.get(bulbOfB, "light", "lumens").value() == orrery::Json(800.0));
}
TEST_CASE("setting a value on an instance's inner object is saved as an override in the instance's file") {
    call("remy", "object.set", params(bulbOfA, "light.lumens", "300"));
    CHECK(slurp(project.file(scene, instanceA)).find("\"overrides\"") != std::string::npos);
    CHECK_FALSE(std::filesystem::exists(project.file(scene, bulbOfA)));
    CHECK(reloadedHash(folder, scene) == hub->hash(scene));
}
TEST_CASE("an inner object of an instance can't be deleted by itself") {
    CHECK(call("remy", "object.delete", idOnly(bulbOfA)).error().code == "invalid");
}
TEST_CASE("an instance of a prefab that is missing is reported by validate") {
    CHECK(problems[0].code == "notFound");
    CHECK(problems[0].path == "prefab");
}
```

- [ ] **Step 2: Run them and see them fail**

Run: `tools/dev.ps1 test prefab`
Expected: build fails, `Prefab` undefined.

- [ ] **Step 3: Implement prefabs**

`derive` is `fnv` of the two IDs' text joined with `/`, masked to 60 bits, with the object kind.

- [ ] **Step 4: Run the tests**

Run: `tools/dev.ps1 test`
Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add -A
git commit -m "Add prefabs, with instances that store only their overrides"
```

---

### Task 14: The simulation, the runner and replays

**Files:**
- Create: `engine/sim/sim.h`, `engine/sim/sim.cpp`, `engine/sim/sample.h`, `engine/sim/sample.cpp`, `engine/sim/replay.h`, `engine/sim/replay.cpp`, `engine/sim/link.h`, `engine/sim/link.cpp`, `apps/runner/main.cpp`, `tests/unit/sim.cpp`, `tests/together/runner.cpp`
- Modify: `CMakeLists.txt` (target `orrery-run`)

**Interfaces:**
- Consumes: `World`, `Commands`, `Command`, `Random`, `hash`, `Project`, `gather`, `ask`.
- Produces:

```cpp
struct Event { uint64_t tick; std::string name; Id about; Json data; };
class Sim {
public:
    Sim(World& world, const Commands& commands, uint64_t seed, int tickRate = 60);
    void add(std::string name, std::function<void(Sim&)> system);    // systems run in the order added
    void press(std::string_view action, double value);               // held until changed
    double held(std::string_view action) const;
    void edit(Command command);                                      // applied at the start of the next tick
    void emit(std::string name, Id about, Json data);
    void step();                                                     // one tick
    uint64_t tick() const; double seconds() const;                   // seconds is 1.0 / tickRate
    World& world(); Random& random();
    const std::vector<Event>& events() const;
    uint64_t hash() const;                                           // the world's hash, the tick and the random state
};
void sample(Schema& schema, Sim& sim);       // registers the velocity and wander components and their systems

struct Frame { std::map<std::string, double> press; std::vector<Command> edits; };
struct Replay { Id scene; uint64_t seed = 1; uint64_t ticks = 0; std::map<uint64_t, Frame> frames; std::string hash; };
Result<Replay> readReplay(std::string_view text);
std::string writeReplay(const Replay& replay);
uint64_t play(Sim& sim, const Replay& replay);                       // returns the final hash

class Link {                               // keeps a runner in step with a hub
public:
    Link(int port, std::string token, uint64_t since);
    std::vector<Command> take();           // changes that arrived since the last call, in seq order
};
```

The sample components: `velocity` with `linear` (vec3), integrated into `transform.position` each tick, and `wander` with `speed` (number, default 1), `bound` (number, default 10) and an action name `steer` (text, default `moveX`). The wander system adds `speed * (random.unit() - 0.5 + held(steer))` to `velocity.linear` x each tick, and emits `wander.left` once when the object's distance from the origin first exceeds `bound`.

`orrery-run <workspace> scene=<name or ID> ticks=<n> [seed=<n>] [record=<file>] [replay=<file>] [hub] [sample]` loads the scene from files with `gather`, steps, and prints one JSON object with `ticks`, `hash` (16 hex digits), `events`, `edits` (how many were applied) and `problems`. It doesn't sleep between ticks. With `hub` it reads `.orrery/hub.json`, polls `changes` through a `Link`, and passes each to `Sim::edit`. With `record` it writes the seed, every press and every edit with its tick. With `replay` it plays the file, and exits 1 if the final hash differs from the one recorded.

- [ ] **Step 1: Write the failing tests in `tests/unit/sim.cpp`**

```cpp
TEST_CASE("an object with a velocity moves by one sixtieth of it each tick") {
    // velocity.linear [6, 0, 0], one step
    CHECK(world.edit<orrery::Transform>(id)->position[0] == doctest::Approx(0.1));
    CHECK(sim.tick() == 1);
}
TEST_CASE("the same seed and presses give the same hash, and another seed gives a different one") {
    auto run = [&](uint64_t seed) { /* 20 wanderers, press moveX 1.0 at tick 100 and 0.0 at 200, 600 ticks */ return sim.hash(); };
    CHECK(run(1) == run(1));
    CHECK(run(1) != run(2));
}
TEST_CASE("an edit made while running lands on the next tick and is part of the result") {
    // run 600 ticks with sim.edit(set wander.speed 3) queued during tick 100, compare with the same run without it
    CHECK(withEdit != without);
}
TEST_CASE("a recorded run plays back to the same hash twice") {
    auto replay = record(/* seed 5, 20 wanderers, the presses above, one edit at tick 100, 600 ticks */);
    CHECK(orrery::hex(orrery::play(freshSim(), replay)) == replay.hash);
    CHECK(orrery::hex(orrery::play(freshSim(), replay)) == replay.hash);
}
TEST_CASE("a replay survives being written and read back") {
    CHECK(orrery::writeReplay(orrery::readReplay(orrery::writeReplay(replay)).value()) == orrery::writeReplay(replay));
}
TEST_CASE("an object that wanders past its bound says so once") {
    // one wanderer with bound 0.5, 600 ticks
    CHECK(count(sim.events(), "wander.left") == 1);
    CHECK(sim.events()[0].tick > 0);
}
TEST_CASE("an edit that fails validation is dropped and recorded as an event") {
    sim.edit({"object.set", params(id, "wander.speed", "\"fast\""), "remy"}); sim.step();
    CHECK(sim.events().back().name == "edit.refused");
}
```

- [ ] **Step 2: Write the failing tests in `tests/together/runner.cpp`**

```cpp
TEST_CASE("the runner prints the same hash for the same run and replays a recording") {
    auto first = runner("scene=Room ticks=600 seed=5 sample record=" + file);
    auto second = runner("scene=Room ticks=600 seed=5 sample");
    CHECK(first.json["hash"] == second.json["hash"]);
    CHECK(runner("scene=Room sample replay=" + file).exit == 0);
}
TEST_CASE("a replay whose recorded hash is wrong fails") {
    // change one digit of the hash in the file
    CHECK(runner("scene=Room sample replay=" + file).exit == 1);
}
TEST_CASE("a change made in the hub reaches a linked runner") {
    // start orrery-hub, start orrery-run with hub and ticks=600 at real speed (flag pace=real), set Lamp's name to "Lantern" through orrery,
    // the runner's final JSON lists an edit applied
    CHECK(result.json["edits"] == orrery::Json(1));
}
```

`pace=real` makes the runner sleep to hold the tick rate. It exists for this test and for windowed play later.

- [ ] **Step 3: Run them and see them fail**

Run: `tools/dev.ps1 test sim`
Expected: build fails, `Sim` undefined.

- [ ] **Step 4: Implement the simulation, the sample systems, replays, the link and `orrery-run`**

A system must not read the wall clock or create IDs from `Random::fresh`. `Sim::random` is the only random source.

- [ ] **Step 5: Run the tests**

Run: `tools/dev.ps1 test`
Expected: `100% tests passed`.

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "Run the game on a fixed step with replays that give the same result"
```

---

### Task 15: The stage's done-when tests

**Files:**
- Create: `tests/together/makers.cpp`, `tests/merge.ps1`
- Modify: `CMakeLists.txt` (test `merge`)

**Interfaces:**
- Consumes: `Hub`, `Server`, `ask`, the `orrery` program, git.

These are the spec's stage 0 pass marks. They add no engine code. If one fails, the fault is in an earlier task.

- [ ] **Step 1: Write `tests/together/makers.cpp`**

```cpp
TEST_CASE("eight makers edit one scene at once and every command is applied or reported back") {
    // A hub and server on a scene of 64 objects, each with a transform and a light.
    // Eight threads, makers m0 to m7, 500 commands each over HTTP:
    //   - maker k sets transform.position on every object in turn (own lane: only k writes position on objects where index % 8 == k),
    //   - every maker sets light.colour on objects where index % 8 != k's lane (different property from the lane's owner),
    //   - every maker sets light.lumens on object 0 to a value unique to that maker and count (the clash),
    //   - every tenth command is deliberately bad (lumens -1).
    CHECK(answers == 4000);                                   // every command got a result or an error
    CHECK(errors == 400);                                     // exactly the bad ones, all with code "range"
    CHECK(hub->seq() == 3600);
    // Different properties never collide:
    for (auto& [object, path, value] : lastWrittenByItsOnlyWriter) CHECK(valueNow(object, path) == value);
    // The clash: the value now is the one from the write with the highest seq.
    CHECK(valueNow(object0, "light.lumens") == valueOfHighestSeqLumensWrite);
    // Every result that carried "replaced" has exactly one matching notice for the maker named in "by".
    CHECK(noticesMatchingReplaced == resultsWithReplaced);
    CHECK(noticesTotal == resultsWithReplaced);
    // The disk agrees with the hub.
    CHECK(reloadedHash(folder, scene) == hub->hash(scene));
}
```

- [ ] **Step 2: Write `tests/merge.ps1`**

It exits 1 on the first failure.
1. Copy `samples/minimal` to a temporary folder, `git init`, commit.
2. `git worktree add ../a -b a` and `git worktree add ../b -b b`.
3. In `a`, with no hub: `orrery object.create name=Table scene=Room --maker ada`, then `orrery object.set id=<lamp> path=light.lumens value=450 --maker ada`. Commit.
4. In `b`, with no hub: `orrery object.create name=Chair scene=Room --maker bram`, then `orrery object.set id=<door> path=transform.position value=[2,0,0] --maker bram`. Commit.
5. In `a`: `git merge b` exits 0 and `git status --porcelain` is empty.
6. In `a`: `orrery validate` prints `no problems`.
7. In `a`: `orrery object.list` shows Room, Lamp, Door, Table and Chair, the lamp's lumens are `450.0` and the door's position is `[2.0, 0.0, 0.0]`.

- [ ] **Step 3: Run them**

Run: `tools/dev.ps1 test makers` and `tools/dev.ps1 test merge`
Expected: both pass. Run the makers test ten times in a row (`1..10 | ForEach-Object { tools/dev.ps1 test makers }`) and expect ten passes.

- [ ] **Step 4: Commit**

```bash
git add -A
git commit -m "Prove eight makers on one scene and a clean merge of two workspaces"
```

---

### Task 16: Benchmarks and the stage 0 budgets

**Files:**
- Create: `bench/bench.cpp`, `docs/budgets.md`
- Modify: `apps/cli/main.cpp` (`orrery bench`), `tools/dev.ps1` (`bench`), `CMakeLists.txt`

**Interfaces:**
- Consumes: everything above.
- Produces: `orrery bench [hubMemory|roundTrip|runnerStart|rebuild|all]`, printing one JSON object per benchmark with `name`, `measured`, `budget`, `unit` and `pass`, and exiting 1 if any fails.

How each is measured, on an otherwise idle machine:

| Benchmark | Measurement | Budget |
| --- | --- | --- |
| `hubMemory` | Start `orrery-hub` on a generated scene of 10,000 objects (each a transform and a light), ask `status`, read `memory`. | 200 MB |
| `roundTrip` | One client sends 10,000 `object.set` commands on that scene over HTTP, one after another. Take the median and the 99th percentile of the time from send to answer. | 1 ms median, 16.6 ms at the 99th percentile |
| `runnerStart` | Start `orrery-run` on a generated scene of 1,000 objects with `ticks=1`. Time from process creation to its output. Median of 20 starts. | 300 ms |
| `rebuild` | Add a space to `engine/world/world.cpp`, time `cmake --build --preset dev`, restore the file. Median of 5. | 5 seconds |

`roundTrip` also reports, as information with no budget, the same figures with eight clients sending at once. `runnerStart` also reports the 10,000-object scene.

- [ ] **Step 1: Write `bench/bench.cpp` and wire `orrery bench`**

Timings use `platform::now`. The generated scenes go under the system temporary folder and are deleted afterwards.

- [ ] **Step 2: Run every benchmark**

Run: `tools/dev.ps1 bench all`
Expected: four JSON objects. Record them whether or not they pass.

- [ ] **Step 3: Write `docs/budgets.md`**

One table: benchmark, budget, measured value, date, machine (CPU, RAM, disk type), commit hash. Add the two information figures under it.

- [ ] **Step 4: If a budget is missed, stop**

Report the measured figures and where the time or memory goes (enable Tracy with `-DTRACY_ENABLE=ON` for a capture) to the owner. Spec rule 10 leaves the decision with them. Don't change a budget, and don't restructure the hub or the runner to chase one before they've answered.

- [ ] **Step 5: Run the whole suite once more**

Run: `tools/dev.ps1 test`
Expected: `100% tests passed`.

- [ ] **Step 6: Commit**

```bash
git add -A
git commit -m "Measure the stage 0 budgets and record the first figures"
```

---

## Stage 0 is done when

- `tools/dev.ps1 test` passes, with the `makers` test passing ten times running and the `merge` test passing.
- `orrery-run` replays a recording to the same hash twice (Task 14).
- `docs/budgets.md` holds a measured figure for each of the four budgets, and each one either passes or has been reported to the owner.
