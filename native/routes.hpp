#pragma once
#include "events.hpp"
#include <map>
#include <algorithm>
#include <array>
#include <set>
#include <utility>

namespace bhd {
// Isolated route playback. Object indices match Mission::objects and remain
// stable. An arrival here does not confer a kill, objective or script result.
class RouteRuntime {
  public:
    explicit RouteRuntime(const Mission &mission);
    // False when the frame accumulated less than one 60 Hz route step.
    bool step(double dt, const Player &player, const EventRuntime &events);
    // Translation from simulation to presentation, one route tick behind.
    std::array<double, 3> presentationOffset(size_t index) const {
        auto it = drivers.find(index);
        if (it == drivers.end()) return {};
        auto offset = it->second.previousDelta;
        for (auto &axis : offset)
            axis *= std::clamp(1. - remainder * 60., 0., 1.);
        return offset;
    }
    static bool vehicle(const Object &object, bool patrolBoats);
    bool patrolBoat(int type) const { return armedBoats && type == 6330; }
    bool harborBoat(int type) const { return currentRules && (type == 6252 || type == 6283); }
    static bool aircraft(int type) {
        return type == 1232 || type == 1236 || type == 1243 || type == 1269 || type == 1272 ||
               type == 1287 || type == 1289 || type == 6284 || type == 4643;
    }
    static bool transport(int type) {
        return type == 1269 || type == 1236 || type == 1272 || type == 1287 || type == 1289;
    }
    // Per-instance gear depth and support heights at numbered destinations.
    // Keep the original coordinates for infantry and other vehicles.
    std::map<size_t, double> gearDepth, support, landing;
    std::map<int, int> passengers; // occupied passenger SSN to carrier SSN
    double water = 0;
    double speed(size_t index) const; // commanded patrol speed, km/h
    std::vector<Object> objects;
    int carrier = -1;
    bool visited(size_t index, int route, int number) const {
        auto driver = drivers.find(index);
        return driver != drivers.end() && driver->second.visited.count({route, number});
    }
    bool dispatched(size_t source) const { return confirmed.count(source) > 0; }
    size_t fired = 0, moving = 0, reached = 0;

    bool emptyPath(int route) const {
        return route > 0 && route < 125 && emptyOneWay[route];
    }
    bool unnumberedStart(int route) const {
        auto it = points.find({route, 0});
        return currentRules && it != points.end() && it->second < objects.size() &&
               objects[it->second].vehiclePoint == 0;
    }
    bool controls(size_t index) const { return drivers.count(index) != 0; }
    void command(const EventRuntime::Command &cmd) {
        auto &d = drivers.at(cmd.index);
        if (cmd.route) {
            auto &o = objects[cmd.index];
            o.route = cmd.route;
            o.waypoint = cmd.point;
        }
        if (cmd.flight == EventRuntime::Command::Takeoff ||
            cmd.flight == EventRuntime::Command::UnloadThenTakeoff)
            landing.erase(cmd.index);
        if (cmd.waypointZ >= 0)
            d.waypointZ = cmd.waypointZ;
        // TS04 sends a Black Hawk onto a waypoint-altitude path
        // without a speed. A separate zero-speed order holds it still.
        if (currentRules && cmd.waypointZ == 1 && objects[cmd.index].type == 1272 &&
            !d.airfield && !d.explicitSpeed)
            d.patrol = 70;
        if (cmd.patrol >= 0) {
            d.explicitSpeed = true;
            d.patrol = cmd.patrol;
        }
        if (cmd.combat >= 0)
            d.combat = cmd.combat;
    }

  private:
    bool legacyReplay, currentRules, armedBoats;
    std::array<bool, 125> emptyOneWay{};
    using Point = std::pair<int, int>;
    struct Driver {
        double patrol = 0, combat = 0, velocity = 0, coast = 0, approach = 1, roadScale = .88;
        double inbound = 1;
        bool parkedJeep = false, explicitSpeed = false;
        bool airfield = false;
        bool embassy = false;
        int waypointZ = -1;
        bool steering = false, convoy = false, markaRoad = false, columnLead = false;
        std::set<Point> visited;
        std::array<double, 3> previousDelta{};
    };
    struct Order {
        size_t index;
        int route, number, patrol, combat;
    };
    struct Rule {
        size_t source;
        std::vector<Record> conditions;
        std::vector<Order> orders;
        double delay = 0, due = -1;
        bool done = false;
        int unload = 0;
        std::vector<int> releasing;
    };
    std::map<Point, size_t> points;
    std::map<int, Record> areas;
    std::map<size_t, Driver> drivers;
    std::map<int, std::vector<size_t>> groups, singles;
    std::vector<Rule> rules;
    // Route timing dependencies are separate from the global script state.
    std::vector<bool> activated;
    std::set<size_t> confirmed;
    double elapsed = 0, remainder = 0;
    const std::vector<size_t> *targets(bool group, int id) const;
    bool matches(const Record &t, const Player &player, const EventRuntime &events) const;
    void dispatch(const Player &player, const EventRuntime &events);
    void advance(size_t index, Driver &driver, double dt);
};
} // namespace bhd
