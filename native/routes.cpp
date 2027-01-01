#include "routes.hpp"
#include <algorithm>
#include <cmath>

namespace bhd {
namespace {
// Known deck SSNs from Campaign Co-op's insertion.py.
// BH02 also starts aboard boat 746 in the retail game. Avoid choosing a
// different vehicle just because it happens to be closest to the player.
const std::map<std::string, int> carriers = {
    {"BH01", 5},    {"BH02", 746},  {"BH03", 87},   {"BH04", 261}, {"BH06", 151},
    {"BH10", 50},   {"BH11", 157},  {"BH13", 761},  {"BH14", 91},  {"BH16", 181},
    {"BH20", 2874}, {"TS01", 69},   {"TS02", 1310}, {"TS03", 258}, {"TS04", 58},
    {"TS05", 2},    {"TS06", 1700}, {"TS09", 60},   {"TS10", 7},   {"TS11", 263}};
} // namespace

bool RouteRuntime::vehicle(const Object &object, bool patrolBoats) {
    // The BMS actor tag ends at +117. The next field can contain "null".
    auto tag = object.model.substr(0, 8);
    for (auto &c : tag)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return (patrolBoats && object.type == 6330 && (tag == "wmg_f" || tag == "wmg_vf")) ||
           (object.type == 6284 && tag == "h_apache") || tag == "g_jeep" || tag == "w_zode" ||
           tag == "wu" || tag == "wu_f" || tag == "gu" || tag == "gu_s" || tag == "g_buggy" ||
           tag.rfind("h_bhawk", 0) == 0 || tag.rfind("h_ah6", 0) == 0;
}

const std::vector<size_t> *RouteRuntime::targets(bool group, int id) const {
    const auto &index = group ? groups : singles;
    auto it = index.find(id);
    if (id <= 0 || it == index.end() || (!group && it->second.size() != 1))
        return nullptr;
    return &it->second;
}

RouteRuntime::RouteRuntime(const Mission &mission)
    : objects(mission.objects), legacyReplay(mission.slotRules()),
      currentRules(mission.profile == SimulationProfile::Current), armedBoats(mission.patrolBoatRules()),
      activated(mission.events.size()) {
    if (mission.vehiclePathRules())
        emptyOneWay = mission.emptyOneWay;
    for (const auto &a : mission.areas)
        if (!areas.emplace(a[0], a).second)
            areas[a[0]] = {};
    // sample.mis items 94..105 identify type 6005 and zero-based wpnumber.
    // BH01 routes 4..8 interleave in file order. Never sort by SSN.
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto &o = objects[i];
        if (o.type == 6005 && o.route > 0 && o.route < 125) {
            int point = mission.vehiclePathRules() && o.vehiclePoint >= 0
                            ? o.vehiclePoint
                            : o.waypoint;
            auto [it, unique] = points.emplace(Point{o.route, point}, i);
            if (!unique)
                it->second = objects.size();
        } else if (vehicle(o, armedBoats)) {
            singles[o.id].push_back(i);
            if (o.group > 0)
                groups[o.group].push_back(i);
            auto &driver = drivers.try_emplace(i).first->second;
            // The Marka formation starts at rest on separate approach
            // lists. It keeps rolling as each driver joins the shared road.
            driver.convoy = (mission.acquisitionRules() ||
                             mission.profile == SimulationProfile::Road ||
                             mission.profile == SimulationProfile::Departure) &&
                            mission.code == "BH01" && o.group >= 4 && o.group <= 8 &&
                            (armedHumvee(o.type) || o.type == 1226);
            driver.markaRoad = driver.convoy && (mission.acquisitionRules() ||
                                                  mission.profile == SimulationProfile::Road);
            driver.columnLead = driver.markaRoad && mission.acquisitionRules() &&
                                (o.group == 4 || o.group == 5);
            // The technicals in Bandit's Crossing accelerate and steer
            // like the Humvee. SSN 1138 moves 5.3 m in the first 1.6 s.
            driver.steering = driver.convoy || (armedHumvee(o.type) && o.route > 0 && o.route < 125) ||
                              (mission.patrolRules() && o.type == 1266);
            // Last Stand's relief column passes the pickup zone 42 seconds
            // after demolition. Estimate its speed separately from Marka.
            if (mission.code == "BH18" && o.group == 17 && (armedHumvee(o.type) || o.type == 1216))
                driver.roadScale = 1.12;
            // BH11 retail turns at about 35 and 42 seconds. The authored
            // speeds alone put the formation there at 59 and 69 seconds.
            // Limit this measured correction to the two approach paths.
            if (mission.code == "BH11" && (o.id == 90 || o.id == 157))
                driver.approach = 1.58;
            driver.embassy = mission.approachRules() && mission.code == "BH13" &&
                             o.type == 1236 && (o.id == 761 || o.id == 2337);
            // Jungle Airfield: calibrate both transports against the
            // radar grid during the approach and first circuit.
            driver.airfield = mission.code == "TS02" && (o.id == 1310 || o.id == 1912);
            // River Raid crosses radar rows 9, 5, 0 and -2 in 25 s
            // on the inbound leg. Leave departure and other routes alone.
            if (mission.code == "BH03" && o.id == 87)
                driver.inbound = 1.42;
            // Estimate from retail Black Hawk and Little Bird approaches in BH10
            // and BH13. Explicit mission orders, including a stop, take precedence.
            if (o.type == 1269 || o.type == 1236)
                driver.patrol = 110;
            // Kharq dispatches both rope teams without a speed order. Use
            // the Black Hawk cruise estimate until an explicit order arrives.
            if (currentRules && mission.code == "TS06" && o.type == 1289 && !o.route)
                driver.patrol = 70;
        }
    }
    // The test lanes dispatch one parked jeep per group. A mixed convoy
    // shares a pace with its trucks, including the BH19 front and rear guards.
    if (mission.vehiclePathRules())
        for (const auto &entry : groups) {
            // TS03 group 57 contains two technicals with the same handling.
            if (entry.second.size() > 1) {
                if (entry.second.size() != 2)
                    continue;
                int a = objects[entry.second.front()].type, b = objects[entry.second.back()].type;
                if (std::min(a, b) != 1239 || std::max(a, b) != 1274)
                    continue;
            }
            for (auto index : entry.second) {
                const auto &o = objects[index];
                auto &driver = drivers.at(index);
                driver.parkedJeep = !o.route && !driver.convoy && dispatchJeep(o.type);
            }
        }
    auto ride = carriers.find(mission.code);
    if (ride != carriers.end())
        if (auto indices = targets(false, ride->second))
            carrier = int(indices->front());

    std::set<size_t> dependencies;
    for (const auto &event : mission.events)
        for (const auto &t : event.triggers)
            if (t[1] == 3 && t[2] == 0 && t[3] >= 0)
                dependencies.insert(size_t(t[3]));
    for (size_t source = 0; source < mission.events.size(); ++source) {
        const auto &event = mission.events[source];
        // Match the timing model in events.cpp. Unresolved repeats and
        // nonstandard trigger logic do not issue movement orders.
        if (event.interval || event.delay < 0 ||
            (event.flags != 0 && !(event.flags == 2 && event.triggers.empty())))
            continue;
        Rule rule;
        rule.source = source;
        rule.delay = mission.eventDelay(source);
        rule.conditions = event.triggers;
        // BH10 couples a takeoff order with releasing the insertion team.
        // The passenger can cross the rooftop trigger inside the cabin.
        for (const auto &a : event.actions)
            if (!a[0] && a[1] == 21 && a[2] == 15 && a[4] == 0 && a[5] == -1 && a[6] == -1 && !a[7])
                rule.releasing.push_back(a[3]);
        for (const auto &a : event.actions) {
            if (a[0] || a[6] != -1 || a[7])
                continue;
            bool group = a[1] == 1 || a[1] == 3 || a[1] == 11;
            if (!group && a[1] != 19 && a[1] != 21 && a[1] != 23)
                continue;
            auto indices = targets(group, a[3]);
            if (!indices)
                continue;
            if (!rule.releasing.empty() && (a[1] == 3 || a[1] == 21) && a[2] == 28 && a[4] == 5 &&
                carrier >= 0 &&
                std::find(indices->begin(), indices->end(), size_t(carrier)) != indices->end())
                rule.unload = objects[carrier].id;
            // sample.mis event 1 redirects group 4 to waypoint list 4.
            // The compiled format moves the action subtype into word 2.
            // Editor names GROUP_VELOCITY, SINGLE_VELOCITY, VELOCITY_KPH
            // and SPEEDKMH distinguish these values from distance fields.
            Order order{0, 0, 0, -1, -1};
            if ((a[1] == 1 || a[1] == 19) && !a[2] && a[4] > 0 && a[4] < 125 && a[5] >= -1) {
                order.route = a[4];
                order.number = a[5];
                if (order.number != 0 && unnumberedStart(order.route))
                    continue;
                auto it = points.find({order.route, order.number});
                if (emptyPath(order.route) &&
                    (!group || order.number != 0 ||
                     !std::all_of(indices->begin(), indices->end(), [&](size_t index) {
                         return dispatchJeep(objects[index].type);
                     })))
                    continue;
                if (!emptyPath(order.route) && order.number >= 0 &&
                    (it == points.end() || it->second == objects.size()))
                    continue;
            } else if (a[5] == -1 && a[4] >= 0) {
                if ((a[1] == 11 || a[1] == 23) && !a[2])
                    order.patrol = order.combat = a[4];
                else if ((a[1] == 3 || a[1] == 21) && a[2] == 30)
                    order.patrol = a[4];
                else if ((a[1] == 3 || a[1] == 21) && a[2] == 29)
                    order.combat = a[4];
                else
                    continue;
            } else
                continue;
            for (auto i : *indices) {
                order.index = i;
                rule.orders.push_back(order);
            }
        }
        // BH06 event 6 and BH16 event 4 depend on an earlier event which
        // starts no vehicle. Retain its conditions and clock, never its
        // unrelated effects. An empty editor placeholder is not a trigger.
        if (!rule.orders.empty() || (dependencies.count(source) && !event.actions.empty()))
            rules.push_back(std::move(rule));
    }
}

bool RouteRuntime::matches(const Record &t, const Player &p, const EventRuntime &e) const {
    if (e.life.accepts(t))
        return e.life.matches(t, p);
    // Bit 1 joins predicates in retail trigger lists. Requiring every
    // positive predicate to match also covers BH06's pair of area tests.
    if ((t[0] != 0 && t[0] != 2) || t[6] != -1 || t[7])
        return false;
    if (t[1] == 3 && t[2] == 0 && t[4] == -1 && t[5] == -1)
        return (size_t(t[3]) < e.triggered.size() && e.triggered[t[3]]) ||
               (size_t(t[3]) < activated.size() && activated[t[3]]);
    if (t[1] == 4 && t[2] == 1 && t[5] == -1) {
        auto v = e.variables.find(t[3]);
        return v != e.variables.end() && v->second == t[4];
    }
    if (t[1] != 1 && t[1] != 2)
        return false;
    const bool group = t[1] == 1;
    const bool local = t[3] == (group ? 1 : 10000);
    auto indices = targets(group, t[3]);
    if (t[2] == 10 && t[5] == -1) {
        auto it = areas.find(t[4]);
        if (it == areas.end())
            return false;
        const auto &a = it->second;
        if (!validArea(a))
            return false;
        if (local)
            return contains(a, p);
        // Single-vehicle groups avoid guessing ANY vs ALL logic.
        if (!indices || indices->size() != 1)
            return false;
        const auto &o = objects[indices->front()];
        return contains(a, o);
    }
    // Reached Waypoint is satisfied by the first group member.
    if (t[2] == 7 && !local && indices)
        return std::any_of(indices->begin(), indices->end(), [&](size_t i) {
            return drivers.at(i).visited.count({t[4], t[5]}) != 0;
        });
    return false;
}

void RouteRuntime::dispatch(const Player &player, const EventRuntime &events) {
    for (auto &rule : rules) {
        if (rule.done || events.directs(rule.source) ||
            (rule.unload && player.carrier == rule.unload))
            continue;
        if (rule.unload && std::any_of(rule.releasing.begin(), rule.releasing.end(), [&](int id) {
                auto seat = passengers.find(id);
                return seat != passengers.end() && seat->second == rule.unload &&
                       events.life.alive(id);
            }))
            continue;
        if (rule.due < 0) {
            if (!std::all_of(rule.conditions.begin(), rule.conditions.end(),
                             [&](const Record &t) { return matches(t, player, events); }))
                continue;
            rule.due = elapsed + rule.delay;
        }
        if (elapsed + 1e-9 < rule.due)
            continue;
        bool complete = !rule.orders.empty();
        for (const auto &order : rule.orders) {
            auto &o = objects[order.index];
            auto &driver = drivers.at(order.index);
            if (order.route) {
                int point = order.number;
                // MED labels -1 as the nearest waypoint. Resolve when the
                // order is issued, separately for each member of the group.
                if (point < 0) {
                    double best = INFINITY;
                    for (auto it = points.lower_bound({order.route, 0});
                         it != points.end() && it->first.first == order.route; ++it) {
                        if (it->second == objects.size())
                            continue;
                        const auto &goal = objects[it->second];
                        double d = std::hypot(o.x - goal.x, o.y - goal.y, o.z - goal.z);
                        if (d < best) {
                            point = it->first.second;
                            best = d;
                        }
                    }
                    if (point < 0) {
                        complete = false;
                        continue;
                    }
                }
                o.route = order.route;
                o.waypoint = point;
            }
            if (order.patrol >= 0) {
                driver.explicitSpeed = true;
                driver.patrol = order.patrol;
            }
            if (order.combat >= 0)
                driver.combat = order.combat;
        }
        rule.done = true;
        if (complete)
            confirmed.insert(rule.source);
        activated[rule.source] = true;
        if (!rule.orders.empty())
            ++fired;
    }
}

double RouteRuntime::speed(size_t index) const {
    auto it = drivers.find(index);
    return it == drivers.end() ? 0.0 : it->second.patrol;
}

void RouteRuntime::advance(size_t index, Driver &driver, double dt) {
    auto &o = objects[index];
    if (auto it = landing.find(index); it != landing.end()) {
        double drop = std::max(0., o.z - it->second);
        o.z -= std::min(drop, dt * std::clamp(drop * .9, .45, 4.));
        // Hold the descent without discarding the departure speed.
        driver.velocity = 0;
        if (o.type == 1232)
            driver.patrol = 0;
        return;
    }
    bool afloat = water > 0 && (o.type == 6214 || o.type == 6324 || o.type == 1256 ||
                                harborBoat(o.type) || patrolBoat(o.type));
    if (afloat)
        o.z = water;
    double remaining = driver.patrol * dt / 3.6;
    const bool airfield = driver.airfield && (o.route == 1 || o.route == 4 || o.route == 7);
    const bool embassy = driver.embassy && (o.route == 19 || o.route == 31) && driver.patrol == 110;
    const bool altitudeFlight = currentRules && o.type == 1272 && !driver.airfield &&
                                driver.waypointZ == 1;
    const bool hawk = altitudeFlight || (!legacyReplay && (o.type == 1287 || o.type == 1289));
    const bool aircraft = hawk || airfield || o.type == 1269 || o.type == 1236 || o.type == 1232;
    const double scale = airfield                         ? 1.52
                         : (o.route == 2 || o.route == 14) ? driver.approach
                         : o.route == 40                  ? driver.inbound
                                                          : 1.;
    remaining *= scale;
    // Measured from the retail MH-53 approach. At 140 in MED, the
    // transport crosses about 62 metres per second before slowing.
    if (o.type == 6284) {
        const double speed = driver.patrol * 1.58 / 3.6;
        driver.velocity = speed > 0 ? speed : std::max(0., driver.velocity - 8. * dt);
        remaining = driver.velocity * dt;
    }
    // LAVs share the Humvee convoy speed and acceleration. Advancing
    // them at full speed from rest made them overtake on the first leg.
    const bool road = o.type == 1216 || armedHumvee(o.type) || o.type == 1226 || o.type == 1288;
    if (hawk || embassy) {
        // Both Black Hawk variants cover about 120 m in 347 retail ticks
        // at MED speed 50. Estimate their different run-ups from the
        // distance travelled before the first save, including the turn.
        // The Little Birds cover 476 m between retail ticks 215 and
        // 1218. Starting at cruise would put both about 32 m ahead.
        double goal = driver.patrol * .429;
        // Stationary 1272 on a straight path, ticks 340 to 783.
        // MED 25 covered 77.93 m. The default covered 209.58 m
        // including the slowdown at the first waypoint.
        if (altitudeFlight)
            goal = driver.patrol * .436;
        if (embassy) {
            // Slow inside the authored radius. Only crossing the
            // marker counts as arrival for the event clock.
            goal = 29.46;
            auto it = points.find({o.route, o.waypoint});
            if (it != points.end() && it->second < objects.size()) {
                const auto &target = objects[it->second];
                if (std::hypot(target.x - o.x, target.y - o.y) < target.waypointDistance)
                    goal = 20.;
            }
        }
        const double before = driver.velocity;
        double acceleration = o.type == 1287 ? 9. : 7.6;
        if (altitudeFlight)
            acceleration = goal / 2.7;
        if (embassy)
            acceleration = o.id == 761 ? 13.25 : (o.waypoint == 0 ? 14. : 10.5);
        driver.velocity = goal > 0 ? before + std::clamp(goal - before, -10.5 * dt, acceleration * dt)
                                   : 0;
        remaining = goal > 0 ? (before + driver.velocity) * .5 * dt : 0;
    } else if (aircraft) {
        // The rooftop approach slows over the leg after the speed change.
        // An explicit stop is immediate. A new flight starts at cruise speed.
        const double goal = driver.patrol * scale / 3.6;
        driver.velocity = goal > 0 ? std::max(goal, driver.velocity - 10.5 * dt) : 0;
        remaining = driver.velocity * dt;
    }
    const bool jeep = driver.parkedJeep && o.route > 0;
    if (driver.steering || jeep) {
        // Radar observations along the opening straight show about 7.85
        // m/s at 30 km/h, reached after two seconds. The first right turn
        // takes 3.3 seconds. Integrate along the hull, not toward a waypoint
        // sideways while the wheels are still turning.
        auto it = points.find({o.route, o.waypoint});
        if (it == points.end() || it->second >= objects.size()) {
            // A dispatch to an empty list brakes from the current speed.
            // The retail technicals travel another 13 m before stopping.
            bool braking = emptyPath(o.route);
            if (jeep && (braking || driver.coast > 0) && driver.velocity > 0) {
                double before = driver.velocity;
                driver.velocity = std::max(0., before - (braking ? 3.8 : 8.) * dt);
                double travel = (before + driver.velocity) * .5 * dt;
                double heading = o.heading * .017453292519943295;
                o.x += travel * std::sin(heading);
                o.y += travel * std::cos(heading);
            }
            if (!braking) {
                driver.coast -= dt;
                if (driver.coast <= 0)
                    driver.velocity = 0;
            }
            return;
        }
        const auto &target = objects[it->second];
        double dx = target.x - o.x, dy = target.y - o.y;
        double distance = std::hypot(dx, dy);
        constexpr double rad = .017453292519943295;
        double error = std::remainder(std::atan2(dx, dy) / rad - o.heading, 360.);
        // At tick 527 the lead Humvee is still approaching its third
        // marker. A large arrival radius releases the road order early.
        const bool approach = driver.convoy && o.route >= 4 && o.route <= 8;
        // The 20 km/h Humvee approaches on a short list. In the original
        // save it has already joined the road while still 1.5 m off the
        // last marker. The slower Humvees approach closer before turning.
        const bool fastMerge = driver.markaRoad && armedHumvee(o.type) && approach && driver.patrol > 15;
        const double arrival = fastMerge ? 1.6 : approach ? 1. : driver.convoy ? 1.4 : 2.2;
        // Ease off small corrections as the front of the truck reaches
        // a marker. A hard steering lock stays engaged around corners.
        if (std::abs(error) < 30)
            error *= std::clamp((distance - arrival) / (5 - arrival), 0., 1.);
        // The second Humvee starts more slowly on its approach. Estimate the
        // shared road pace from SSNs 4 and 9 between ticks 763 and 1139.
        double pace = approach ? (o.type == 1226 ? .715 : .835) : driver.convoy ? .875 : .945;
        double cornerSpeed = 5.85;
        if (fastMerge)
            pace = .70;
        if (driver.markaRoad && armedHumvee(o.type) && o.route == 2) {
            pace = .88;
            // On short legs the Humvees lose speed through successive
            // turns. Exclude the merge, which begins off the shared road.
            if (o.waypoint >= 2 && std::abs(error) > 6) {
                auto prev = points.find({o.route, o.waypoint - 1});
                if (prev != points.end() && prev->second < objects.size()) {
                    const auto &start = objects[prev->second];
                    if (std::hypot(start.x - target.x, start.y - target.y) < 14.)
                        cornerSpeed = 5.;
                }
            }
        }
        // On the faster road order the mounted Humvee retains more speed
        // through the bend than the trailing escorts. The lead pair keep
        // rolling too. Estimates from the 4203 and 5027 retail snapshots.
        if (driver.markaRoad && o.route == 2 && driver.patrol >= 35) {
            if (carrier >= 0 && index == size_t(carrier)) {
                pace = .93;
                cornerSpeed = 6.5;
            } else if (o.type == 1226) {
                pace = .90;
                cornerSpeed = 7.;
            } else if (o.group == 4) {
                // Group 4 sets the column's pace. Using the trailing
                // escorts' corner speed lets the second Humvee overtake the lead.
                pace = .89;
                cornerSpeed += 1.15;
            }
        }
        // The leading pair slow before leaving the village road. The
        // trailing vehicles keep closing the gap. At tick 5279 the second Humvee
        // is still approaching the first marker on the next list.
        if (driver.columnLead && o.route == 3 && driver.patrol >= 35)
            pace = .90;
        // Two TS03 jeeps reached about 10 m/s on a Weapons Range straight
        // without a velocity order. Preserve explicit stops and slower speeds.
        double cruise = driver.patrol * pace / 3.6;
        if (jeep) {
            cruise = driver.explicitSpeed ? std::min(driver.patrol * .5, 10.) : 10.;
            cornerSpeed = 9.;
        }
        double goal = std::abs(error) > 6 ? std::min(cornerSpeed, cruise) : cruise;
        if (driver.columnLead && o.route == 2 && target.nextMarker < 0 &&
            !points.count({o.route, o.waypoint + 1})) {
            constexpr double rolling = 4.5, braking = 3.5;
            double remainingRoad = std::max(0., distance - arrival);
            goal = std::min(goal, std::sqrt(rolling * rolling + 2 * braking * remainingRoad));
        }
        double before = driver.velocity;
        double acceleration = driver.convoy ? 1.83 : 3.85;
        driver.velocity += std::clamp(goal - before, -5. * dt, acceleration * dt);
        double travel = (before + driver.velocity) * .5 * dt;
        if (travel <= 0)
            return;
        double turnRadius = driver.convoy ? 8.5 : 9.;
        double limit = std::min((jeep ? 65. : 28.) * dt, travel / (turnRadius * rad));
        double turn = std::clamp(error, -limit, limit);
        double heading = (o.heading + .5 * turn) * rad;
        o.heading = std::remainder(o.heading + turn, 360.);
        o.x += travel * std::sin(heading);
        o.y += travel * std::cos(heading);
        if (driver.waypointZ != 0)
            o.z += (target.z - o.z) * (distance <= travel ? 1 : travel / distance);
        double after = std::hypot(target.x - o.x, target.y - o.y);
        // The rear axle can pass beside a marker during a tight turn.
        // Limit the pass test to the immediate street corner.
        if (after <= arrival || (distance < 6 && after > distance)) {
            driver.visited.insert(it->first);
            ++reached;
            o.waypoint = target.nextMarker >= 0 ? target.nextMarker : o.waypoint + 1;
            if (!points.count({o.route, o.waypoint}))
                driver.coast = jeep ? driver.velocity / 8. : .1;
        }
        return;
    }
    const bool riverBoat = !legacyReplay && afloat && o.type == 1256;
    const bool assaultBoat = currentRules && afloat && o.type == 6214;
    if (assaultBoat) {
        // SSN 258 accelerates from rest and reaches about 13.5 m/s
        // at the authored speed 30 on the TS03 river approach.
        double before = driver.velocity;
        driver.velocity += std::clamp(driver.patrol * .45 - before, -4.5 * dt, 4.5 * dt);
        remaining = (before + driver.velocity) * .5 * dt;
    }
    if (riverBoat) {
        // BH02 boat 746 covers 28.1 m in 715 ticks at patrol speed 10.
        // At speed 5 it covers 4.46 m in 226 ticks before coasting to rest.
        double before = driver.velocity;
        double cruise = driver.patrol * .240;
        driver.velocity += std::clamp(cruise - before, -2.7 * dt, 9. * dt);
        remaining = (before + driver.velocity) * .5 * dt;
    }
    if (o.type == 1288) {
        // The covered truck starts in motion. BH20 reaches the west
        // end of the street (137 metres) about 19 seconds into the drive.
        remaining *= .85;
    } else if (road) {
        // Ground convoy acceleration and effective cruising speed estimated
        // from the retail warehouse departure and pass in Marka Breakdown.
        const double goal = driver.patrol * driver.roadScale / 3.6;
        const double before = driver.velocity;
        driver.velocity += std::clamp(goal - before, -5. * dt, 2.1 * dt);
        remaining = (before + driver.velocity) * .5 * dt;
    }
    // Only a validated list can skip a gap or return to its first point.
    double turnBudget = dt * (embassy ? 58 : aircraft ? 35 : 75);
    double climb = (embassy ? 8. : 4.) * dt;
    while (remaining > 0) {
        auto it = points.find({o.route, o.waypoint});
        if (it == points.end() || it->second >= objects.size()) {
            driver.coast -= dt;
            if (driver.coast <= 0)
                driver.velocity = 0;
            break;
        }
        const auto &target = objects[it->second];
        double altitude = afloat ? water : target.z - (embassy ? .2 : hawk ? .1 : 0.);
        if ((aircraft || transport(o.type) || driver.waypointZ == 1) && gearDepth.count(index) &&
            support.count(it->second))
            altitude = std::max(altitude, support.at(it->second) + gearDepth.at(index));
        if (o.type == 6284 && water > 0 && driver.waypointZ == 1)
            altitude = std::max(altitude, water + 2.);
        if (driver.waypointZ == 0)
            altitude = std::max(o.z, water);
        double dx = target.x - o.x, dy = target.y - o.y, dz = altitude - o.z;
        if (hawk || embassy) {
            // Both retail aircraft have already levelled off within 80 m
            // of the first turn. Altitude changes independently of speed.
            double rise = std::clamp(dz, -climb, climb);
            o.z += rise;
            climb -= std::abs(rise);
            dz = 0;
        }
        double distance = std::hypot(dx, dy, dz);
        if (std::hypot(dx, dy) > (aircraft && !embassy ? .05 : 0.)) {
            double wanted = std::atan2(dx, dy) * 180.0 / 3.141592653589793;
            const double track = wanted;
            // The pilot starts yawing before crossing the marker. The
            // aircraft still tracks the incoming leg during this turn.
            if (embassy && distance < 5.) {
                auto next = points.find({o.route, target.nextMarker >= 0 ? target.nextMarker : o.waypoint + 1});
                if (next != points.end() && next->second < objects.size()) {
                    const auto &exit = objects[next->second];
                    if (std::hypot(exit.x - target.x, exit.y - target.y) > .05)
                        wanted = std::atan2(exit.x - target.x, exit.y - target.y) * 180. / 3.141592653589793;
                }
            }
            if (road || aircraft) {
                double error = std::remainder(wanted - o.heading, 360.);
                // Project forward motion onto the new leg, permitting some
                // sideways flight while the pilot swings the nose around.
                if (aircraft) {
                    const double drift = std::remainder(track - o.heading, 360.);
                    remaining *= std::max(.35, std::cos(drift * .017453292519943295));
                }
                double turn = std::clamp(error, -turnBudget, turnBudget);
                o.heading = std::remainder(o.heading + turn, 360.);
                turnBudget = std::max(0., turnBudget - std::abs(turn));
                // Estimate retained speed halfway between full speed
                // and its projection onto the outgoing leg.
                if (embassy && remaining >= distance)
                    driver.velocity *= .5 + .5 * std::cos(error * .017453292519943295);
            } else
                o.heading = wanted;
        }
        // Estimate a one metre margin inside the MED radius. Boat 746
        // already slowed near point 4 (radius 2), but the stop at point
        // 5 (radius 1) had not fired with 0.39 m left. Keep momentum.
        if ((riverBoat || assaultBoat) && target.waypointDistance > 0 && distance <= target.waypointDistance - 1.) {
            driver.visited.insert(it->first);
            ++reached;
            o.waypoint = target.nextMarker >= 0 ? target.nextMarker : o.waypoint + 1;
            if (o.waypoint <= target.waypoint)
                break;
            continue;
        }
        if (remaining + 1e-9 < distance) {
            o.x += dx * remaining / distance;
            o.y += dy * remaining / distance;
            o.z += dz * remaining / distance;
            break;
        }
        o.x = target.x;
        o.y = target.y;
        // A vertical leg can take multiple ticks, even at identical XY.
        if ((hawk || embassy) && std::abs(o.z - altitude) > 1e-9)
            break;
        o.z = altitude;
        remaining -= distance;
        driver.visited.insert(it->first);
        ++reached;
        o.waypoint = target.nextMarker >= 0 ? target.nextMarker : o.waypoint + 1;
        if (o.waypoint <= target.waypoint)
            break; // At most one wrap per tick, even for coincident points.
        // Consecutive route lists can meet at the same junction. Give
        // the event clock time to dispatch the next list before braking.
        if (road && !points.count({o.route, o.waypoint})) {
            driver.coast = .1;
            break;
        }
    }
}

bool RouteRuntime::step(double dt, const Player &player, const EventRuntime &events) {
    if (!std::isfinite(dt) || dt < 0 || dt > 60)
        return false;
    constexpr double tick = 1. / 60.;
    if (water > 0)
        for (auto &[i, driver] : drivers)
            if (objects[i].type == 1256 || objects[i].type == 6214 ||
                harborBoat(objects[i].type) || patrolBoat(objects[i].type))
                objects[i].z = water;
    remainder += dt;
    dispatch(player, events);
    const bool advanced = remainder + 1e-10 >= tick;
    while (remainder + 1e-10 >= tick) {
        for (auto &[index, driver] : drivers) {
            const auto &o = objects[index];
            const auto *unit = events.life.find(o.id);
            const double x = o.x, y = o.y, z = o.z;
            if (!unit || (unit->active && !unit->dead))
                advance(index, driver, tick);
            driver.previousDelta = {x - o.x, y - o.y, z - o.z};
        }
        remainder -= tick;
        elapsed += tick;
        dispatch(player, events);
    }
    moving = 0;
    for (const auto &[index, driver] : drivers) {
        const auto &o = objects[index];
        auto it = points.find({o.route, o.waypoint});
        if (!landing.count(index) && (driver.patrol > 0 || (driver.parkedJeep && !driver.explicitSpeed)) &&
            it != points.end() && it->second < objects.size())
            ++moving;
    }
    return advanced;
}
} // namespace bhd
