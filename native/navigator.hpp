#pragma once
#include "briefing.hpp"
#include <cmath>
#include <set>

namespace bhd {
namespace navigator_detail {
// MED's sample.mis marks Player Path with attrib 3. In a v17 BMS the
// 128 lists immediately after the objects each hold flags, a count, and
// 32 zero-based indices into the third (marker) object partition. The
// list preserves the authored order even when point numbers have gaps.
inline std::vector<Object> path(const Mission &m, const Bytes &data,
                                const std::map<std::string, std::string> &text) {
    if (data.size() < 616 || !std::equal(data.begin(), data.begin() + 4, "BMS\x11"))
        return {};
    auto word = [&](size_t i) { return size_t(data[i]) + (size_t(data[i + 1]) << 8); };
    auto value = [&](size_t i) { return word(i) + (word(i + 2) << 16); };
    size_t start = 616 + word(578) + word(582);
    size_t first = value(164) + value(168), count = value(172);
    size_t total = first + count + value(176);
    if (total != m.objects.size() || start > data.size() || total > (data.size() - start) / 176)
        return {};
    size_t table = start + total * 176;
    if (data.size() - table < 128 * 136)
        return {};
    std::vector<Object> result;
    int best = 0;
    bool tie = false;
    for (int route = 1; route < 125; ++route) {
        size_t p = table + 136 * route;
        if (!(value(p) & 2) || !value(p + 4))
            continue;
        if (value(p + 4) > 32)
            return {};
        std::vector<Object> candidate;
        bool named = false;
        for (size_t j = 0; j < value(p + 4); ++j) {
            size_t index = value(p + 8 + 4 * j);
            if (index >= count)
                return {};
            auto o = m.objects[first + index];
            if (o.type != 6005 || o.route != route ||
                (!candidate.empty() && o.waypoint <= candidate.back().waypoint))
                return {};
            o.model.clear();
            // BH10 uses slot 000 for Alpha. Other missions use an empty
            // slot 000. Never synthesize a name from the point number.
            if (o.waypointName >= 0 && o.waypointName <= 999) {
                auto key = "STRWPNAME" + std::to_string(1000 + o.waypointName).substr(1);
                auto it = text.find(key);
                if (it != text.end())
                    o.model = it->second;
            }
            named |= !o.model.empty() && o.waypointName > 0;
            candidate.push_back(std::move(o));
        }
        // Some SP maps also mark NPC routes. Only one path has assigned
        // names. TS03 has a single, entirely unnamed player route.
        int rank = named ? 2 : 1;
        if (rank == best)
            tie = true;
        if (rank > best) {
            best = rank;
            result = std::move(candidate);
            tie = false;
        }
    }
    return tie ? std::vector<Object>{} : result;
}
} // namespace navigator_detail

class Navigator {
    struct Rule {
        size_t id;
        std::vector<Record> tests;
        int display = -1;
        double delay = 0, due = -1;
        bool either = false;
    };
    std::vector<Object> path;
    size_t current = 0;
    int pickupDispatch = -1;
    bool visible = true;
    std::map<int, Record> areas;
    std::map<int, std::vector<size_t>> singles, groups;
    size_t rosterRevision = 0;
    std::set<std::pair<int, int>> passed;
    std::map<std::pair<int, int>, size_t> markers;
    std::vector<bool> fired;
    std::vector<Rule> rules;
    double elapsed = 0;

    bool happened(int id, const EventRuntime &events) const {
        return id >= 0 && size_t(id) < fired.size() &&
               (fired[id] || (size_t(id) < events.triggered.size() && events.triggered[id]));
    }
    bool test(const Record &t, const Player &player, const std::vector<Object> &objects,
              const EventRuntime &events) const {
        if (t[6] != -1 || t[7])
            return false;
        if (events.life.accepts(t))
            return events.life.matches(t, player);
        if (t[1] == 3 && t[2] == 0 && t[4] == -1 && t[5] == -1 && !t[0])
            return happened(t[3], events);
        if (t[1] == 4 && t[2] == 1 && t[5] == -1) {
            auto v = events.variables.find(t[3]);
            return v != events.variables.end() && ((v->second == t[4]) != bool(t[0]));
        }
        if ((t[1] != 1 && t[1] != 2) || t[0])
            return false;
        bool group = t[1] == 1;
        bool local = t[3] == (group ? 1 : 10000);
        auto &index = group ? groups : singles;
        auto members = index.find(t[3]);
        if (!local && (members == index.end() || members->second.size() != 1 ||
                       members->second.front() >= objects.size()))
            return false;
        if (t[2] == 7) {
            if (local)
                return passed.count({t[4], t[5]});
            auto &o = objects[members->second.front()];
            // The route cursor may pass multiple points per frame. Check
            // proximity too, since a redirect can also change the cursor.
            auto marker = markers.find({t[4], t[5]});
            if (marker == markers.end() || marker->second >= objects.size() || o.route != t[4] ||
                o.waypoint <= t[5])
                return false;
            auto &target = objects[marker->second];
            return std::hypot(o.x - target.x, o.y - target.y) <= target.waypointDistance;
        }
        if (t[2] != 10 || t[5] != -1)
            return false;
        auto it = areas.find(t[4]);
        if (it == areas.end())
            return false;
        auto &a = it->second;
        return local ? contains(a, player) : contains(a, objects[members->second.front()]);
    }
    void compile(const Mission &m) {
        fired.resize(m.events.size());
        // Last Stand switches directly to the pickup marker when the
        // helicopter dispatches the relief convoy. The player can be
        // nowhere near the mortar waypoint when this happens.
        if (path.size() >= 2) {
            int id = path[path.size() - 2].advancement;
            if (id >= 0 && size_t(id) < m.events.size()) {
                auto &event = m.events[id];
                if (event.triggers.size() == 1 && event.triggers[0][0] == 0 &&
                    event.triggers[0][1] == 1 && event.triggers[0][2] == 7 &&
                    event.triggers[0][3] > 1 &&
                    std::any_of(event.actions.begin(), event.actions.end(), [](const Record &a) {
                        return a[1] == 1 && a[3] > 1 && a[4] > 0 && a[4] < 125;
                    }))
                    pickupDispatch = id;
            }
        }
        for (auto &a : m.areas)
            if (!areas.emplace(a[0], a).second)
                areas[a[0]] = {};
        for (size_t i = 0; i < m.objects.size(); ++i) {
            auto &o = m.objects[i];
            if (o.type == 6005) {
                auto [it, unique] = markers.emplace(std::make_pair(o.route, o.waypoint), i);
                if (!unique)
                    it->second = m.objects.size();
            }
            singles[o.id].push_back(i);
            if (o.group > 0)
                groups[o.group].push_back(i);
        }
        std::set<size_t> needed;
        for (auto &o : path)
            if (o.advancement >= 0)
                needed.insert(size_t(o.advancement));
        for (size_t i = 0; i < m.events.size(); ++i)
            for (auto &a : m.events[i].actions)
                if (a[1] == 40)
                    needed.insert(i);
        std::vector<size_t> work(needed.begin(), needed.end());
        while (!work.empty()) {
            auto i = work.back();
            work.pop_back();
            if (i >= m.events.size())
                continue;
            for (auto &t : m.events[i].triggers)
                if (t[1] == 3 && t[2] == 0 && t[3] >= 0 && needed.insert(t[3]).second)
                    work.push_back(t[3]);
        }
        for (auto i : needed) {
            if (i >= m.events.size())
                continue;
            auto &e = m.events[i];
            if (e.delay < 0 || e.interval || (e.actions.empty() && e.triggers.empty()) ||
                (e.flags != 0 && !(e.flags == 2 && e.triggers.empty())))
                continue;
            Rule rule{i, e.triggers};
            rule.delay = e.delay / (64. * 65536);
            for (auto &a : e.actions)
                if (a == Record{0, 40, 0, 0, -1, -1, -1, 0} ||
                    a == Record{0, 40, 0, 1, -1, -1, -1, 0})
                    rule.display = a[3];
            rule.either = rule.tests.size() > 1 && rule.tests.front()[0] == 2;
            bool valid = true;
            for (size_t j = 0; j < rule.tests.size(); ++j) {
                int &flags = rule.tests[j][0];
                if (flags < 0 || flags > 2 ||
                    (j + 1 < rule.tests.size() && (flags == 2) != rule.either))
                    valid = false;
                if (flags == 2)
                    flags = 0;
            }
            if (valid)
                rules.push_back(std::move(rule));
        }
    }

  public:
    Navigator(const std::filesystem::path &root, const Mission &m) {
        if (m.code.size() != 4 || m.code.find_first_not_of("0123456789", 2) != std::string::npos)
            return;
        bool ts = m.code.substr(0, 2) == "TS";
        if (!ts && m.code.substr(0, 2) != "BH")
            return;
        auto archive = root / (ts ? "EXP1.PFF" : "localres.pff");
        auto stem = (ts ? "tsbhd_" : "spbhd_") + m.code.substr(2);
        auto text = briefing_detail::readText(member(archive, stem + ".bin"));
        path = navigator_detail::path(m, member(archive, stem + ".bms"), text);
        if (!path.empty())
            compile(m);
    }
    bool reached(int route, int point, const Player &player) const {
        if (passed.count({route, point}))
            return true;
        if (current >= path.size() || !player.alive)
            return false;
        const auto &o = path[current];
        return route == o.route && point == o.waypoint &&
               std::hypot(o.x - player.x, o.y - player.y) <= o.waypointDistance;
    }
    const Object *waypoint() const {
        return visible && current < path.size() ? &path[current] : nullptr;
    }
    void step(double dt, const Player &player, const std::vector<Object> &objects,
              const EventRuntime &events) {
        if (path.empty() || dt < 0 || !std::isfinite(dt))
            return;
        if (rosterRevision != events.rosterRevision) {
            groups.clear();
            for (size_t i = 0; i < objects.size(); ++i)
                if (objects[i].group > 0)
                    groups[objects[i].group].push_back(i);
            rosterRevision = events.rosterRevision;
        }
        if (current < path.size() && player.alive) {
            auto &o = path[current];
            if (reached(o.route, o.waypoint, player))
                passed.emplace(o.route, o.waypoint);
        }
        for (auto &r : rules) {
            if (fired[r.id])
                continue;
            if (!happened(int(r.id), events)) {
                if (r.due < 0) {
                    auto matches = [&](const Record &t) {
                        return test(t, player, objects, events);
                    };
                    if (!(r.either ? std::any_of(r.tests.begin(), r.tests.end(), matches)
                                   : std::all_of(r.tests.begin(), r.tests.end(), matches)))
                        continue;
                    r.due = elapsed + r.delay;
                }
                if (elapsed + dt + 1e-9 < r.due)
                    continue;
            }
            fired[r.id] = true;
            if (r.display != -1)
                visible = r.display == 1;
        }
        elapsed += dt;
        // Only a committed order advances the display. Do not award
        // visits to skipped markers or reset an already finished path.
        if (pickupDispatch >= 0 && size_t(pickupDispatch) < events.triggered.size() &&
            events.triggered[pickupDispatch] && current + 1 < path.size())
            current = path.size() - 1;
        if (current < path.size()) {
            auto &o = path[current];
            if (passed.count({o.route, o.waypoint}) &&
                (o.advancement == -1 || happened(o.advancement, events)))
                ++current;
        }
    }
};
} // namespace bhd
