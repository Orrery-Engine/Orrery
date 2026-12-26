// What a command is called.
#include "command/title.h"

namespace orrery {

// Characters of a name that a title has room for. A name can be megabytes long, and every entry in
// the log would carry it twice.
constexpr size_t nameLimit = 40;


// A name as a title has it, cut where it's longer than there's room for.
static std::string shortened(const std::string& name) {
    size_t characters = 0;

    for (size_t place = 0; place < name.size(); place++) {
        // Every byte of UTF-8 starts a character, apart from those that begin with the bits 10.
        const bool starts = (name[place] & 0xC0) != 0x80;
        if (!starts) {
            continue;
        }

        if (characters == nameLimit) {
            return name.substr(0, place) + "...";
        }
        characters++;
    }

    return name;
}


// The name of the object a param points to, or the param's own text when there's none to ask.
static std::string object(const World& world, const Json& given) {
    const auto id = Id::parse(given.asText());
    if (id.ok() && world.has(id.value())) {
        return shortened(world.name(id.value()));
    }

    return shortened(given.asText());
}


// What it's called to put an object under another, or at the top.
static Wording moving(const std::string& name, const World& world, const Json& parent) {
    if (parent.isNull()) {
        return {"Move ", name, " to the top"};
    }

    return {"Move ", name, " under " + object(world, parent)};
}


// What an object.set is called, which depends on what it sets.
static Wording setting(const Json& params, const World& world) {
    const auto& path = params["path"].asText();
    const std::string name = object(world, params["id"]);

    if (path == "transform.position") {
        return {"Move ", name, ""};
    }
    if (path == "transform.rotation") {
        return {"Rotate ", name, ""};
    }
    if (path == "transform.scale") {
        return {"Scale ", name, ""};
    }
    if (path == "name") {
        return {"Rename ", name, ""};
    }
    if (path != "parent") {
        return {"Set ", name, " " + path};
    }

    return moving(name, world, params["value"]);
}


Wording wording(const Command& command, const World& before) {
    const auto& method = command.method;
    const Json& params = command.params;

    if (method == "object.set") {
        return setting(params, before);
    }
    if (method == "object.move") {
        return moving(object(before, params["id"]), before, params["parent"]);
    }
    if (method == "object.create") {
        return {"Create ", shortened(params["name"].asText()), ""};
    }
    if (method == "object.delete") {
        return {"Delete ", object(before, params["id"]), ""};
    }
    if (method == "object.add") {
        return {"Add " + params["component"].asText() + " to ", object(before, params["id"]), ""};
    }
    if (method == "object.remove") {
        const auto& component = params["component"].asText();
        return {"Remove " + component + " from ", object(before, params["id"]), ""};
    }

    if (method == "prefab.create") {
        // One that appeared on disk was made from no object, and is logged with its own name.
        const bool made = params.has("from");
        auto name = made ? object(before, params["from"]) : shortened(params["name"].asText());
        return {"Make a prefab of ", name, ""};
    }

    if (method == "asset.add") {
        const auto& file = params["file"].asText();
        // Past the last slash, or the whole of it when there's none, as npos + 1 is 0.
        return {"Add ", shortened(file.substr(file.rfind('/') + 1)), ""};
    }
    // It carries only an ID, and a world holds no assets to find the file's name in.
    if (method == "asset.remove") {
        return {"Remove a model", "", ""};
    }

    if (method == "scene.create") {
        return {"Create scene ", shortened(params["name"].asText()), ""};
    }

    return {};
}


std::string title(const Command& command, const World& before) { return title(wording(command, before), 1); }


std::string title(const Wording& parts, size_t objects) {
    const auto name = objects > 1 ? std::to_string(objects) + " objects" : parts.name;

    return parts.before + name + parts.after;
}

} // namespace orrery
