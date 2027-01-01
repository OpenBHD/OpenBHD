#pragma once
#include "actors.hpp"
#include "routes.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>

namespace bhd {
// Ground patrols share the scene's mutable object positions. A dispatch
// here never marks an unrelated mission action or objective as completed.
class Patrol {
    using Point = std::pair<int, int>;
    struct Walker {
        int gate = -1, patrol = -1, combat = -1;
        std::set<Point> visits;
        int circuit = 0;
        double pause = 0;
        bool walkToStart = false;
        bool moved = false, leavingSeat = false, orderedPath = false;
        size_t destination = SIZE_MAX;
        // Group 1 can have the local player as its leader. Follow the
        // turns he actually took rather than cutting straight through walls.
        std::vector<Vertex> trail;
        unsigned slot = 0;
        bool trailing = false;
        Vertex spread{};
        bool crowded = false;
    };
    struct Rule {
        size_t source;
        double delay;
        std::vector<Record> triggers, orders;
        double due = -1;
    };
    std::map<Point, size_t> markers;
    std::set<Point> privateSlots;
    std::map<int, Record> areas;
    std::map<size_t, Walker> walkers;
    std::set<size_t> passengers;
    std::map<int, std::vector<size_t>> singles, groups;
    std::vector<Rule> rules;
    std::vector<bool> dispatched;
    size_t count;
    double elapsed = 0;
    bool currentRules, squadRules, currentProfile, patrolBoats;
    Vertex start;
    size_t rosterRevision = 0;

    const std::vector<size_t> *targets(bool group, int id) const {
        const auto &index = group ? groups : singles;
        auto it = index.find(id);
        if (id <= 0 || it == index.end() || (!group && it->second.size() != 1))
            return nullptr;
        return &it->second;
    }
    bool occurred(int id, const EventRuntime &events) const {
        return id >= 0 && size_t(id) < dispatched.size() &&
               (dispatched[id] || (size_t(id) < events.triggered.size() && events.triggered[id]));
    }
    // Group 1 is Blue Players. In retail BH19 all three list-126
    // soldiers follow the local player without a numbered AI leader.
    void updateTrail(size_t i, Walker &walker, const std::vector<Object> &objects, const Player &p,
                     const EventRuntime &events) const {
        const auto &o = objects[i];
        // A rescued pilot follows the centre of the trail. A direct line
        // to the player cuts the corner at the TS04 bridge approach.
        bool escort = currentProfile && o.type == 6368 && o.route == 127;
        if (!escort && o.group != 1 && walker.trail.empty())
            return;
        const auto *unit = events.life.find(o.id);
        if ((!escort && (o.group != 1 || o.route != 126)) || !followOrder(o.route, o.waypoint) || !unit ||
            unit->team != 1 || !p.alive || p.carrier || !events.life.alive(o.id) ||
            (walker.gate != -1 && !occurred(walker.gate, events))) {
            walker.trailing = false;
            walker.trail.clear();
            return;
        }
        auto &path = walker.trail;
        if (!path.empty() && std::hypot(p.x - path.back().x, p.y - path.back().y) > 12) {
            path.clear();
            walker.trailing = false;
        }
        if (path.empty() || std::hypot(p.x - path.back().x, p.y - path.back().y) >= .75) {
            path.push_back({p.x, p.y, p.z});
            if (path.size() > 128)
                path.erase(path.begin());
        }
        if (!walker.trailing && path.size() > 2 && std::hypot(p.x - o.x, p.y - o.y) > 5.) {
            walker.trailing = true;
            if (escort) {
                walker.slot = 1;
                return;
            }
            auto &members = groups.at(o.group);
            walker.slot = unsigned(std::find(members.begin(), members.end(), i) - members.begin());
        }
    }
    bool matches(const Record &t, const std::vector<Object> &objects, const Player &p,
                 const EventRuntime &events) const {
        if (t[6] != -1 || t[7])
            return false;
        if (events.life.accepts(t))
            return events.life.matches(t, p);
        // Do not infer a negative from an unimplemented dependency.
        if (t[0] != 0 && t[0] != 2)
            return false;
        if (t[1] == 3 && !t[2] && t[4] == -1 && t[5] == -1)
            return occurred(t[3], events);
        if (t[1] == 4 && t[2] == 1 && t[5] == -1) {
            auto it = events.variables.find(t[3]);
            return it != events.variables.end() && it->second == t[4];
        }
        if (t[1] != 1 && t[1] != 2)
            return false;
        bool group = t[1] == 1;
        auto indices = targets(group, t[3]);
        // MED manual p.32: the first member to reach the point is enough.
        if (t[2] == 7 && indices)
            return std::any_of(indices->begin(), indices->end(),
                               [&](size_t index) { return visited(index, t[4], t[5]); });
        if (t[2] != 10 || t[5] != -1)
            return false;
        auto area = areas.find(t[4]);
        if (area == areas.end())
            return false;
        auto &a = area->second;
        if ((!group && t[3] == 10000) || (group && t[3] == 1 && !indices))
            return p.alive && contains(a, p);
        if (!indices || indices->size() != 1)
            return false;
        auto &o = objects[indices->front()];
        return events.life.alive(o.id) && contains(a, o);
    }

    // MED renders argument -1 as "nearest waypoint in list". Choose at
    // dispatch time, separately for each member of a group.
    int nearest(int route, const Object &o, const std::vector<Object> &objects) const {
        double best = INFINITY;
        int selected = -1;
        for (auto it = markers.lower_bound({route, 0});
             it != markers.end() && it->first.first == route; ++it) {
            if (it->second >= count)
                return -1;
            auto &point = objects[it->second];
            double d = std::hypot(o.x - point.x, o.y - point.y);
            if (d < best) {
                best = d;
                selected = it->first.second;
            } else if (d == best)
                selected = -1;
        }
        return selected;
    }
    size_t targetIndex(int id) const {
        auto match = targets(false, id);
        return match ? match->front() : SIZE_MAX;
    }
    static bool followOrder(int route, int point) {
        return (route == 126 || route == 127) && (point == -1 || point == 0);
    }
    // MED manual, Special Waypoints: list 126 follows the one member
    // of this group on an ordinary path. Re-evaluate after redirects
    // and deaths. Never choose a leader based on object order.
    size_t leader(int group, const std::vector<Object> &objects, const Lifecycle &life) const {
        auto members = targets(true, group);
        size_t selected = SIZE_MAX;
        if (!members)
            return selected;
        for (auto i : *members) {
            const auto &o = objects[i];
            if (o.group != group || o.route <= 0 || o.route >= 125 || !life.alive(o.id) ||
                (!walkers.count(i) && !RouteRuntime::vehicle(o, patrolBoats)))
                continue;
            auto first = markers.lower_bound({o.route, 0});
            if (first == markers.end() || first->first.first != o.route || first->second >= count)
                continue;
            if (selected != SIZE_MAX)
                return SIZE_MAX;
            selected = i;
        }
        return selected;
    }
    static void teleport(Object &o, const Object &to) {
        o.x = to.x;
        o.y = to.y;
        o.z = to.z;
        o.heading = to.heading;
    }
    bool order(const Record &a, std::vector<Object> &objects) {
        auto indices = targets(a[1] == 1 || a[1] == 3, a[3]);
        if (!indices)
            return false;
        bool applied = false;
        for (auto i : *indices) {
            auto it = walkers.find(i);
            if (it == walkers.end())
                continue;
            auto &walker = it->second;
            auto &o = objects[i];
            if (a[1] == 1 || a[1] == 19) {
                int n = a[5];
                size_t destination = SIZE_MAX;
                if (a[4] == 125) {
                    destination = targetIndex(n);
                    if (destination >= count)
                        continue;
                } else if (!followOrder(a[4], n)) {
                    if (privateSlots.count({a[4], n}))
                        continue;
                    if (n == -1)
                        n = nearest(a[4], o, objects);
                    auto point = markers.find({a[4], n});
                    if (point == markers.end() || point->second >= count)
                        continue;
                }
                walker.orderedPath = currentRules && a[4] > 0 && a[4] < 125;
                walker.walkToStart = false;
                walker.destination = destination;
                o.route = a[4];
                o.waypoint = n;
                walker.gate = -1;
            } else if (a[2] == 30)
                walker.patrol = a[4];
            else
                walker.combat = a[4];
            applied = true;
        }
        return applied;
    }
    void dispatch(std::vector<Object> &objects, const Player &p, const EventRuntime &events) {
        for (auto &rule : rules) {
            if (dispatched[rule.source] || events.directs(rule.source))
                continue;
            if (rule.due < 0) {
                if (!std::all_of(rule.triggers.begin(), rule.triggers.end(),
                                 [&](const Record &t) { return matches(t, objects, p, events); }))
                    continue;
                rule.due = elapsed + rule.delay;
            }
            if (elapsed + 1e-9 < rule.due)
                continue;
            bool applied = false;
            for (auto &a : rule.orders)
                applied |= order(a, objects);
            if (!applied) {
                rule.due = INFINITY;
                continue;
            }
            dispatched[rule.source] = true;
            ++fired;
        }
    }

  public:
    void regroup(std::vector<Object> &objects, const EventRuntime &events) {
        if (rosterRevision == events.rosterRevision)
            return;
        groups.clear();
        for (size_t i = 0; i < objects.size(); ++i) {
            auto &o = objects[i];
            if (o.type == 6005)
                continue;
            if (auto unit = events.life.find(o.id); unit && unit->group != o.group) {
                o.group = unit->group;
                if (auto w = walkers.find(i); w != walkers.end()) {
                    w->second.trailing = false;
                    w->second.trail.clear();
                }
            }
            if (o.group > 0)
                groups[o.group].push_back(i);
        }
        rosterRevision = events.rosterRevision;
    }

    // Stage a mixed convoy and infantry order together. Never release a
    // dependent event after only part of the group accepted its destination.
    bool issue(RouteRuntime &routes, const std::vector<EventRuntime::Command> &requests,
               const std::set<size_t> &exiting = {}) {
        auto &objects = routes.objects;
        if (objects.size() != count || requests.empty())
            return false;
        auto batch = requests;
        // A teleport can precede a nearest-waypoint order in the same
        // event. Stage spatial changes without exposing a partial batch.
        std::map<size_t, Object> staged;
        auto position = [&](size_t index) -> const Object & {
            auto it = staged.find(index);
            return it == staged.end() ? objects[index] : it->second;
        };
        auto relocationOnly = [](const auto &c) {
            return c.teleport != SIZE_MAX && !c.clearRoute && !c.route && c.patrol < 0 &&
                   c.combat < 0;
        };
        for (auto &c : batch) {
            if (c.index >= count || objects[c.index].id != c.id)
                return false;
            if (c.clearRoute) {
                bool valid = c.vehicle ? routes.controls(c.index)
                                       : walkers.count(c.index) || passengers.count(c.index);
                if (!valid || c.route || c.teleport != SIZE_MAX || c.patrol >= 0 || c.combat >= 0 ||
                    (c.point != -1 && c.point != 0))
                    return false;
                continue;
            }
            if (c.teleport != SIZE_MAX) {
                if (c.teleport >= count || objects[c.teleport].type != 6088)
                    return false;
                auto &source = staged.try_emplace(c.index, objects[c.index]).first->second;
                teleport(source, position(c.teleport));
                if (relocationOnly(c))
                    continue;
            }
            // A follow order can arrive in flight (BH13). Retain it
            // without making the rider a walker or forcing an exit.
            if (!c.vehicle && passengers.count(c.index) && followOrder(c.route, c.point) &&
                !walkers.count(c.index) && c.teleport == SIZE_MAX && c.patrol < 0 && c.combat < 0)
                continue;
            if (c.vehicle ? !routes.controls(c.index) : !walkers.count(c.index)) {
                if (c.vehicle || !exiting.count(c.index) || !passengers.count(c.index) ||
                    c.route <= 0 || c.route >= 125)
                    return false;
            }
            if (c.walkToStart) {
                if (c.vehicle || !currentProfile || c.route <= 0 || c.route >= 125 || c.point <= 0 ||
                    markers.count({c.route, c.point}))
                    return false;
                continue;
            }
            if (!c.route)
                continue;
            if (c.route == 125 || followOrder(c.route, c.point)) {
                if (c.vehicle || (c.route == 125 && (c.destination >= count ||
                                                     targetIndex(c.point) != c.destination ||
                                                     objects[c.destination].id != c.point)))
                    return false;
                continue;
            }
            if (c.vehicle && c.point == 0 &&
                (routes.unnumberedStart(c.route) ||
                 (routes.emptyPath(c.route) && dispatchJeep(objects[c.index].type))))
                continue;
            if (privateSlots.count({c.route, c.point}))
                return false;
            if (c.point == -1) {
                double best = INFINITY;
                const auto &o = position(c.index);
                for (auto it = markers.lower_bound({c.route, 0});
                     it != markers.end() && it->first.first == c.route; ++it) {
                    if (it->second >= count || (c.vehicle && privateSlots.count(it->first)))
                        return false;
                    auto &point = position(it->second);
                    double d =
                        std::hypot(o.x - point.x, o.y - point.y, c.vehicle ? o.z - point.z : 0.);
                    if (d < best) {
                        best = d;
                        c.point = it->first.second;
                    } else if (d == best)
                        c.point = -1;
                }
            }
            auto it = markers.find({c.route, c.point});
            if (it == markers.end() || it->second >= count)
                return false;
        }
        for (auto &[index, target] : staged)
            teleport(objects[index], target);
        for (auto &c : batch) {
            if (relocationOnly(c))
                continue;
            if (c.clearRoute) {
                objects[c.index].route = objects[c.index].waypoint = 0;
                if (auto it = walkers.find(c.index); it != walkers.end()) {
                    it->second.gate = -1;
                    it->second.destination = SIZE_MAX;
                    it->second.walkToStart = false;
                }
                continue;
            }
            if (c.vehicle) {
                routes.command(c);
                continue;
            }
            if (!walkers.count(c.index) && followOrder(c.route, c.point)) {
                objects[c.index].route = c.route;
                objects[c.index].waypoint = c.point;
                continue;
            }
            auto &walker = walkers[c.index];
            if (c.route) {
                objects[c.index].route = c.route;
                objects[c.index].waypoint = c.point;
                walker.leavingSeat = exiting.count(c.index) && c.route < 125;
                walker.orderedPath = currentRules && !walker.leavingSeat && c.route < 125;
                walker.walkToStart = c.walkToStart;
                walker.destination = c.route == 125 ? c.destination : SIZE_MAX;
                walker.gate = -1;
            }
            if (c.patrol >= 0)
                walker.patrol = c.patrol;
            if (c.combat >= 0)
                walker.combat = c.combat;
        }
        return true;
    }
    bool leavingSeat(size_t i) const {
        auto it = walkers.find(i);
        return it != walkers.end() && it->second.leavingSeat;
    }
    void landed(size_t i) {
        if (passengers.count(i))
            walkers.try_emplace(i);
    }
    size_t moving = 0, reached = 0, fired = 0;
    bool visited(size_t i, int route, int number) const {
        auto it = walkers.find(i);
        return it != walkers.end() && !privateSlots.count({route, number}) &&
               it->second.visits.count({route, number});
    }
    const Object *lastPoint(const std::vector<Object> &objects, size_t i) const {
        const auto &o = objects.at(i);
        auto it = markers.find({o.route, o.waypoint});
        if (it == markers.end() || it->second >= objects.size())
            return nullptr;
        auto next = std::next(it);
        if (objects[it->second].nextMarker >= 0 ||
            (next != markers.end() && next->first.first == o.route))
            return nullptr;
        return &objects[it->second];
    }
    explicit Patrol(const Mission &m)
        : dispatched(m.events.size()), count(m.objects.size()),
          currentRules(m.patrolRules()), squadRules(m.squadRules()),
          currentProfile(m.profile == SimulationProfile::Current), patrolBoats(m.patrolBoatRules()),
          start{m.start.x, m.start.y, m.start.z} {
        for (const auto &a : m.areas)
            if (!areas.emplace(a[0], a).second)
                areas[a[0]] = {};
        for (size_t i = 0; i < count; ++i) {
            auto &o = m.objects[i];
            if (o.type == 6005) {
                if (o.route > 0 && o.route < 125) {
                    // A nearest order can walk both tail markers in file order.
                    // Neither internal slot is a valid numbered destination.
                    if (o.repeatedTail) {
                        privateSlots.emplace(o.route, o.waypoint);
                        privateSlots.emplace(o.route, o.waypoint + 1);
                    }
                    auto [it, unique] = markers.emplace(Point{o.route, o.waypoint + o.repeatedTail}, i);
                    if (!unique)
                        it->second = count;
                }
                continue;
            }
            singles[o.id].push_back(i);
            if (o.group > 0)
                groups[o.group].push_back(i);
            if (i >= m.actorStart && o.type != 1550) {
                if (initialCarrier(m, o) < 0)
                    walkers[i].gate = o.advancement;
                else
                    passengers.insert(i);
            }
        }
        // Route 126 squad markers can start shoulder to shoulder or
        // directly in front of the player. Clear that lane on foot before
        // falling in. Use the starting view, not the player's later aim.
        for (auto &[i, walker] : walkers) {
            const auto &o = m.objects[i];
            // In Marka the green RPG patrol walks a circuit before the
            // convoy comes into view. Restrict this estimate to closed
            // initial routes, leaving explicit MED orders in control.
            if (m.acquisitionRules() && m.code == "BH01" &&
                o.type == 1698 && o.route > 0 && o.route < 125 && o.alert == 0) {
                auto end = markers.upper_bound({o.route, std::numeric_limits<int>::max()});
                if (end != markers.begin()) {
                    auto tail = std::prev(end);
                    if (tail->first.first == o.route && tail->second < count &&
                        m.objects[tail->second].nextMarker == 0)
                        walker.circuit = o.route;
                }
            }
            if (o.group != 1 || o.team != 1 || o.route != 126 ||
                !followOrder(o.route, o.waypoint) || std::abs(o.z - m.start.z) > 1.6)
                continue;
            double yaw = m.start.heading * .017453292519943295;
            double x = o.x - m.start.x, y = o.y - m.start.y;
            double forward = x * std::sin(yaw) + y * std::cos(yaw);
            double side = x * std::cos(yaw) - y * std::sin(yaw);
            if (forward < 0 || forward > 8 || std::abs(side) > .7)
                continue;
            bool near = forward < 1.4;
            auto &squad = groups.at(1);
            if (!near && std::none_of(squad.begin(), squad.end(), [&](size_t j) {
                    const auto &other = m.objects[j];
                    return &o != &other && other.route == 126 && other.team == 1 &&
                           std::hypot(o.x - other.x, o.y - other.y) < 1.3;
                }))
                continue;
            double shift = (near ? -1.5 : 1.5) - side;
            walker.spread = {o.x + shift * std::cos(yaw), o.y - shift * std::sin(yaw), o.z};
            walker.crowded = true;
        }
        for (size_t i = 0; i < m.events.size(); ++i) {
            auto &e = m.events[i];
            if (e.delay < 0 || e.interval || (e.flags && !(e.flags == 2 && e.triggers.empty())))
                continue;
            Rule rule{i, m.eventDelay(i), e.triggers, {}};
            for (auto &a : e.actions) {
                if (a[0] || a[6] != -1 || a[7])
                    continue;
                bool redirect =
                    (a[1] == 1 || a[1] == 19) && !a[2] &&
                    ((a[4] > 0 && a[4] < 125 && a[5] >= -1) ||
                     (a[4] == 125 && targetIndex(a[5]) < count) || followOrder(a[4], a[5]));
                bool speed = (a[1] == 3 || a[1] == 21) && (a[2] == 29 || a[2] == 30) && a[4] >= 0 &&
                             a[4] <= 25 && a[5] == -1;
                if (!redirect && !speed)
                    continue;
                auto indices = targets(a[1] == 1 || a[1] == 3, a[3]);
                if (indices && std::any_of(indices->begin(), indices->end(),
                                           [&](size_t j) { return walkers.count(j); }))
                    rule.orders.push_back(a);
            }
            if (!rule.orders.empty())
                rules.push_back(std::move(rule));
        }
    }

    template <class Engaged, class Walk>
    void step(double dt, std::vector<Object> &objects, const Player &p, const EventRuntime &events,
              Engaged engaged, Walk walk) {
        moving = 0;
        if (objects.size() != count || dt < 0 || dt > 60 || !std::isfinite(dt))
            return;
        regroup(objects, events);
        dispatch(objects, p, events);
        double remaining = dt;
        for (auto &[i, walker] : walkers) {
            walker.moved = false;
            updateTrail(i, walker, objects, p, events);
        }
        while (remaining > 1e-10) {
            const double tick = std::min(remaining, 1. / 30);
            for (auto &[i, walker] : walkers) {
                auto &o = objects[i];
                if (o.route <= 0 || !events.life.alive(o.id) || engaged(i) ||
                    (walker.gate != -1 && !occurred(walker.gate, events)))
                    continue;
                auto state = events.life.find(o.id);
                bool red = state && state->alert == Lifecycle::Alert::Red;
                int kmh = red ? walker.combat : walker.patrol;
                // BH02 group 59 walks at about 2 m/s. The alerted group 20
                // covers 30 m in 342 ticks. Preserve explicit MED speeds,
                // initial placements and the separate squad follow behavior.
                bool ordered = walker.orderedPath && o.route < 125;
                // The transferred TS01 squad runs even without a red alert.
                bool exiting = squadRules && walker.leavingSeat && squadRunner(o);
                bool run = red || (squadRules && o.group == 1 && squadRunner(o));
                double speed = ordered ? (run ? 5.45 : 2.04) : (red ? 3.5 : 1.5);
                // BH17 soldier 4235 covers 19.3 m between retail ticks 1018 and 1654.
                if (walker.walkToStart && !run)
                    speed = 1.88;
                if (walker.trailing)
                    speed = 5.5;
                if (kmh >= 0)
                    speed = kmh / 3.6;
                // SSN 2560 covers 10.85 metres in 329 retail ticks on
                // the return leg. Separate walking pace from time spent
                // turning at each point. Consume partial ticks exactly.
                bool circuit = walker.circuit == o.route && !ordered && kmh < 0 && !red;
                double budget = tick * speed;
                if (circuit) {
                    if (walker.pause > 0) {
                        auto marker = markers.find({o.route, o.waypoint});
                        if (marker != markers.end() && marker->second < count) {
                            const auto &next = objects[marker->second];
                            double heading = std::atan2(next.x - o.x, next.y - o.y) * 57.29577951308232;
                            double turn = std::remainder(heading - o.heading, 360.);
                            o.heading += std::clamp(turn, -180. * tick, 180. * tick);
                        }
                    }
                    speed = 2.04;
                    budget = std::max(0., tick - walker.pause) * speed;
                    walker.pause = std::max(0., walker.pause - tick);
                } else
                    walker.pause = 0;
                while (budget > 0) {
                    bool follow = followOrder(o.route, o.waypoint);
                    double dx, dy, clearance;
                    bool squad = walker.trailing && follow;
                    if (walker.crowded &&
                        (!follow || o.route != 126 || walker.trailing || walker.trail.empty()))
                        walker.crowded = false;
                    if (walker.crowded) {
                        dx = walker.spread.x - o.x;
                        dy = walker.spread.y - o.y;
                        if (std::hypot(dx, dy) < .05) {
                            walker.crowded = false;
                            continue;
                        }
                        clearance = 0;
                    } else if (squad) {
                        auto &path = walker.trail;
                        constexpr size_t spacing[] = {2, 4, 5};
                        size_t gap = spacing[walker.slot % 3];
                        if (path.size() <= gap)
                            break;
                        // Look ahead along the player's actual path. Offset
                        // each file from the centre line, independent of aim.
                        auto index = std::min(path.size() - gap - 1, size_t(2));
                        auto target = path[index], ahead = path[index + 1];
                        double x = ahead.x - target.x, y = ahead.y - target.y;
                        double scale =
                            (int(walker.slot % 3) - 1) * 1.25 / std::max(.01, std::hypot(x, y));
                        dx = target.x + y * scale - o.x;
                        dy = target.y - x * scale - o.y;
                        if (std::hypot(dx, dy) < .6) {
                            path.erase(path.begin(), path.begin() + index + 1);
                            continue;
                        }
                        clearance = 0;
                    } else if (walker.walkToStart) {
                        dx = start.x - o.x;
                        dy = start.y - o.y;
                        clearance = .25;
                    } else if (follow && o.route == 127) {
                        if (!p.alive)
                            break;
                        dx = p.x - o.x;
                        dy = p.y - o.y;
                        clearance = 1.5;
                    } else if (follow || o.route == 125) {
                        // TS08 uses four self-redirects. They cancel a
                        // route without advancing a numbered waypoint.
                        auto destination =
                            follow ? leader(o.group, objects, events.life) : walker.destination;
                        if (destination >= count || destination == i)
                            break;
                        auto &target = objects[destination];
                        if ((!follow && target.id != o.waypoint) || !events.life.alive(target.id))
                            break;
                        dx = target.x - o.x;
                        dy = target.y - o.y;
                        clearance = .75;
                    } else {
                        auto marker = markers.find({o.route, o.waypoint});
                        if (marker == markers.end() || marker->second >= count)
                            break;
                        const auto &target = objects[marker->second];
                        dx = target.x - o.x;
                        dy = target.y - o.y;
                        // A full three metre radius turns group 20 into the
                        // wall of building 317 instead of reaching the alley.
                        double radius = std::max(.001, target.waypointDistance * (ordered ? .5 : 1.));
                        if (circuit)
                            radius = std::max(.001, radius - .5);
                        if (dx * dx + dy * dy <= radius * radius + (circuit ? 1.e-10 : 0.)) {
                            walker.leavingSeat = false;
                            if (walker.visits.insert(marker->first).second)
                                ++reached;
                            if (target.advancement != -1 && !occurred(target.advancement, events))
                                break;
                            // MED lists need not be contiguous. TS06 route
                            // 72 uses points 0, 3 and 10. Do not visit or
                            // signal the absent numbers in between.
                            if (target.nextMarker >= 0) {
                                o.waypoint = target.nextMarker;
                                if (circuit) {
                                    walker.pause = 1.65 - budget / speed;
                                    break;
                                }
                                if (o.waypoint <= target.waypoint)
                                    break; // Overlapping arrival radii must not spin.
                                continue;
                            }
                            auto next = std::next(marker);
                            if (next != markers.end() && next->first.first == o.route)
                                o.waypoint = next->first.second;
                            else
                                ++o.waypoint;
                            continue;
                        }
                        clearance = circuit ? radius : 0.;
                    }
                    // Approximate personal space only on dynamic targets.
                    // Keep the order active when the target moves again.
                    double distance = std::hypot(dx, dy);
                    if (!std::isfinite(distance) || distance <= clearance + (circuit ? 0. : 1.e-9))
                        break;
                    double fraction = std::min(budget, distance - clearance) / distance;
                    Vertex proposed{o.x + dx * fraction, o.y + dy * fraction, o.z};
                    bool accepted = walk(i, proposed);
                    if (!accepted && (squad || ordered || exiting)) {
                        // Allow a sidestep around a blocked squad mate or
                        // a doorway. Every attempt must pass the scene test.
                        for (int side : {1, -1}) {
                            proposed = {o.x + fraction * (.5 * dx - side * .866 * dy),
                                        o.y + fraction * (.5 * dy + side * .866 * dx), o.z};
                            if ((accepted = walk(i, proposed)))
                                break;
                        }
                    }
                    // A converging file can block both forward diagonals.
                    // Try stepping clear without skipping the collision test.
                    if (!accepted && (exiting || (ordered && squadRules && o.group == 1 && squadRunner(o)))) {
                        for (int side : {1, -1}) {
                            proposed = {o.x - side * fraction * dy, o.y + side * fraction * dx, o.z};
                            if ((accepted = walk(i, proposed)))
                                break;
                        }
                    }
                    if (!accepted || (proposed.x == o.x && proposed.y == o.y) ||
                        !std::isfinite(proposed.x) || !std::isfinite(proposed.y) ||
                        !std::isfinite(proposed.z))
                        break;
                    o.heading = std::atan2(dx, dy) * 57.29577951308232;
                    o.x = proposed.x;
                    o.y = proposed.y;
                    o.z = proposed.z;
                    if (!walker.moved) {
                        ++moving;
                        walker.moved = true;
                    }
                    budget -= std::min(distance - (circuit ? clearance : 0.), budget);
                }
            }
            remaining -= tick;
            elapsed += tick;
            dispatch(objects, p, events);
        }
    }
};
} // namespace bhd
