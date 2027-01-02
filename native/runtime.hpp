#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace bhd {
using Bytes = std::vector<uint8_t>;
using Record = std::array<int32_t, 8>;

// Both editor items use fhum50.3di and its roof-mounted .50.
inline bool armedHumvee(int type) { return type == 1276 || type == 1241; }

inline bool dispatchJeep(int type) { return type == 1239 || type == 1274 || type == 1276; }

struct Object {
    int type = 0, id = 0;
    double x = 0, y = 0, z = 0, heading = 0;
    std::string model;
    int group = 0, route = 0, waypoint = 0, stance = 0;
    int team = 0;
    uint32_t attributes = 0;
    int fov = 180, alert = 0, attackDistance = 0, removeIfMore = 0, removeIfLess = 0;
    int advancement = -1, waypointDistance = 0;
    int waypointName = 0;
    bool alive = true;
    int nextMarker = -1; // validated MED list successor, including the return leg
    std::string effectName{}; // MED target effect on type 6088
    int8_t vehiclePoint = -1; // table position for an unnumbered vehicle path
    bool repeatedTail = false; // second marker with the same final number in a verified foot path
};

inline bool squadRunner(const Object &o) {
    return o.team == 1 && (o.type == 6200 || o.type == 6217 || o.type == 6218);
}

struct Event {
    std::vector<Record> triggers, actions;
    int flags = 0, interval = 0, delay = 0;
};

// V1 journals predate versioned simulation rules. Keep named profiles for
// deterministic replay of already distributed builds.
enum class SimulationProfile { Current, Patrol, Campaign, Slots, Departure, Road, Acquisition, Launcher, Recipients, Approach, Groups, Squad };

struct Mission {
    std::string code, title, terrain;
    Object start;
    std::vector<Object> objects;
    // Ordered object indices from the active BMS player lists.
    std::vector<std::vector<size_t>> playerPaths{};
    std::vector<Event> events;
    std::string script;
    std::string primary;
    std::vector<Record> areas;
    std::vector<Record> musicZones;
    int waterLevel = 0;
    std::string environment;
    std::string tileAtlas;
    Bytes terrainEdits{};
    Bytes modelEdits{};
    size_t actorStart = 0;
    double mapZoom = .2;
    bool reverseNorth = false;
    int fogDistance = 0;
    int saveLimit = 0;
    bool satchels = false;
    SimulationProfile profile = SimulationProfile::Current;
    std::array<bool, 125> emptyOneWay{};
    bool legacyPatrolBoats = false;
    bool legacyAllyProtection = false;
    bool legacyDamage = false;
    bool retailDamage() const {
        return profile == SimulationProfile::Current && !legacyDamage && !legacyAllyProtection;
    }
    bool patrolBoatRules() const {
        return profile == SimulationProfile::Current && !legacyPatrolBoats;
    }
    bool legacyVehiclePaths = false;
    bool batchedStartup = false;
    // BMS v17 advances startup countdowns in four batches. Include blank
    // records when finding a row's slot. See probe_clock.py.
    size_t batchSize() const { return (events.size() + 3) / 4 + 1; }
    bool startupTimer(size_t index) const {
        const auto &e = events[index];
        return batchedStartup && profile == SimulationProfile::Current && e.triggers.empty() &&
               e.delay > 0 && !(e.delay & 65535) && !e.flags && !e.interval;
    }
    double eventDelay(size_t index) const {
        const auto &e = events[index];
        if (!startupTimer(index))
            return e.delay / (64. * 65536);
        unsigned cycles = ((unsigned(e.delay) >> 16) + 63) / 64;
        return (cycles * 64 + (index / batchSize() + 1) * 16) / 62.;
    }
    bool vehiclePathRules() const {
        return profile == SimulationProfile::Current && !legacyVehiclePaths;
    }
    bool squadRules() const {
        return profile == SimulationProfile::Current || profile == SimulationProfile::Squad;
    }
    bool approachRules() const {
        return squadRules() || profile == SimulationProfile::Groups ||
               profile == SimulationProfile::Approach;
    }
    bool recipientRules() const {
        return approachRules() || profile == SimulationProfile::Recipients;
    }
    bool launcherRules() const {
        return recipientRules() || profile == SimulationProfile::Launcher;
    }
    bool acquisitionRules() const {
        return launcherRules() || profile == SimulationProfile::Acquisition;
    }
    bool patrolRules() const {
        return acquisitionRules() || profile == SimulationProfile::Patrol ||
               profile == SimulationProfile::Departure || profile == SimulationProfile::Road;
    }
    bool slotRules() const { return profile == SimulationProfile::Slots; }
};

// Offset from the crosshair in units of the viewport height.
struct GunPrompt {
    double x = 0, y = 0;
    bool visible = false;
    bool fifty = false;
};

enum class WaterSound { Silent, Entry, Left, Right };
enum class Posture { Standing, Crouching, Prone };
struct Player {
    static constexpr double height(Posture pose) {
        return pose == Posture::Standing ? 1.68 : pose == Posture::Crouching ? 1.2 : .32;
    }
    double eyeHeight() const { return carrier ? height(Posture::Standing) : eyes; }
    Posture posture = Posture::Standing, previous = Posture::Standing;
    double stanceAge = 2.;
    void setPosture(Posture pose);
    explicit Player(const Object &start);
    void step(double dt, double forward, double right, double turn);
    double x, y, z, heading;
    int carrier = 0;
    bool usingGun=false;
    bool alive = true;
    int health = 100;
    WaterSound waterSound=WaterSound::Silent;
    double breath = 1.;
    bool submerged = false;
    double hurt = 0;
    double hurtHeading = -1;

  private:
    double eyes = height(Posture::Standing);
    double remainder = 0;
};

Bytes member(const std::filesystem::path &archive, const std::string &name);
enum class MapMode { Campaign, Coop, Playtest, Arena };
Mission parse(const Bytes &data, const std::string &code, MapMode mode = MapMode::Campaign);
Mission loadCoop(const std::filesystem::path &folder, const std::string &code);
std::vector<std::string> catalog(const std::filesystem::path &root);
Mission load(const std::filesystem::path &root, const std::string &code);
namespace coop { class Match; }
struct Playtest;
struct SessionRequest {
    bool host = false;
    std::vector<std::filesystem::path> args;
    std::string error;
};
int view(const std::filesystem::path &root, const std::vector<std::string> &codes, size_t initial,
         bool enhanced, const Playtest *test = nullptr, coop::Match *lan = nullptr, bool startMenu = false,
         SessionRequest *request = nullptr);
} // namespace bhd
