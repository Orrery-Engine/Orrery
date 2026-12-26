// Where each maker is, as the others are shown it. It's never saved, takes no seq and has no undo.
#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"

#include <limits>
#include <map>
#include <string>
#include <vector>

namespace orrery {

// Seconds a camera is shown after it was last told, and a name is held after a join or a camera.
inline constexpr double cameraLife = 3;
// Seconds a maker is listed after they were last heard from. An agent thinks for longer than
// cameraLife between two commands, so it gets this one.
inline constexpr double markerLife = 30;


// Where one maker is.
struct Sighting {
    std::string maker;
    int slot = 0; // the order presence first heard of them, which picks their colour
    Id scene;
    Json camera; // centre, distance, turn, tilt and angle. Null for a maker with no view
    std::vector<Id> selection;
    std::vector<Id> trail; // the objects it last read or changed, newest first
    std::string saying;    // what it says it's doing
    double age = 0;        // seconds since it was heard from
};


// Every maker's place. Nothing here locks, so the caller has to, and it never reads a clock: now is
// in seconds on any clock that only goes forward.
class Presence {
public:
    // Gives the name an editor is to go by, which is held from now. Its place starts empty. A name
    // an agent is working under isn't given, as the two would undo each other's work.
    std::string join(const std::string& maker, double now);
    // Everything an editor says of itself. What's empty here is empty from now on.
    void tell(const std::string& maker, Id scene, Json camera, std::vector<Id> selection, double now);
    void say(const std::string& maker, std::string text, double now);
    // An object a command of the maker's named or made.
    void touched(const std::string& maker, Id scene, Id object, double now);
    std::vector<Sighting> list(double now) const; // by name

private:
    // A time that's longer ago than anything.
    static constexpr double never = -std::numeric_limits<double>::infinity();

    struct Maker {
        int slot = 0;
        double heard = 0;
        double held = never;  // when a join or a camera last held the name
        double aimed = never; // when the camera was told
        Id scene;
        Json camera;
        std::vector<Id> selection, trail;
        std::string saying;
    };

    // The maker, heard from now. One who was off the list starts again with only their slot.
    Maker& heard(const std::string& name, double now);

    std::map<std::string, Maker> makers; // none is ever taken out, so each keeps its slot
};


// The three below read what presence.tell and presence.say were given, and refuse what isn't that.
Result<Json> readCamera(const Json& given);
Result<std::vector<Id>> readSelection(const Json& given);
Result<std::string> readSaying(const Json& given);

// The makers as a result has them, a map by name.
Json listed(const std::vector<Sighting>& sightings);

} // namespace orrery
