#include "scene.hpp"
#include "ladder.hpp"
#include "gameplay.hpp"
#include "banked_view.hpp"
#include "briefing.hpp"
#include "carriage.hpp"
#include "emplacements.hpp"
#include "events.hpp"
#include "event_dialogue.hpp"
#include "combat.hpp"
#include "impact.hpp"
#include "fires.hpp"
#include "mission_fx.hpp"
#include "night_vision.hpp"
#include "hands.hpp"
#include "people.hpp"
#include "fastrope.hpp"
#include "wildlife.hpp"
#include "grass.hpp"
#include "patrol.hpp"
#include "navigator.hpp"
#include "routes.hpp"
#include "sky.hpp"
#include "shadows.hpp"
#include "weapon.hpp"
#include "water.hpp"
#include "flotation.hpp"
#include "lamps.hpp"
#include "curvature.hpp"
#include "rigid.hpp"
#include "occlusion.hpp"
#include <optional>

namespace bhd {
namespace {
// Focal length in units of viewport height, estimated from the separation
// of the Black Hawk seat backs in neutral TS02 and TS09 captures.
constexpr double worldLens = .435;
constexpr double degree = 0.017453292519943295;
Vertex facing(double heading) {
    return {std::sin(heading * degree), std::cos(heading * degree), 0};
}
Vertex eye(const Player &p, const Terrain &t) {
    return {p.x, p.y, (p.carrier ? p.z : std::max(t.height(p.x, p.y), p.z)) + p.eyeHeight()};
}
} // namespace
struct Scene::Data {
    Briefing info;
    ObjectiveNotice notice;
    EventRuntime events;
    WacRuntime wac;
    EventDialogue dialogue;
    World world;
    struct Door {
        size_t instance, joint;
        double open = 0;
    };
    std::vector<Door> doors;
    void openDoors(const Player &, double);
    std::vector<RoofLadder> ladders;
    bool useLadder(Player &, double dt, double forward, double turn);
    People people;

    FastRope cable;
    struct Ramp {
        size_t instance;
        double open = 0, rate = 0;
    };
    std::map<int, Ramp> ramps;
    Emplacements emplacements;
    std::map<size_t, size_t> gunners;

    struct Boarding {
        size_t seat;
        Vertex start, finish;
        double phase = 0;
        bool exiting = false;
        Vertex step(const Instance &hull, double dt) {
            phase = std::min(1., phase + dt);
            if (hull.type == 6252) {
                // Walk from the level pier onto the raised stern.
                if (!exiting && start.y > 1.8) {
                    auto at = start + (finish - start) * phase;
                    at.y += .18 * std::sin(phase * 3.141592653589793);
                    return hull.point(at);
                }
                // Eboat2 has a two-metre rail above the water. Climb on
                // the outside, cross the rail, then drop onto the aft deck.
                double t = exiting ? 1. - phase : phase;
                auto at = start + (finish - start) * std::clamp((t - .45) / .35, 0., 1.);
                at.y = start.y + (2.18 - start.y) * std::min(1., t / .45)
                       + (finish.y - 2.18) * std::max(0., (t - .8) / .2);
                return hull.point(at);
            }
            // Pull up over the tube before stepping down onto the deck.
            double progress = exiting ? 1. - phase : phase;
            double u = std::clamp((progress - .25) / .75, 0., 1.);
            auto at = start + (finish - start) * (u * u * (3. - 2. * u));
            double up = std::min(1., progress / .48), down = std::max(0., (progress - .65) / .35);
            at.y = start.y + (1.04 - start.y) * up + (finish.y - 1.04) * down;
            return hull.point(at);
        }
    };
    std::map<size_t, Boarding> passengerBoat;
    Boarding climb{};
    LadderGrip grip{};
    bool climbing = false;
    std::set<size_t> swimmers;
    bool harborCrossing = false, rhibLanding = false;
    bool bridgeSteps = false;

    struct Line {
        size_t instance;
        double fraction = 0, rate = 0, drop = 0;
        Vertex top{};
        size_t rider = SIZE_MAX;
        double travel = 0;
        Vertex from{};
    };
    std::map<int, Line> lines;
    std::set<size_t> descending, landed;
    // Step away from the landing point before the next rider arrives.
    // Try another direction at parapets and never cross an unsupported edge.
    struct StepOff {
        Vertex goal;
        double fall = 0;
    };
    std::map<size_t, StepOff> clearing;

    Wildlife wildlife;
    Grass grass;
    Patrol patrol;
    Navigator nav;
    Combat combat;
    Hands hands, mounted;
    bool fifty = false;
    double fired = -10;
    Impact effects;
    Fires fires;
    MissionFx missionFx;
    NightVision night;
    Rockets rockets;
    std::vector<Vertex> primaryGuns;
    std::map<int, double> nextSalvo;
    std::filesystem::path assets;
    std::vector<Object> reports;
    size_t actorStart;

    Sky sky;
    Shadows shadows;
    bool evening = false;
    Water water;
    Immersion immersion;
    std::map<int, Flotation> hulls;
    std::map<int, double> bladeRadius;
    Lamps lamps;

    RouteRuntime routes;
    std::vector<Socket> truckSeats;
    Vertex truckEntry{};
    Carriage ride, returnSeat;
    bool pickupCabin = false;
    bool boardingCabin = false;
    bool walkingDeck = false;
    // Placed RHIBs have a bare pedestal. Use the retail weapon socket
    // and keep its external mesh separate from the first-person arms.
    std::vector<Triangle> bow;
    Vertex socket{}, gunEye{}, useGun{};
    double elapsed = 0;
    std::vector<double> wheels;
    std::vector<Triangle> gun;

    BankedView bank;
    double lean = 0, turnFraction = 0;
    int roll = 0;
    double bankAngle() const { return -(17 * lean + 360 * roll * turnFraction) * degree; }

    struct Jump {
        Vertex from{}, to{};
        double duration = 0, time = 0;
        Vertex at(double u) const {
            return from + (to - from) * u + Vertex{0, 0, 4.905 * duration * duration * u * (1 - u)};
        }
    } jump;
    std::map<size_t, Jump> exits;
    std::set<int> stationary;
    struct Unloading {
        int aircraft;
        Vertex local;
        double delay;
        double fall = 0;
    };
    std::map<size_t, Unloading> unloading;

    Slot selected = Slot::Primary;
    static constexpr int packLimit = 2;
    int remaining = 0;
    std::vector<size_t> ammoBoxes;
    bool detonate = false;
    double used = -100;
    Hands chargeHands, triggerHands;
    std::vector<Triangle> charge, trigger, pack;
    std::vector<Vertex> planted;
    std::string primary;
    std::vector<Triangle> weapon;

    std::vector<uint32_t> lens;
    std::vector<float> lensDepth;
    bool enhanced = false;
    SmoothActors smooth;
    Rigid rigid;
    bool range, legacyAllyProtection, retailDamage;
    std::vector<float> depth;
    int hits = 0, shots = 0;
    double velocity = 0, kick = 0, gait = 0, stride = 0;

    struct Personal {
        Carriage ride, returnSeat;
        int carrier = -1, roll = 0;
        bool walkingDeck = false, boardingCabin = false, climbing = false;
        Boarding climb{};
        LadderGrip grip{};
        Jump jump{};
        Immersion immersion;
        double velocity = 0, kick = 0, gait = 0, stride = 0, fired = -10;
        double lean = 0, turnFraction = 0, yaw = 0;
        Slot selected = Slot::Primary;
        double fell = -1;
        Instance body{-1, 0, {}, 1, 0, 2, {}};
    };
    size_t current = 0, lead = 0, local = 0;
    std::vector<Personal> team;
    bool competitive = false, teamDeathmatch = false;
    bool shootPeer(Vertex origin, Vertex ray, double limit, int damage);
    Rig soldier;
    Instance casualty{-1, 0, {}, 1, 0, 2, {}};
    bool attemptedDeathRig = false;
    double lastFall = -1;
    void deathView(const Terrain &, Player &, double &, double);
    Motion idlePose, runPose, kneelPose, seatedPose, fallenPose;
    std::optional<Held> held;
    void poseTeam();

    // Short movement probes only need nearby static geometry. A two metre
    // margin covers a whole step, including a downward search for a deck.
    std::map<std::pair<int, int>, std::vector<size_t>> cells;
    std::vector<size_t> dynamic;
    static int cell(double x) { return int(std::floor(x / 12.)); }

    Data(const std::filesystem::path &root, const Mission &m, const Terrain &terrain);

    bool launchSwimmer(Boarding &path, const Terrain &t, int rider = -1) const;
    bool clearRail(Boarding path, const Terrain &t, int rider = -1) const;
    bool board(const Terrain &t, Vertex feet, Vertex direction, Boarding &path,
               const Object *marker = nullptr) const;
    static double deck(double z);
    void clearLanding(size_t i, const Terrain &t);
    void lower(const Terrain &t, double dt);
    bool safeExit(const Terrain &t, const Instance &obj, Vertex p, Vertex exit, Jump &jump) const;
    void leave(int id);
    void passengers(double dt, const Terrain &t);

    bool issue(Player &p, const Terrain &t, const std::vector<EventRuntime::Command> &commands);
    void vehicles(Player &p, const Terrain &t, double dt);

    void indexWorld();
    bool stairStep(Player &p, Vertex direction, double distance, double head, int obstacle) const;
    double trace(Vertex origin, Vertex ray, double limit, int *index = nullptr, int exclude = -1,
                 Vertex *normal = nullptr, bool sceneryOnly = false, bool *head = nullptr) const;
    double cast(const Terrain &t, Vertex o, Vertex ray, double limit, int source, int &index,
                Vertex *normal = nullptr, bool *head = nullptr) const;

    bool strike(int index, Vertex point, Vertex normal, int points, int team,
                bool explosive = false, int weaponSource = 0, bool playerAttack = false);
    void burst(Player &p, const Terrain &t, Vertex center, int source, int hit, Vertex point,
               Vertex ray, bool satchel = false);
    void artillery(Player &p, const Terrain &t, const WacRuntime::Strike &order);
    void projectiles(Player &p, const Terrain &t, double dt);
    void gunRuns(const Terrain &t, double dt);
    void fight(Player &p, const Terrain &t, double dt);

    bool nearGun() const;
    void resupply(const Player &p, Rifle *gun);

    void speech();
    Player camera(Player p) const;
    void shake(Player &camera, double &pitch) const;
};

const EventRuntime &Scene::missionEvents() const { return data->events; }
const Object *Scene::waypoint() const { return data ? data->nav.waypoint() : nullptr; }
const World *Scene::world() const { return data ? &data->world : nullptr; }
const std::vector<Object> &Scene::shots() const { return data->reports; }
int Scene::health(int ssn) const {
    if (auto u = data->events.life.find(ssn); u && u->structureHealth >= 0)
        return data->events.life.alive(ssn) ? u->structureHealth : 0;
    for (size_t i = data->actorStart; i < data->routes.objects.size(); ++i)
        if (data->routes.objects[i].id == ssn)
            return data->events.life.alive(ssn) ? data->combat.health(i) : 0;
    return -1;
}
const std::vector<WacRuntime::AudioRequest> &Scene::voices() const { return data->wac.audio; }
size_t Scene::actorCount() const { return data ? data->people.size() : 0; }
const std::vector<Object> &Scene::positions() const { return data->routes.objects; }
} // namespace bhd

// Private implementation files share the scene state and compile as one unit.
#include "scene/team.inl"
#include "scene/loading.inl"
#include "scene/transport.inl"
#include "scene/orders.inl"
#include "scene/collision.inl"
#include "scene/combat.inl"
#include "scene/equipment.inl"
#include "scene/ladder.inl"
#include "scene/simulation.inl"
#include "scene/death.inl"
#include "scene/render.inl"
