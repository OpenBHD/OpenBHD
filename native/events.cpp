#include "events.hpp"
#include "wac.hpp"
#include "routes.hpp"
#include "actors.hpp"
#include "event_dialogue.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace bhd {
namespace {
// The common delay increment in BMS v17 is 64 fixed-point ticks.
// Repeating intervals still use continuous time. Startup delays use the BMS table.
constexpr double unit = 1.0 / (64 * 65536);

// sample.mis events 0, 5-6 and 10-12 identify visibility, win/loss
// subgoals and team outcomes. Compiled actions relocate the subtype to
// word 2. Restrict arguments to known forms, including unused sentinels.
bool supported(const Record &a) {
    if (a[0] || a[7] || a[6] != -1)
        return false;
    if (a[1] == 3 && a[3] > 0 && a[4] >= 0) {
        return (a[2] == 29 || a[2] == 30) && a[5] == -1;
    }
    if (a[5] != -1)
        return false;
    if (a[1] == 5)
        return a[3] > 0 && ((a[2] >= 1 && a[2] <= 3) || ((a[2] == 4 || a[2] == 5) && a[4] == -1));
    if (a[2])
        return false;
    if (a[1] == 8 || a[1] == 9)
        return a[3] == -1 && a[4] == -1;
    // The installed campaigns address only the default light group.
    if (a[1] == 38)
        return !a[3] && (a[4] == 0 || a[4] == 1);
    // MED action 40, Show Waypoints. Its boolean is the first argument.
    if (a[1] == 40)
        return (a[3] == 0 || a[3] == 1) && a[4] == -1;
    if (a[1] == 27)
        return a[3] > 0 && a[4] == -1;
    if (a[3] < 1 || a[3] > 8)
        return false;
    if (a[1] == 14 || a[1] == 15)
        return a[4] == -1;
    return (a[1] == 35 || a[1] == 36) && (a[4] == 0 || a[4] == 1);
}
} // namespace

const Record *EventRuntime::area(int id) const {
    const Record *found = nullptr;
    for (const auto &a : areas) {
        if (a[0] != id)
            continue;
        if (found || !validArea(a))
            return nullptr;
        found = &a;
    }
    return found;
}

void EventRuntime::contact(Contact kind, int source, int target) {
    if ((source == 10000 || life.known(source)) && (target == 10000 || life.known(target)))
        contacts.push_back({kind, source, target});
}

// MED SSN condition 6 counts lost health, unlike group condition 6
// which counts casualties. Ignore scripted health assignments and overkill.
void EventRuntime::healthLoss(int id, int before, int after) {
    auto it = lostHealth.find(id);
    if (it == lostHealth.end() || !life.alive(id) || life.indestructible(id) || after < 0 ||
        before <= after)
        return;
    it->second += std::min(INT32_MAX - it->second, before - after);
}

bool EventRuntime::accepts(const Record &t, const Mission &mission) const {
    if ((t[0] != 0 && t[0] != 1) || t[7] || t[6] != -1)
        return false;
    if (t == Record{t[0], 2, 11, 10000, t[4], -1, -1, 0})
        return std::any_of(manuals.begin(), manuals.end(),
                           [&](const Manual &item) { return item.group == t[4]; });
    if (t[1] == 2 && t[2] == 6)
        return t[4] > 0 && t[5] == -1 && lostHealth.count(t[3]);
    if ((t[1] == 1 || t[1] == 2) &&
        (t[2] == 1 || t[2] == 2 || t[2] == 13 || t[2] == 16 || t[2] == 17)) {
        auto known = [&](int kind, int id) {
            if (kind == 2)
                return id == 10000 || life.known(id);
            auto it = subjects.find({1, id});
            return id == 1 ||
                   (it != subjects.end() &&
                    std::all_of(it->second.begin(), it->second.end(),
                                [&](const auto &who) { return life.known(who.second); }));
        };
        return !t[0] && t[5] == -1 && known(t[1], t[3]) && known(t[2] >= 16 ? 2 : 1, t[4]);
    }
    if ((t[1] == 1 || t[1] == 2) && t[3] > 0 && (t[2] == 7 || t[2] == 10)) {
        if (t[2] == 10 && ((t[1] == 1 && t[3] == 1) || (t[1] == 2 && t[3] == 10000)))
            return t[5] == -1 && area(t[4]);
        if (t[2] == 7 &&
            ((t[1] == 1 && t[3] == 1 && t[4] >= 100) || (t[1] == 2 && t[3] == 10000))) {
            auto marker = waypoints.find({t[4], t[5]});
            return !t[0] && marker != waypoints.end() && marker->second == 1;
        }
        auto it = subjects.find({t[1], t[3]});
        if (it == subjects.end())
            return false;
        for (auto &who : it->second) {
            if (!life.known(who.second))
                return false;
            // Every vehicle has a persistent arrival history. A missing
            // infantry walker (for example a passenger) cannot prove NOT.
            if (t[2] == 7 && t[0] && !RouteRuntime::vehicle(mission.objects[who.first], mission.patrolBoatRules()))
                return false;
        }
        if (t[2] == 10)
            return t[5] == -1 && area(t[4]);
        auto marker = waypoints.find({t[4], t[5]});
        return marker != waypoints.end() && marker->second == 1;
    }
    if (t[5] != -1)
        return false;
    if (t[1] == 3)
        return t[2] == 0 && t[3] >= 0 && size_t(t[3]) < triggered.size() && t[4] == -1;
    if (life.accepts(t))
        return true;
    if (t[1] == 7 && t[2] == 37)
        return t[4] == -1 && area(t[3]);
    if (t[1] == 7 && t[2] == 36)
        return hasBoundary && t[3] > 0 && t[4] == -1;
    if (t[1] == 4 && t[2] >= 1 && t[2] <= 5)
        return t[3] > 0;
    return false;
}

// The player retains the first manual after leaving the pickup site.
// The training probe brackets the horizontal threshold between .75 and
// 1 metre. Height tolerance is provisional for items placed on tables.
void EventRuntime::collectManual(const Player &player, const Movement &movement) {
    for (const auto &item : manuals) {
        if (item.index >= movement.objects.size() || !life.alive(item.id))
            continue;
        const auto &o = movement.objects[item.index];
        if (o.id != item.id || o.type != 2181 || o.group != item.group)
            continue;
        auto near = [&](const Player &p) {
            return p.alive && !p.carrier && std::abs(p.z - o.z) <= 1.5 &&
                   std::hypot(p.x - o.x, p.y - o.y) <= .875;
        };
        if (!near(player) && std::none_of(members.begin(), members.end(),
                                          [&](auto *member) { return near(*member); }))
            continue;
        if (life.apply({0, 22, 0, item.id, -1, -1, -1, 0})) {
            collectedGroup = item.group;
            return;
        }
    }
}

bool EventRuntime::matches(const Record &t, const Player &player, const Movement *movement) const {
    // Only validated absent subjects can reach these cases. A dangling
    // visitor cannot have visited a point or targeted the player group.
    if (t[1] == 2 && (t[2] == 7 || t[2] == 2) && t[3] != 10000 && !life.known(t[3]))
        return bool(t[0]);
    // A group cannot acquire an absent item or visit a gap between
    // numbered markers. These tests are independent of movement history.
    if (t[1] == 1 && (t[2] == 11 || (t[2] == 7 && !waypoints.count({t[4], t[5]}))))
        return bool(t[0]);
    if (t[1] == 2 && t[2] == 11)
        return (collectedGroup == t[4]) != bool(t[0]);
    if (t[1] == 2 && t[2] == 6)
        return life.active(t[3]) && ((lostHealth.at(t[3]) >= t[4]) != bool(t[0]));
    if ((t[1] == 1 || t[1] == 2) &&
        (t[2] == 1 || t[2] == 2 || t[2] == 13 || t[2] == 16 || t[2] == 17)) {
        const Contact kind = t[2] == 2                    ? Contact::Targeted
                             : (t[2] == 13 || t[2] == 17) ? Contact::Hit
                                                          : Contact::Seen;
        auto group = [&](int id) {
            auto it = groupOf.find(id);
            return it == groupOf.end() ? 0 : it->second;
        };
        for (const auto &c : contacts) {
            if (c.kind != kind)
                continue;
            // BH00 paired NPC probes lose individual sight and targeting
            // matches at SSN 128. Group contacts still work. Hit tests
            // and the special player SSN have separate behavior.
            if (kind != Contact::Hit && c.source != 10000 && c.target != 10000 &&
                ((t[1] == 2 && c.source >= 128) || (t[2] == 16 && c.target >= 128)))
                continue;
            if ((t[1] == 1 ? group(c.source) : c.source) == t[3] &&
                (t[2] >= 16 ? c.target : group(c.target)) == t[4])
                return true;
        }
        return false;
    }
    if ((t[1] == 1 || t[1] == 2) && (t[2] == 7 || t[2] == 10)) {
        if (t[2] == 10 && ((t[1] == 1 && t[3] == 1) || (t[1] == 2 && t[3] == 10000))) {
            // Keep an embarked player's area membership through the stern
            // crossing. In TS08 the two origins can straddle area 47 for
            // one frame, spuriously reporting the player left behind.
            const auto *zone = area(t[4]);
            if (!zone)
                return bool(t[0]);
            const auto &bounds = *zone;
            bool present = contains(bounds, player);
            for (auto *member : members)
                if (member->alive && contains(bounds, *member))
                    present = true;
            if (!present && player.carrier > 0 && movement && life.active(player.carrier)) {
                auto it = subjects.find({2, player.carrier});
                if (it != subjects.end() && it->second.size() == 1) {
                    auto i = it->second.front().first;
                    if (i < movement->objects.size() && movement->objects[i].id == player.carrier) {
                        auto &v = movement->objects[i];
                        present = contains(bounds, Player(v));
                        // The RHIB deck is slightly below the lower face of
                        // the three-dimensional bow zone. Test the standing
                        // player's body as well as the feet and hull origin.
                        if (!present && v.type == 6324 && bounds[7] == 2) {
                            auto torso = player;
                            torso.z += 1.;
                            present = contains(bounds, torso);
                        }
                    }
                }
            }
            return present != bool(t[0]);
        }
        if (!movement)
            return false;
        if (t[2] == 7 && ((t[1] == 1 && t[3] == 1 && t[4] >= 100) || (t[1] == 2 && t[3] == 10000)))
            return movement->playerVisited && movement->playerVisited(t[4], t[5]);
        bool present = false;
        const auto &roster = subjects.at({t[1], t[3]});
        if (roster.empty())
            return false;
        for (auto [i, id] : roster) {
            if (i >= movement->objects.size() || movement->objects[i].id != id)
                return false;
            if (!life.active(id)) {
                if (t[1] == 2 || t[0])
                    return false;
                continue;
            }
            if (t[2] == 7) {
                // MED manual p.32: one group member reaching the marker suffices.
                if (!movement->visited)
                    return false;
                if (movement->visited(i, t[4], t[5]))
                    return !t[0];
            } else if (life.alive(id)) {
                present |= contains(*area(t[4]), movement->objects[i]);
            } else if (t[1] == 2)
                return false;
        }
        return present != bool(t[0]);
    }
    // An absent group has no survivors. Reserved transfer destinations
    // have a roster entry and continue through Lifecycle instead.
    if (t[1] == 1 && (t[2] == 4 || t[2] == 5) && t[3] > 1 && !subjects.count({1, t[3]}))
        return (t[2] == 4) != bool(t[0]);
    // Only a verified absent SSN can reach this branch. Markers,
    // malformed tests and duplicate IDs fail compilation. Inactive
    // mission objects still go through Lifecycle.
    if (t[1] == 2 && (t[2] == 4 || t[2] == 5) && t[3] != 10000 && !life.known(t[3]))
        return (t[2] == 4) != bool(t[0]);
    bool value;
    if (life.accepts(t))
        return life.matches(t, player);
    if (t[1] == 3)
        value = triggered[t[3]];
    else if (t[1] == 7 && t[2] == 37) {
        // PLAYER_SATCHEL checks a live pack, even outside the player's
        // current area. An absent scene cannot prove a negated test.
        if (!movement || !movement->plantedIn)
            return false;
        value = movement->plantedIn(*area(t[3]));
    } else if (t[1] == 7 && t[2] == 36)
        value = awolSeconds + 1e-9 >= t[3];
    else if (t[1] == 4) {
        auto it = variables.find(t[3]);
        // The shared WAC variable bank starts at zero.
        if (it == variables.end() && t[3] > 511)
            return false;
        const int x = it == variables.end() ? 0 : it->second;
        value = t[2] == 1   ? x == t[4]
                : t[2] == 2 ? x < t[4]
                : t[2] == 3 ? x > t[4]
                : t[2] == 4 ? x <= t[4]
                            : x >= t[4];
    } else
        return false;
    return value != bool(t[0]);
}

EventRuntime::EventRuntime(const Mission &mission, std::vector<Diagnostic> *report)
    : life(mission), triggered(mission.events.size()), implemented(mission.events.size()),
      ordered(mission.events.size()), areas(mission.areas), firstTrigger(mission.events.size()) {
    musicZones = mission.musicZones;
    if (mission.batchedStartup && mission.profile == SimulationProfile::Current) {
        batchSize = mission.batchSize();
        startupTimers.resize(mission.events.size());
        for (size_t i = 0; i < mission.events.size(); ++i)
            startupTimers[i] = mission.startupTimer(i);
    }
    if (report)
        report->assign(mission.events.size(), {});
    groupOf[10000] = 1;
    std::map<int, size_t> portals;
    std::set<int> objectIds;
    std::set<std::pair<int, int>> repeatedTails;
    std::array<int, 125> vehicleMarkers{};
    for (size_t i = 0; i < mission.objects.size(); i++) {
        const auto &o = mission.objects[i];
        objectIds.insert(o.id);
        if (o.type == 6088 && !portals.emplace(o.waypoint, i).second)
            portals[o.waypoint] = SIZE_MAX;
        if (o.type == 6005 && o.route > 0 && o.route < 125 && o.waypoint >= 0)
            ++waypoints[{o.route, o.waypoint}];
        if (mission.vehiclePathRules() && o.vehiclePoint >= 0 &&
            o.type == 6005 && o.route > 0 && o.route < 125 && !o.waypoint)
            ++vehicleMarkers[o.route];
        if (o.repeatedTail)
            repeatedTails.emplace(o.route, o.waypoint);
        if (o.id <= 0 || o.id == 10000 || (o.type >= 6000 && o.type <= 6010))
            continue;
        if (i >= mission.actorStart && life.known(o.id) && !actorModel(o.type).empty())
            lostHealth.emplace(o.id, 0);
        subjects[{2, o.id}].push_back({i, o.id});
        if (o.group > 0) {
            groupOf[o.id] = o.group;
            subjects[{1, o.group}].push_back({i, o.id});
        }
    }
    for (const auto &a : areas)
        if (a[7] == 1) {
            hasBoundary = area(a[0]) != nullptr;
            if (!hasBoundary)
                break;
        }
    // The original range still executes actions after an order with no
    // recipient, and dependent events see its latch. Do not apply this
    // rule to player IDs, markers or ambiguous objects.
    auto vacant = [&](int id, bool group) {
        if (!mission.recipientRules())
            return false;
        if (group ? (id <= 1 || id >= 128 || subjects.count({1, id}))
                  : (id <= 0 || id >= 10000 || objectIds.count(id)))
            return false;
        hasVacantOrders = true;
        return true;
    };
    const auto candidates = possibleOrders(mission, subjects);
    const auto &targets = candidates.empty() ? subjects : candidates;
    hasTransfers = !candidates.empty();
    for (const auto &[key, pool] : candidates)
        if (key.first == 1 && !subjects.count(key) &&
            std::all_of(pool.begin(), pool.end(), [&](auto who) { return life.known(who.second); })) {
            subjects.try_emplace(key);
            life.reserveGroup(key.second);
        }
    // Only the singleton mission manual is verified. Never infer a
    // pickup from a missing, ambiguous or reassigned group.
    if (mission.profile == SimulationProfile::Current)
        for (const auto &[key, pool] : targets) {
            if (key.first != 1 || key.second <= 1 || key.second >= 128 || pool.size() != 1)
                continue;
            auto [index, id] = pool.front();
            const auto &o = mission.objects[index];
            if (o.type != 2181 || o.group != key.second || !life.known(id))
                continue;
            for (const auto &event : mission.events)
                if (std::any_of(event.triggers.begin(), event.triggers.end(), [&](const Record &t) {
                        return t[0] >= 0 && t[0] <= 3 &&
                               t == Record{t[0], 2, 11, 10000, key.second, -1, -1, 0};
                    })) {
                    manuals.push_back({index, id, key.second});
                    break;
                }
        }
    size_t isolated = 0;
    for (size_t i = 0; i < mission.events.size(); ++i) {
        const auto &event = mission.events[i];
        if (event.actions.empty() && event.triggers.empty())
            continue;
        // Validate the whole rule before applying even its first action.
        // Retail ignores a saved repeat interval when Repeat is off.
        // The independent action delay still applies.
        bool schedule =
            event.delay >= 0 && ((event.flags == 0 && event.interval >= 0) ||
                                 (event.flags == 1 && event.interval > 0) ||
                                 (event.flags == 2 && !event.interval &&
                                  (event.triggers.empty() || mission.profile == SimulationProfile::Current)));
        if (report && !schedule)
            (*report)[i] = {Diagnostic::Schedule};
        // MED stores OR on the left operand. Preserve the connectors
        // for playback but validate the predicate without the OR flag.
        Rule rule{event, i};
        rule.delay = mission.eventDelay(i);
        // TS02 event 12 names groups 10, 9 and 11. The last group has
        // no members. Retail accepts the clearance after both populated
        // groups die. Never drop a lone test, an OR, a negative test or
        // a group containing ambiguous or inactive actors.
        auto &tests = rule.event.triggers;
        if (mission.profile != SimulationProfile::Current && tests.size() > 1 &&
            std::all_of(tests.begin(), tests.end(),
                        [](const Record &t) {
                            return t[3] > 1 && t[3] < 128 &&
                                   t == Record{0, 1, 4, t[3], -1, -1, -1, 0};
                        }) &&
            std::any_of(tests.begin(), tests.end(),
                        [&](const Record &t) { return life.accepts(t); }))
            tests.erase(std::remove_if(tests.begin(), tests.end(),
                                       [&](const Record &t) { return !subjects.count({1, t[3]}); }),
                        tests.end());
        for (size_t j = 0; j < tests.size(); ++j) {
            auto test = tests[j];
            if (test[0] == 2 || (!mission.slotRules() && test[0] == 3)) {
                rule.hasOr |= j + 1 < tests.size();
                test[0] &= 1;
            }
            // Retail treats both missing SSNs and empty groups as dead.
            // A potential transfer destination is not an absent group.
            if (accepts(test, mission))
                continue;
            // The range probe distinguishes a definite false predicate
            // from an invalid rule. Preserve NOT and the original OR chain.
            if (mission.profile == SimulationProfile::Current && (test[0] == 0 || test[0] == 1)) {
                if (test == Record{test[0], 1, 11, 1, test[4], -1, -1, 0} &&
                    !targets.count({1, test[4]}) && vacant(test[4], true))
                    continue;
                // Gasoline Alley list 2 skips point 2. Only a gap bounded
                // by unique markers on a known group's path is verified.
                if (test == Record{test[0], 1, 7, test[3], test[4], test[5], -1, 0} &&
                    test[3] > 1 && test[3] < 128 && test[4] > 0 && test[4] < 125 &&
                    test[5] > 0 && test[5] < 255 && !waypoints.count({test[4], test[5]})) {
                    auto group = subjects.find({1, test[3]});
                    auto unique = [&](int point) {
                        auto marker = waypoints.find({test[4], point});
                        return marker != waypoints.end() && marker->second == 1;
                    };
                    if (group != subjects.end() && !group->second.empty() &&
                        unique(test[5] - 1) && unique(test[5] + 1) &&
                        std::all_of(group->second.begin(), group->second.end(),
                                    [&](auto who) { return life.known(who.second); }))
                        continue;
                }
                bool visit = test == Record{test[0], 2, 7, test[3], test[4], test[5], -1, 0} &&
                             test[4] > 0 && test[4] < 125 && test[5] >= 0 && test[5] <= 255;
                bool target = test == Record{test[0], 2, 2, test[3], 1, -1, -1, 0};
                if ((visit || target) && vacant(test[3], false))
                    continue;
                if (test == Record{test[0], 1, 10, 1, test[4], -1, -1, 0} &&
                    test[4] > 0 && test[4] < 128 &&
                    std::none_of(areas.begin(), areas.end(), [&](auto &a) { return a[0] == test[4]; }))
                    continue;
            }
            bool group = test[1] == 1 && mission.profile == SimulationProfile::Current &&
                         !targets.count({1, test[3]});
            if (!((test[0] == 0 || test[0] == 1) && (test[2] == 4 || test[2] == 5) &&
                  test == Record{test[0], group ? 1 : 2, test[2], test[3], -1, -1, -1, 0} &&
                  vacant(test[3], group))) {
                if (report && schedule) {
                    // Empty groups may have been removed from the runtime copy.
                    const auto &original = event.triggers;
                    auto at = std::find(original.begin() + j, original.end(), tests[j]);
                    (*report)[i] = {Diagnostic::Trigger, size_t(at - original.begin())};
                }
                schedule = false;
            }
        }
        // Expand each order into explicit scene object indices. Resolve
        // "nearest" only when the delay expires, after the actors move.
        auto compile = [&](size_t actionIndex) {
            const auto &a = event.actions[actionIndex];
            if (hasTransfers && transferOrder(a)) {
                auto source = targets.find({a[1] == 17 ? 1 : 2, a[3]});
                if (source == targets.end() || !targets.count({1, a[4]}) ||
                    (a[1] == 25 && source->second.size() != 1))
                    return false;
                auto known = [&](auto member) { return life.known(member.second); };
                const auto &dest = targets.at({1, a[4]});
                return std::all_of(source->second.begin(), source->second.end(), known) &&
                       std::all_of(dest.begin(), dest.end(), known);
            }
            const bool groupSpeed = a[1] == 3 && (a[2] == 29 || a[2] == 30);
            // In the range probe, AI orders to Blue Players with no AI
            // recipients still let later actions and dependent events run.
            // Include possible transfers when checking for AI recipients.
            if (mission.recipientRules() && !targets.count({1, 1}) &&
                (a == Record{0, 3, 28, 1, 5, -1, -1, 0} ||
                 a == Record{0, 3, 28, 1, 1, -1, -1, 0} ||
                 a == Record{0, 3, 41, 1, 100, -1, -1, 0} ||
                 a == Record{0, 3, 42, 1, 10, 10, -1, 0})) {
                hasVacantOrders = true;
                return true;
            }
            // In the range probe both Blue Players modes left the subsequent
            // individual routes intact. Require an explicit redirect for each
            // possible squad member. The normal compiler validates each route.
            if (mission.squadRules() &&
                (a == Record{0, 3, 28, 1, 5, -1, -1, 0} ||
                 a == Record{0, 3, 28, 1, 1, -1, -1, 0})) {
                auto squad = targets.find({1, 1});
                if (squad == targets.end() || squad->second.empty())
                    return false;
                for (auto [index, id] : squad->second) {
                    if (!life.known(id) || !squadRunner(mission.objects[index]) ||
                        std::none_of(event.actions.begin() + actionIndex + 1, event.actions.end(),
                                     [id](const Record &r) {
                                         return r[4] > 0 && r[4] < 125 &&
                                                r == Record{0, 19, 0, id, r[4], 0, -1, 0};
                                     }))
                        return false;
                }
                return true;
            }
            if ((!groupSpeed && supported(a)) || life.supports(a))
                return true;
            if (a[1] == 34)
                return !a[0] && !a[2] && a[3] >= 0 && size_t(a[3]) < mission.events.size() &&
                       size_t(a[3]) != i && a[4] == -1 && a[5] == -1 && a[6] == -1 && !a[7];
            if (!a[0] && !a[7] && a[3] > 0 && (a[1] == 21 || a[1] == 3) &&
                (a[2] == 32 || a[2] == 33) && a[4] == -1 && a[5] == -1 && a[6] == -1) {
                auto it = targets.find({a[1] == 3 ? 1 : 2, a[3]});
                if (it == targets.end() || (a[1] == 21 && it->second.size() != 1))
                    return false;
                for (auto [index, id] : it->second) {
                    const auto &o = mission.objects[index];
                    if (!life.known(id) || !RouteRuntime::vehicle(o, mission.patrolBoatRules()) ||
                        !RouteRuntime::aircraft(o.type))
                        return false;
                    Command cmd{index, id, true};
                    cmd.waypointZ = a[2] == 32;
                    rule.commands.push_back(cmd);
                }
                return true;
            }
            // MED animation 1 extends the line on fast-rope Black Hawks
            // and lowers the rear ramp on the MH-53.
            if (!a[0] && !a[7] && a[3] > 0 && (a[1] == 21 || a[1] == 3) && a[2] == 34 &&
                a[4] == 1 && (a[5] == 1 || a[5] == -1) && a[6] > 0) {
                auto it = targets.find({a[1] == 3 ? 1 : 2, a[3]});
                if (it == targets.end() || (a[1] == 21 && it->second.size() != 1))
                    return false;
                for (auto [index, id] : it->second) {
                    if (!life.known(id) || (!ropeAircraft(mission.objects[index].type) &&
                                            mission.objects[index].type != 6284))
                        return false;
                    Command cmd{index, id, true};
                    cmd.partAnimation = a[5] * (a[6] / 65536.);
                    rule.commands.push_back(cmd);
                }
                rule.previewVehicleOnly = false;
                return true;
            }
            if (!a[0] && !a[7] && a[1] == 21 && a[2] == 31 && a[3] > 0 && a[4] >= 0 && a[5] == -1 &&
                a[6] == -1) {
                auto it = targets.find({2, a[3]});
                if (it == targets.end() || it->second.size() != 1 || !life.known(a[3]))
                    return false;
                auto [index, id] = it->second.front();
                int carrier = ropeCarrier(mission, mission.objects[index]);
                if (carrier < 0 || (a[4] && a[4] != carrier))
                    return false;
                Command cmd{index, id, false};
                cmd.ropeCarrier = a[4];
                rule.commands.push_back(cmd);
                rule.previewVehicleOnly = false;
                return true;
            }
            // Retail latches a blank dialogue request without scheduling audio.
            if (!mission.slotRules() && a == Record{0, 7, 0, 0, 0, -1, -1, 0})
                return true;
            if (a[0] || a[6] != -1 || a[7] || a[3] <= 0)
                return false;
            // Attach to an emplaced weapon at spawn or after a waypoint visit.
            if (a[1] == 37 && !a[2] && a[4] == -1 && a[5] == -1) {
                auto it = targets.find({2, a[3]});
                if (it == targets.end() || it->second.size() != 1 || !life.known(a[3]))
                    return false;
                auto [index, id] = it->second.front();
                const auto &gunner = mission.objects[index];
                if (index < mission.actorStart || actorModel(gunner.type).empty())
                    return false;
                Command c{index, id, false};
                // BH17 sends the gunner to a marker beside the cab. His
                // starting position is across the street from the pickup.
                if (mission.profile == SimulationProfile::Current && tests.size() == 1 &&
                    tests.front() == Record{0, 2, 7, id, tests.front()[4], tests.front()[5], -1, 0}) {
                    const auto &test = tests.front();
                    for (const auto &marker : mission.objects) {
                        if (marker.type != 6005 || marker.route != test[4] || marker.waypoint != test[5])
                            continue;
                        for (size_t j = 0; j < mission.objects.size(); ++j) {
                            const auto &v = mission.objects[j];
                            if (v.type != 1255 || std::hypot(v.x - marker.x, v.y - marker.y,
                                                            v.z - marker.z) >= 3.)
                                continue;
                            if (c.destination != SIZE_MAX || !life.known(v.id))
                                return false;
                            c.destination = j;
                        }
                    }
                }
                if (c.destination == SIZE_MAX &&
                    std::none_of(mission.objects.begin(), mission.objects.end(), [&](const auto &obj) {
                        return (obj.type == 6207 || obj.type == 6284) &&
                               std::hypot(obj.x - gunner.x, obj.y - gunner.y, obj.z - gunner.z) < 4.;
                    }))
                    return false;
                c.emplace = true;
                rule.commands.push_back(c);
                rule.previewVehicleOnly = false;
                return true;
            }
            if (!a[2] && a[4] == -1 && a[5] == -1 &&
                (a[1] == 2 || a[1] == 20 || a[1] == 22) && vacant(a[3], a[1] == 2))
                return true;
            if (a[1] == 21 && a[5] == -1 &&
                (((a[2] == 29 || a[2] == 30) && a[4] >= 0 && a[4] <= 90) ||
                 (a[2] == 15 && !a[4])) && vacant(a[3], false))
                return true;
            // TS02 departure releases a fire team including an absent
            // gunner. A missing unblind recipient is inert in a takeoff
            // batch with live roster entries. Ambiguous SSNs still fail.
            if (a[1] == 21 && a[2] == 15 && !a[4] && a[5] == -1 && a[3] != 10000 &&
                !targets.count({2, a[3]}) &&
                std::none_of(mission.objects.begin(), mission.objects.end(),
                             [&](const Object &o) { return o.id == a[3]; }) &&
                std::any_of(rule.commands.begin(), rule.commands.end(),
                            [](const Command &c) { return c.flight == Command::Takeoff; }) &&
                std::any_of(event.actions.begin(), event.actions.end(), [&](const Record &r) {
                    return r[1] == 21 && r[2] == 15 && !r[4] && life.supports(r);
                }))
                return true;
            // SSN tables clear invulnerability (BH06) or targeting (BH20)
            // before assigning each number. A reset on an absent actor is
            // inert only in this exact pair. Keep that SSN absent in tests.
            if (a[1] == 21 && (a[2] == 43 || a[2] == 44) && a[4] == 0 && a[5] == -1 &&
                a[3] != 10000 && !targets.count({2, a[3]}) &&
                std::none_of(mission.objects.begin(), mission.objects.end(),
                             [&](const Object &o) { return o.id == a[3]; })) {
                if (actionIndex + 1 < event.actions.size()) {
                    const auto &next = event.actions[actionIndex + 1];
                    return next[1] == 5 && next[2] == 1 && next[4] == a[3] && supported(next);
                }
            }
            // Empty groups have no route to clear. Preserve other orders
            // in the batch. Group 1 can denote the local player.
            if (!mission.slotRules() && a[3] > 1 && a[3] < 128 &&
                !targets.count({1, a[3]}) && a == Record{0, 1, 0, a[3], 0, -1, -1, 0})
                return true;
            // Alert, unblind and vaporize have no persistent group state.
            // Last Stand still sends these to an empty group on building exit.
            if (a[3] > 1 && a[3] < 128 && !targets.count({1, a[3]}) && a[5] == -1 &&
                ((a[1] == 3 && ((a[2] == 5 && a[4] == -1) || (a[2] == 15 && a[4] == 0))) ||
                 (a[1] == 4 && !a[2] && a[4] == -1)))
                return true;
            // TS04 asks an absent group to take off. An empty order
            // neither moves the player aircraft nor cancels later actions.
            if (mission.profile == SimulationProfile::Current &&
                a == Record{0, 3, 28, a[3], 5, -1, -1, 0} && !targets.count({1, a[3]}) &&
                vacant(a[3], true))
                return true;
            // BH10 issues Land to an empty group at rooftop arrival.
            // It has no recipients. Never substitute the player aircraft,
            // or ignore a landing request on an actual group.
            if (a[1] == 3 && a[2] == 28 && a[4] == 4 && a[5] == -1 && a[3] > 1 && a[3] < 128 &&
                !targets.count({1, a[3]}))
                return true;
            // MED AI order 28 also addresses ground vehicles. Only
            // issue these modes to aircraft with a supported gear model.
            if ((a[1] == 3 || a[1] == 21) && a[2] == 28 && (a[4] == 4 || a[4] == 5) && a[5] == -1) {
                auto aircraft = targets.find({a[1] == 3 ? 1 : 2, a[3]});
                if (aircraft == targets.end())
                    return false;
                for (auto [index, id] : aircraft->second) {
                    const auto &o = mission.objects[index];
                    // TS02 pairs the same movement order with a ground
                    // route and explicit speeds on the two technicals.
                    // The route starts the engine without a flight command.
                    if (o.type == 1239 && a[1] == 3 && a[4] == 5 && life.known(id) &&
                        RouteRuntime::vehicle(o, mission.patrolBoatRules()) &&
                        std::any_of(event.actions.begin(), event.actions.end(),
                                    [&](const Record &r) {
                                        return r[1] == 1 && r[3] == a[3] && r[4] > 0 && r[4] < 125;
                                    }))
                        continue;
                    if (!life.known(id) || !RouteRuntime::vehicle(o, mission.patrolBoatRules()) ||
                        !RouteRuntime::transport(o.type))
                        return false;
                    Command cmd{index, id, true};
                    cmd.flight = a[4] == 4 ? Command::Land : Command::Takeoff;
                    // At the embassy the area includes the cabin. The
                    // release orders distinguish an exit from a pickup.
                    if (cmd.flight == Command::Takeoff &&
                        std::any_of(
                            event.actions.begin(), event.actions.end(), [&](const Record &r) {
                                if (r[1] != 21 || r[2] != 15 || r[4])
                                    return false;
                                auto rider = targets.find({2, r[3]});
                                return rider != targets.end() && rider->second.size() == 1 &&
                                       initialCarrier(
                                           mission, mission.objects[rider->second[0].first]) == cmd.id;
                            }))
                        cmd.flight = Command::UnloadThenTakeoff;
                    rule.commands.push_back(cmd);
                }
                rule.previewVehicleOnly = false;
                return true;
            }
            if (a[1] == 7)
                return !a[2] && a[4] >= -1 && a[4] <= 1 && a[5] == -1 &&
                       validDialogue(mission, a[3]);
            if (a[1] == 26 || a[1] == 18) {
                auto source = targets.find({a[1] == 18 ? 1 : 2, a[3]});
                auto target = portals.find(a[4]);
                if (a[2] || a[4] < 0 || a[5] != -1 || source == targets.end() ||
                    (a[1] == 26 && source->second.size() != 1) || target == portals.end() ||
                    target->second == SIZE_MAX)
                    return false;
                for (auto [index, id] : source->second) {
                    const auto &o = mission.objects[index];
                    if (!life.known(id) || o.type == 6088 || initialCarrier(mission, o) >= 0)
                        return false;
                    Command warp{index, id, RouteRuntime::vehicle(o, mission.patrolBoatRules())};
                    warp.teleport = target->second;
                    rule.commands.push_back(warp);
                }
                rule.previewVehicleOnly = false;
                return true;
            }
            const bool redirect = a[1] == 1 || a[1] == 19;
            bool footOnly = false, vehicleOnly = false, walkToStart = false;
            const bool velocity = a[1] == 11 || a[1] == 23;
            size_t destination = SIZE_MAX;
            if (redirect && a[4] == 125) {
                auto target = targets.find({2, a[5]});
                if (a[2] || target == targets.end() || target->second.size() != 1 ||
                    !life.known(a[5]))
                    return false;
                destination = target->second.front().first;
            } else if (redirect && (a[4] == 0 || a[4] == 126 || a[4] == 127)) {
                // BH03 also issues SSNtoWP(ssn, 0) in WAC to stop walking.
                // Clearing a path leaves its patrol speed available for reuse.
                if (!a[4])
                    rule.previewVehicleOnly = false;
                if (a[2] || (a[5] != 0 && a[5] != -1))
                    return false;
            } else if (redirect) {
                if (a[2] || a[4] < 1 || a[4] >= 125 || a[5] < -1)
                    return false;
                if (a[5] >= 0) {
                    auto it = waypoints.find({a[4], a[5]});
                    // Retail still latches the BH18 alert and dispatch pair
                    // when the entire path is absent. Leave existing movement
                    // alone. A gap or duplicate in a real path remains invalid.
                    // BH04 issues the same order on its own. The range
                    // probe confirms that the dependent event still fires.
                    bool alert = actionIndex == 1 && event.actions.size() == 2 &&
                                 event.actions.front() == Record{0, 3, 5, a[3], -1, -1, -1, 0} &&
                                 life.supports(event.actions.front());
                    bool single = mission.profile == SimulationProfile::Current &&
                                  event.actions.size() == 1 && a[3] > 1 && a[3] < 128;
                    if (it == waypoints.end() && !a[5] && a[1] == 1 && (alert || single)) {
                        auto first = waypoints.lower_bound({a[4], 0});
                        auto group = targets.find({1, a[3]});
                        auto soldier = [&](auto member) {
                            const auto &o = mission.objects[member.first];
                            return member.first >= mission.actorStart && life.known(o.id) &&
                                   o.type != 1550 && !actorModel(o.type).empty() &&
                                   initialCarrier(mission, o) < 0;
                        };
                        if ((first == waypoints.end() || first->first.first != a[4]) &&
                            group != targets.end() && !group->second.empty() &&
                            std::all_of(group->second.begin(), group->second.end(), soldier))
                            return true;
                        // A single vehicle order still has to pass the
                        // directory and recipient checks below.
                        if (alert)
                            return false;
                    }
                    // BH17 event 68 sends one soldier one past the last
                    // marker. Retail walks to the original start, even if
                    // the player moved before the order (probe_foot_orders.py).
                    if (it == waypoints.end() && a[1] == 19 && a[5] > 0 && a[5] <= 255 &&
                        mission.profile == SimulationProfile::Current && mission.start.type == 6001 &&
                        vehicleMarkers[a[4]] == 0) {
                        auto point = waypoints.lower_bound({a[4], 0});
                        for (int n = 0; n < a[5]; ++n, ++point)
                            if (point == waypoints.end() || point->first != std::make_pair(a[4], n) ||
                                point->second != 1)
                                return false;
                        if (point != waypoints.end() && point->first.first == a[4])
                            return false;
                        walkToStart = footOnly = true;
                    } else if (it == waypoints.end()) {
                        if (!mission.vehiclePathRules() || a[1] != 1 || a[5] ||
                            !mission.emptyOneWay[a[4]] || !targets.count({1, a[3]}))
                            return false;
                        vehicleOnly = true;
                    } else if (it->second != 1) {
                        if (a[5] || vehicleMarkers[a[4]] < 3 || vehicleMarkers[a[4]] != it->second)
                            return false;
                        vehicleOnly = true;
                    }
                } else {
                    auto it = waypoints.lower_bound({a[4], 0});
                    if (it == waypoints.end() || it->first.first != a[4])
                        return false;
                    for (; it != waypoints.end() && it->first.first == a[4]; ++it)
                        if (it->second == 2 && repeatedTails.count(it->first))
                            footOnly = true;
                        else if (it->second != 1)
                            return false;
                    rule.previewVehicleOnly = false;
                }
            } else {
                if (a[4] < 0 || a[5] != -1)
                    return false;
                if (velocity ? a[2] != 0
                             : (!groupSpeed && (a[1] != 21 || (a[2] != 29 && a[2] != 30))))
                    return false;
            }
            auto it = targets.find({a[1] == 1 || a[1] == 3 || a[1] == 11 ? 1 : 2, a[3]});
            if (it == targets.end()) {
                // Resolve the destination first. A bad list, waypoint or
                // follow target is still an invalid order.
                // Jungle Raid dispatches the player boat and a vacant
                // escort group together. Keep valid speed orders atomic.
                if (mission.profile == SimulationProfile::Current && a[1] == 11 &&
                    a[4] <= 255 && vacant(a[3], true))
                    return true;
                if (redirect && a[4] != 125)
                    return vacant(a[3], a[1] == 1);
                return groupSpeed && supported(a);
            }
            for (auto [index, id] : it->second) {
                if (!life.known(id))
                    return false;
                const auto &o = mission.objects[index];
                bool vehicle = RouteRuntime::vehicle(o, mission.patrolBoatRules());
                if (vehicleOnly && mission.emptyOneWay[a[4]] && !dispatchJeep(o.type))
                    return false;
                if ((footOnly && vehicle) || (vehicleOnly && !vehicle))
                    return false;
                if (!vehicle) {
                    // A numbered foot route may require a safe dismount.
                    // The scene must approve the entire batch before firing.
                    bool seated = initialCarrier(mission, o) >= 0;
                    if (index < mission.actorStart || o.type == 1550 ||
                        actorModel(o.type).empty() || (seated && (!redirect || a[4] == 125)) ||
                        velocity || (!redirect && a[4] > 25)) {
                        // Group AI speed is also a persistent setting for
                        // passengers. Never move a seated member on foot.
                        if (groupSpeed)
                            continue;
                        return false;
                    }
                    rule.previewVehicleOnly = false;
                }
                Command command{index, id, vehicle};
                if (redirect) {
                    if (vehicle && a[4] >= 125)
                        return false;
                    command.destination = destination;
                    command.walkToStart = walkToStart;
                    command.clearRoute = a[4] == 0;
                    command.route = a[4];
                    command.point = a[5];
                } else {
                    if (velocity || a[2] == 30)
                        command.patrol = a[4];
                    if (velocity || a[2] == 29)
                        command.combat = a[4];
                }
                rule.commands.push_back(command);
            }
            return true;
        };
        for (size_t j = 0; schedule && j < event.actions.size(); ++j) {
            size_t start = rule.commands.size();
            schedule = compile(j);
            if (report && !schedule)
                (*report)[i] = {Diagnostic::Action, j};
            const auto &a = event.actions[j];
            if (hasTransfers && groupCommand(a))
                for (size_t k = start; k < rule.commands.size(); ++k) {
                    rule.commands[k].roster = a[3];
                    rule.commands[k].action = j;
                }
        }
        if (!schedule) {
            // Keep dangling references unimplemented. A positive area check
            // with no rectangle can only suppress an optional radio line.
            // No dependent rule may consume it, even under NOT.
            auto &a = event.actions;
            auto &t = event.triggers;
            // Weapons Range South contains three empty waypoint listeners.
            // No side effects are possible, but keep the index unavailable
            // to BMS dependencies and WAC event() checks.
            if (a.empty() && !event.flags && !event.interval && event.delay >= 0 && t.size() == 1 &&
                t[0] == Record{0, 1, 7, 1, t[0][4], t[0][5], -1, 0} && t[0][4] >= 100 &&
                t[0][4] < 125 && t[0][5] >= 0 && !waypoints.count({t[0][4], t[0][5]}))
                ++isolated;
            if (!event.flags && !event.interval && !event.delay && a.size() == 1 && a[0][1] == 7 &&
                a[0][4] == 0 && compile(0) && !t.empty() &&
                std::all_of(t.begin(), t.end(), [&](const Record &r) {
                    return !r[0] && (accepts(r, mission) ||
                                     (r == Record{0, 1, 10, 1, r[4], -1, -1, 0} && r[4] > 0 &&
                                      std::none_of(areas.begin(), areas.end(),
                                                   [&](auto &b) { return b[0] == r[4]; })));
                }))
                ++isolated;
            ++unsupported;
            continue;
        }
        ordered[i] = !rule.commands.empty();
        rules.push_back(std::move(rule));
    }
    // BH17 rescue stages guard against the other loss events having fired.
    // Paired one-shot NOT checks read committed state in file order. Neither
    // needs the other to run first, but both rules must still be valid.
    std::set<std::pair<size_t, size_t>> guards;
    if (mission.profile == SimulationProfile::Current)
        for (const auto &rule : rules)
            if (!rule.event.flags && !rule.hasOr)
                for (const auto &t : rule.event.triggers)
                    if (t[1] == 3 && t[0] == 1)
                        guards.emplace(rule.index, t[3]);
    std::vector<std::vector<size_t>> dependents(triggered.size()), guarded(triggered.size());
    std::vector<size_t> missing(triggered.size()), ready;
    for (auto &rule : rules) {
        for (const auto &t : rule.event.triggers)
            if (t[1] == 3) {
                // A one-shot rule can test its own unfired state (BH19
                // approach). The latch is false until the batch commits.
                if (t[0] == 1 && size_t(t[3]) == rule.index && !rule.event.flags && !rule.hasOr)
                    continue;
                if (t[0] == 1 && guards.count({rule.index, t[3]}) && guards.count({t[3], rule.index})) {
                    guarded[t[3]].push_back(rule.index);
                    continue;
                }
                ++missing[rule.index];
                dependents[t[3]].push_back(rule.index);
            }
        if (!missing[rule.index])
            ready.push_back(rule.index);
    }
    while (!ready.empty()) {
        auto id = ready.back();
        ready.pop_back();
        implemented[id] = true;
        for (auto child : dependents[id])
            if (!--missing[child])
                ready.push_back(child);
    }
    // Reconnect the guard edges for invalidation only. Propagate a missing
    // actor, positive cycle or blocked terminal through every guarded peer.
    for (const auto &rule : rules) {
        auto i = rule.index;
        dependents[i].insert(dependents[i].end(), guarded[i].begin(), guarded[i].end());
        if (!implemented[i])
            ready.insert(ready.end(), guarded[i].begin(), guarded[i].end());
    }
    auto invalidate = [&](bool outcome) {
        while (!ready.empty()) {
            auto id = ready.back();
            ready.pop_back();
            if (!implemented[id])
                continue;
            if (report && outcome)
                (*report)[id] = {Diagnostic::Outcome};
            implemented[id] = false;
            for (auto child : dependents[id])
                ready.push_back(child);
        }
    };
    invalidate(false);
    if (report)
        for (const auto &rule : rules)
            if (!implemented[rule.index])
                (*report)[rule.index] = {Diagnostic::Dependency};
    // A missing script or actor rule can change the terminal result.
    // Do not award a win from a partial interpretation.
    if (unsupported != isolated ||
        (!mission.script.empty() && !WacRuntime::validatedEffects(mission, *this)) ||
        std::any_of(rules.begin(), rules.end(),
                    [&](const Rule &r) { return !implemented[r.index]; })) {
        auto terminal = [](const Rule &rule) {
            // A confirmed local death cannot depend on a missing world
            // object. Keep the scripted loss and its final radio message.
            const auto &e = rule.event;
            if (!rule.hasOr &&
                std::find(e.triggers.begin(), e.triggers.end(),
                          Record{0, 2, 4, 10000, -1, -1, -1, 0}) != e.triggers.end() &&
                std::none_of(e.actions.begin(), e.actions.end(),
                             [](const Record &a) { return a[1] == 8; }))
                return false;
            return std::any_of(rule.event.actions.begin(), rule.event.actions.end(),
                               [](const Record &a) { return a[1] == 8 || a[1] == 9; });
        };
        for (const auto &rule : rules)
            if (terminal(rule))
                ready.push_back(rule.index);
        invalidate(true);
    }
    auto keep = std::remove_if(rules.begin(), rules.end(),
                               [&](const Rule &r) { return !implemented[r.index]; });
    unsupported += size_t(rules.end() - keep);
    rules.erase(keep, rules.end());
    // Evaluate launch conditions before the first simulation step can
    // commit an ordinary delayed action. Keep file order within each set.
    if (std::any_of(rules.begin(), rules.end(), [](const Rule &r) {
            return r.event.flags == 2 && !r.event.triggers.empty();
        }))
        std::stable_partition(rules.begin(), rules.end(),
                              [](const Rule &r) { return r.event.flags == 2; });
    ruleIndex.assign(triggered.size(), SIZE_MAX);
    for (size_t n = 0; n < rules.size(); ++n)
        ruleIndex[rules[n].index] = n;
}

bool EventRuntime::recipient(const Command &c, const Event &event) const {
    if (!c.roster)
        return true;
    int group = life.find(c.id)->group;
    for (size_t i = 0; i < c.action; ++i) {
        const auto &a = event.actions[i];
        if ((a[1] == 25 && a[3] == c.id) || (a[1] == 17 && a[3] == group))
            group = a[4];
    }
    return group == c.roster;
}

void EventRuntime::transfer(const Record &a) {
    // Copy before removing members from the source. Preserve mission
    // order so a group transfer never reverses a boarding queue.
    const auto source = subjects[{a[1] == 17 ? 1 : 2, a[3]}];
    for (auto member : source) {
        int id = member.second;
        int &old = groupOf[id];
        if (old == a[4])
            continue;
        if (old > 0) {
            auto &roster = subjects.at({1, old});
            roster.erase(std::remove(roster.begin(), roster.end(), member), roster.end());
        }
        auto &dest = subjects[{1, a[4]}];
        dest.insert(std::lower_bound(dest.begin(), dest.end(), member), member);
        life.transfer(id, a[4]);
        old = a[4];
        ++rosterRevision;
    }
}

void EventRuntime::apply(const Record &a) {
    if (a[1] == 17 || a[1] == 25) {
        transfer(a);
        return;
    }
    if (life.apply(a) && !(a[1] == 3 && a[2] == 42))
        return;
    int id = a[3];
    std::string number = std::to_string(id);
    switch (a[1]) {
    case 3: {
        if (a[2] != 29 && a[2] != 30 && a[2] != 42)
            break;
        auto &g = groups[id];
        if (a[2] == 29)
            g.combat = a[4];
        else if (a[2] == 30)
            g.patrol = a[4];
        else {
            g.minDistance = a[4];
            g.maxDistance = a[5];
        }
        last = "Group " + number + " orders";
        break;
    }
    case 34:
        if (ruleIndex[id] != SIZE_MAX) {
            auto &r = rules[ruleIndex[id]];
            triggered[id] = false;
            r.done = r.pending = false;
            r.due = r.eligible = firstTrigger[id] = 0;
        }
        break;
    case 7:
        if (id)
            (a[4] == 1 ? closingRequests : dialogueRequests).push_back(id);
        break;
    case 5: {
        // Keep BMS arithmetic at 32 bits even in the 64-bit interpreter.
        uint32_t value = variables[id], delta = a[2] >= 4 ? 1u : uint32_t(a[4]);
        if (a[2] == 1)
            value = delta;
        else if (a[2] == 2 || a[2] == 4)
            value += delta;
        else
            value -= delta;
        variables[id] = value <= INT32_MAX ? int(value) : int(int64_t(value) - (1LL << 32));
        last = "Variable " + number + " set";
        break;
    }
    case 8:
    case 9:
        result = a[1] == 8 ? Result::BlueWin : Result::RedWin;
        last = a[1] == 8 ? "Blue wins" : "Red wins";
        break;
    case 14:
    case 15:
        (a[1] == 14 ? completed : failed)[id - 1] = true;
        last = "Objective " + number + (a[1] == 14 ? " completed" : " failed");
        break;
    case 38:
        groupZeroOn = a[4] != 0;
        break;
    case 40:
        waypointsVisible = id != 0;
        break;
    case 27:
        particleRequests.push_back(id);
        last = "Effect " + number;
        break;
    case 35:
    case 36:
        (a[1] == 35 ? visible : lossVisible)[id - 1] = a[4] != 0;
        last = "Objective " + number + (a[4] ? " shown" : " hidden");
        break;
    }
}

void EventRuntime::step(double dt, const Player &player, const Movement *movement) {
    dialogueRequests.clear();
    closingRequests.clear();
    particleRequests.clear();
    if (!std::isfinite(dt) || dt < 0 || !std::isfinite(player.x) || !std::isfinite(player.y))
        return;
    if (result != Result::Running) {
        // The final waypoint can schedule both a win and a later objective
        // confirmation. Only finish already latched, one-shot credits. No
        // new predicates, combat or orders may run during the closing view.
        if (result == Result::BlueWin) {
            elapsed += dt;
            for (auto &rule : rules) {
                const auto &e = rule.event;
                if (!rule.pending || rule.done || rule.due > elapsed + 1e-9 || e.flags ||
                    e.actions.size() != 1 || e.actions[0][1] != 14)
                    continue;
                apply(e.actions[0]);
                firstTrigger[rule.index] = rule.due;
                triggered[rule.index] = rule.done = true;
                rule.pending = false;
                ++fired;
                if (observer)
                    observer->fired(rule.index);
            }
        }
        return;
    }
    if (!collectedGroup && !manuals.empty() && movement)
        collectManual(player, *movement);
    bool outside = hasBoundary && std::none_of(areas.begin(), areas.end(), [&](const Record &a) {
                       return a[7] == 1 && contains(a, player);
                   });
    awolSeconds = outside ? awolSeconds + dt : 0;
    for (auto &rule : rules) {
        if (rule.done || rule.eligible > elapsed + dt + 1e-9)
            continue;
        const auto &e = rule.event;
        // A terminal action freezes gameplay, but a later, immediate
        // casualty cleanup in this same tick must still run. BH19 orders
        // the gunner killed after reporting the loss of his vehicle.
        if (result != Result::Running &&
            (e.delay || e.triggers.size() != 1 || e.actions.size() != 1 || e.triggers[0][0] ||
             e.triggers[0][1] != 2 || e.triggers[0][2] != 4 || e.actions[0][1] != 20))
            continue;
        if (!rule.pending) {
            // The cabin can already overlap the exit area. Start the
            // departure delay after the player leaves, as in route playback.
            if (player.carrier &&
                std::any_of(rule.commands.begin(), rule.commands.end(), [&](const Command &c) {
                    return c.flight == Command::UnloadThenTakeoff && c.id == player.carrier &&
                           recipient(c, e);
                }))
                continue;
            const double start = std::max(elapsed, rule.eligible);
            // Retail evaluates in file order. A later OR can recover
            // a false prefix, and a later AND can veto a true one. Fold
            // readiness times too, so a large tick preserves delays.
            double when = start;
            bool joinOr = false;
            size_t predicateIndex = 0;
            for (auto t : e.triggers) {
                const bool nextOr = (t[0] & 2) != 0;
                t[0] &= 1;
                double time = start;
                bool pass = matches(t, player, movement);
                // A later batch cannot see a countdown's effect until it is
                // scanned. Event and variable watches share this boundary.
                if (pass && batchSize && !t[0] && (t[1] == 3 || t[1] == 4)) {
                    size_t source = SIZE_MAX;
                    if (t[1] == 3)
                        source = t[3];
                    else if (auto it = startupWrites.find(t[3]); it != startupWrites.end())
                        source = it->second;
                    if (source < startupTimers.size() && startupTimers[source]) {
                        size_t from = source / batchSize, to = rule.index / batchSize;
                        size_t scans = (to + 4 - from) % 4;
                        if (to == from && rule.index < source)
                            scans = 4;
                        time = std::max(time, firstTrigger[source] + scans * 16. / 62.);
                        pass = time <= elapsed + dt + 1e-9;
                    }
                }
                if (observer)
                    observer->predicate(rule.index, predicateIndex++, pass);
                if (!pass)
                    time = std::numeric_limits<double>::infinity();
                else if (t[1] == 7 && t[2] == 36 && !t[0])
                    time = std::max(start, elapsed + dt - awolSeconds + t[3]);
                else if (t[1] == 3 && !t[0])
                    time = std::max(time, firstTrigger[t[3]]);
                when = joinOr ? std::min(when, time) : std::max(when, time);
                joinOr = nextOr;
            }
            // A startup rule samples its conditions once. A late change
            // cannot arm it, but a matched rule keeps its own action delay.
            if (!std::isfinite(when) || (e.flags == 2 && when > start)) {
                if (e.flags == 2)
                    rule.done = true;
                continue;
            }
            rule.pending = true;
            rule.due = when + rule.delay;
            if (observer)
                observer->pending(rule.index, rule.due);
        }
        if (rule.due > elapsed + dt + 1e-9)
            continue;
        if (!rule.commands.empty()) {
            if (!movement)
                continue;
            if (movement->issue) {
                std::vector<Command> live;
                if (hasTransfers)
                    for (const auto &cmd : rule.commands)
                        if (recipient(cmd, e))
                            live.push_back(cmd);
                const auto &orders = hasTransfers ? live : rule.commands;
                if (!orders.empty() && !movement->issue(orders))
                    continue;
            } else if (coordinated || !rule.previewVehicleOnly || e.flags == 1 ||
                       !movement->dispatched || !movement->dispatched(rule.index))
                continue;
        }
        for (const auto &a : e.actions) {
            apply(a);
            if (batchSize && a[1] == 5) {
                if (startupTimers[rule.index])
                    startupWrites[a[3]] = rule.index;
                else
                    startupWrites.erase(a[3]);
            }
        }
        if (!triggered[rule.index])
            firstTrigger[rule.index] =
                !rule.commands.empty() ? std::max(elapsed, rule.due) : rule.due;
        triggered[rule.index] = true;
        ++fired;
        if (observer)
            observer->fired(rule.index);
        rule.pending = false;
        rule.done = e.flags != 1;
        rule.eligible = rule.due + e.interval * unit;
    }
    contacts.clear();
    elapsed += dt;
}
} // namespace bhd
