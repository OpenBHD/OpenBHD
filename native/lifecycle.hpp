#pragma once
#include "group_orders.hpp"
#include "actors.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace bhd {
// These structures, wrecks and boats require explosive damage.
// Keep them distinct from the generator and small radio sets.
inline bool demolitionTarget(int type, bool current = true) {
    return type == 1615 || type == 1868 || type == 6325 ||
           (current && (type == 6283 || type == 6274 || type == 6333 || type == 6334));
}

// Parked technicals. Event 108 removes the garage group's protection
// only after a charge is planted and the extraction convoy arrives.
inline bool parkedTechnical(int type) {
    return type == 2119 || type == 2120 || type == 2135;
}

// Attribute bits checked with one-hot bmsi_attributes in MED 2.06b,
// item properties and the corresponding v17 binary export. Blind does
// not mean hidden. A unit removed by Vaporize has no known death result.
class Lifecycle {
  public:
    enum class Alert { Unknown, Green, Yellow, Red };
    struct Unit {
        bool active = true, dead = false;
        bool blind = false, guarding = false, indestructible = false;
        Alert alert = Alert::Unknown;
        // Script overrides. Zero is an authored value for both settings.
        int accuracy = -1, attackDistance = -1, team = 0, target = 0;
        int targetGroup = 0, group = 0;
        bool exclusive = false, directOrder = false;
        bool coward = false;
        int structureHealth = -1, firingAngle = 0;
        int type = 0;
        bool gunship = false, firing = false, land = false;
    };

    explicit Lifecycle(const Mission &m, int playerCount = 1) {
        // Start markers are not live actors. Keep only unambiguous marker
        // IDs for exclusive group orders, including generated co-op starts.
        if (m.profile == SimulationProfile::Current) {
            for (const auto &o : m.objects)
                if (o.type == 6001 && o.id > 0 && o.id < 10000)
                    starts.insert(o.id);
            auto unseen = starts;
            for (const auto &o : m.objects)
                if (starts.count(o.id) && !unseen.erase(o.id))
                    starts.erase(o.id);
        }
        for (const auto &o : m.objects) {
            if (o.id <= 0 || o.id == 10000 || (o.type >= 6000 && o.type <= 6010))
                continue;
            auto [it, ok] = units.try_emplace(o.id);
            if (!ok)
                ambiguous.insert(o.id);
            auto &u = it->second;
            u.team = o.team;
            u.group = o.group;
            u.type = m.profile == SimulationProfile::Current ? o.type : 0;
            u.gunship = o.type == 1232;
            if (u.type == 1272 || parkedTechnical(u.type))
                u.structureHealth = 100;
            else if (armedHumvee(o.type) || o.type == 1216)
                u.structureHealth = armedHumvee(o.type) ? 100 : 200;
            else if (o.type == 1239 || o.type == 1631 || o.type == 1632)
                u.structureHealth = o.type == 1239 ? 100 : 50;
            else if (u.gunship || o.type == 1048 || demolitionTarget(o.type, m.profile == SimulationProfile::Current))
                u.structureHealth = 100;
            u.alert = o.alert == 0   ? Alert::Green
                      : o.alert == 1 ? Alert::Yellow
                      : o.alert == 2 ? Alert::Red
                                     : Alert::Unknown;
            if (((o.attributes & 0x10) && playerCount < o.removeIfLess) ||
                ((o.attributes & 0x20) && playerCount > o.removeIfMore) ||
                ((o.attributes & 0x40) && playerCount > 1))
                u.active = false;
            u.blind = (o.attributes & 1) != 0;
            u.guarding = (o.attributes & 2) != 0;
            u.indestructible = (o.attributes & (1u << 21)) != 0;
            if (o.group > 0)
                groups[o.group].push_back(o.id);
        }
        for (int id : ambiguous)
            units.erase(id);
    }
    void reserveGroup(int id) {
        if (groups.try_emplace(id).second)
            awaitingMembers.insert(id);
    }
    // Called after the event batch has passed scene validation.
    void transfer(int id, int destination) {
        auto &unit = units.at(id);
        if (unit.group == destination)
            return;
        if (unit.group > 0) {
            auto &old = groups.at(unit.group);
            old.erase(std::remove(old.begin(), old.end(), id), old.end());
        }
        awaitingMembers.erase(destination);
        groups[destination].push_back(id);
        unit.group = destination;
    }
    const Unit *find(int id) const {
        auto it = units.find(id);
        return it == units.end() ? nullptr : &it->second;
    }
    bool known(int id) const { return find(id) != nullptr; }
    bool active(int id) const {
        auto u = find(id);
        return u && u->active;
    }
    bool alive(int id) const {
        auto u = find(id);
        return u && u->active && !u->dead;
    }
    bool blind(int id) const {
        auto u = find(id);
        return u && u->blind;
    }
    bool indestructible(int id) const {
        auto u = find(id);
        return u && u->indestructible;
    }
    bool damageStructure(int id, int damage) {
        if (!alive(id) || indestructible(id) || damage <= 0)
            return false;
        auto &u = units.at(id);
        if (u.structureHealth < 0)
            return false;
        u.structureHealth = damage >= u.structureHealth ? 0 : u.structureHealth - damage;
        if (!u.structureHealth)
            kill(id);
        return true;
    }
    bool kill(int id) {
        if (!alive(id) || indestructible(id))
            return false;
        units.at(id).dead = true;
        return true;
    }
    // Event Trigger dialog, Group and SSN. Their condition numbers
    // overlap, but Lost X Units (group) is Lost X Health for a single SSN.
    bool accepts(const Record &t) const {
        if ((t[0] != 0 && t[0] != 1) || t[5] != -1 || t[6] != -1 || t[7] || t[3] <= 0)
            return false;
        if (t[1] == 2 && t[2] == 12)
            return t[4] > 0 && known(t[3]) && find(t[3])->structureHealth >= 0;
        if (t[1] == 2)
            return (t[2] == 4 || t[2] == 5) && t[4] == -1 && (t[3] == 10000 || known(t[3]));
        if (t[1] != 1 || !(validGroup(t[3]) || playerGroup(t[3])))
            return false;
        return ((t[2] == 4 || t[2] == 5 || t[2] == 9) && t[4] == -1) ||
               ((t[2] == 6 || t[2] == 12) && t[4] > 0);
    }
    bool matches(const Record &t, const Player &player) const {
        if (!accepts(t))
            return false;
        int dead = 0, total = 0;
        if ((t[1] == 2 && t[3] == 10000) || (t[1] == 1 && playerGroup(t[3]))) {
            total = 1;
            dead = !player.alive;
        } else if (t[1] == 2) {
            if (!active(t[3]))
                return false;
            if (t[2] == 12)
                return ((alive(t[3]) && find(t[3])->structureHealth >= t[4]) != bool(t[0]));
            total = 1;
            dead = !alive(t[3]);
        } else {
            for (int id : groups.at(t[3])) {
                if (!active(id))
                    return false;
                ++total;
                dead += !alive(id);
            }
        }
        if (!total) {
            // Retail counts a roster emptied by transfer as Dead.
            // A group that has never existed only satisfies Not Alive.
            if (awaitingMembers.count(t[3]))
                return t[2] == 5 && t[0];
            if (t[2] != 4 && t[2] != 5)
                return false;
        }
        bool yes = t[2] == 4    ? dead == total
                   : t[2] == 5  ? dead < total
                   : t[2] == 12 ? total - dead >= t[4]
                   : t[2] == 9  ? dead == 0
                                : dead >= t[4];
        return yes != bool(t[0]);
    }
    // Values from MED's Event Action dialog. The BMS stores the AI
    // subtype in word 2, not word 6 as in the text MIS.
    bool supports(const Record &a) const {
        if (!a[0] && (a[1] == 21 || a[1] == 3) && a[2] == 42)
            return a[3] > 0 && (a[1] == 3 ? validGroup(a[3]) : known(a[3])) && a[4] >= 0 &&
                   a[5] >= a[4] && a[5] <= 600 && a[6] == -1 && !a[7];
        if (a[0] || a[5] != -1 || a[6] != -1 || a[7] || a[3] <= 0)
            return false;
        // MED pairs priority (even) and exclusive (odd) orders.
        // 42/43 address one actor, 44/45 a group, 46/47 one actor
        // from a group. Reject scenery and unimplemented vehicle targets.
        if (a[1] >= 42 && a[1] <= 47) {
            if (a[2] || a[4] <= 0)
                return false;
            auto actor = [&](int id) {
                auto u = find(id);
                return u && u->type && !actorModel(u->type).empty();
            };
            auto roster = [&](int group) {
                auto it = groups.find(group);
                return it != groups.end() && !it->second.empty() &&
                       std::all_of(it->second.begin(), it->second.end(), actor);
            };
            if (!(a[1] >= 46 ? roster(a[3]) : actor(a[3])))
                return false;
            if (a[1] == 44 || a[1] == 45)
                return playerGroup(a[4]) || roster(a[4]);
            // TS06 event 52 targets marker 1. Retail retains the exclusive
            // order without acquiring the player (10000) or a fallback.
            if (a[1] == 47 && starts.count(a[4]))
                return true;
            auto target = find(a[4]);
            // BH04 assigns a protected barrel to Blue before the ambush.
            if (a[1] == 43 && target && target->type == 4300 && target->indestructible)
                return true;
            return a[4] == 10000 || actor(a[4]) || (target && armedHumvee(target->type));
        }
        // MED 48 and 49 address two groups. A source needs real AI
        // members. The destination may be Blue Players alone (BH06),
        // and BH11 event 34 clears an exclusive order with group zero.
        if (a[1] == 48 || a[1] == 49)
            return !a[2] && validGroup(a[3]) &&
                   ((a[1] == 49 && !a[4]) || playerGroup(a[4]) || validGroup(a[4]));
        bool group = a[1] == 2 || a[1] == 3 || a[1] == 4 || a[1] == 16;
        if (group ? !validGroup(a[3]) : !known(a[3]))
            return false;
        if (a[1] == 2 || a[1] == 4 || a[1] == 20 || a[1] == 22)
            return !a[2] && a[4] == -1;
        if (a[1] == 16 || a[1] == 24)
            return !a[2] && a[4] >= 0 && a[4] <= 2;
        if (a[1] != 3 && a[1] != 21)
            return false;
        // MED 2.06b labels field 21 Coward. Only the noncombatant
        // response has been tested. Keep armed enemy orders pending.
        if (a[1] == 3 && a[2] == 21) {
            const auto &members = groups.at(a[3]);
            return (a[4] == 0 || a[4] == 1) && !members.empty() &&
                   std::all_of(members.begin(), members.end(), [&](int id) {
                       const auto &u = units.at(id);
                       return !u.team && u.type != 1550 && !actorModel(u.type).empty();
                   });
        }
        // BH04 group 6 addresses the AH-6 at route 4 point 11.
        // Only accept a group order when every recipient has these guns.
        if (a[1] == 3 && (a[2] == 45 || a[2] == 46)) {
            const auto &members = groups.at(a[3]);
            if (!members.empty() && std::all_of(members.begin(), members.end(),
                                                [&](int id) { return find(id)->type == 1232; }))
                return a[2] == 45 ? (a[4] == 0 || a[4] == 1) : (a[4] >= -90 && a[4] <= 90);
        }
        // MED 2.06b Accuracy and Attack Distance. TS08 uses 0%,
        // TS10 sets a zero range, TS03 event 9 sets 450 metres.
        // TS04 groups include two bridge sections. The flag is separate
        // from automatic fire: both values allowed hits in the range.
        if (a[1] == 3 && a[2] == 45 && (a[4] == 0 || a[4] == 1)) {
            bool shooter = false;
            for (int id : groups.at(a[3])) {
                int type = find(id)->type;
                if (type == 6305)
                    shooter = true;
                else if (type != 6274 && type != 6275)
                    return false;
            }
            return shooter;
        }
        // Both riflemen fired in the range probe, with and without
        // the fire flag. Keep it separate from automatic acquisition.
        if (a[1] == 21 && a[2] == 45 && find(a[3])->type == 1697)
            return a[4] == 0 || a[4] == 1;
        if (a[1] == 21 && find(a[3])->gunship) {
            if (a[2] == 45)
                return a[4] == 0 || a[4] == 1;
            if (a[2] == 46)
                return a[4] >= -90 && a[4] <= 90;
            if (a[2] == 28)
                return a[4] == 4;
        }
        if (a[2] == 44)
            return a[4] == 0 || a[4] == 10000 || known(a[4]);
        if (a[2] == 8)
            return a[4] >= 0 && a[4] <= 100;
        if (a[2] == 41)
            return a[4] >= 0 && a[4] <= 450;
        if (a[2] == 5 || a[2] == 6 || a[2] == 22)
            return a[4] == -1;
        return (a[2] == 2 || a[2] == 15 || a[2] == 43) && (a[4] == 0 || a[4] == 1);
    }
    bool apply(const Record &a) {
        if (!supports(a))
            return false;
        auto change = [&](int id) {
            auto &u = units.at(id);
            if (a[1] == 2 || a[1] == 20) {
                // MED Kill is an explicit removal by death, including the
                // protected gunners of destroyed Humvees (BH19 36 and 37).
                if (u.active)
                    u.dead = true;
            } else if (a[1] == 4 || a[1] == 22)
                u.active = false;
            else if (a[1] == 16 || a[1] == 24)
                u.team = a[4];
            else if (a[1] == 42 || a[1] == 43 || a[1] == 46 || a[1] == 47) {
                u.target = a[4];
                u.directOrder = true;
                u.targetGroup = 0;
                u.exclusive = a[1] == 43 || a[1] == 47;
            } else if (a[1] == 44 || a[1] == 45 || a[1] == 48 || a[1] == 49) {
                if (u.directOrder || a[1] < 48)
                    u.target = 0;
                u.directOrder = false;
                u.targetGroup = a[4];
                u.exclusive = (a[1] == 45 || a[1] == 49) && a[4] != 0;
            } else if (a[2] == 2)
                u.guarding = a[4];
            else if (a[2] == 21)
                u.coward = a[4] != 0;
            else if (a[2] == 45)
                u.firing = (u.gunship || u.type == 6305 || u.type == 1697) && a[4];
            else if (a[2] == 46)
                u.firingAngle = a[4];
            else if (a[2] == 28) {
                u.land = true;
                u.firing = false;
            } else if (a[2] == 44) {
                if (u.directOrder)
                    u.directOrder = u.exclusive = false;
                u.target = a[4];
            } else if (a[2] == 8)
                u.accuracy = a[4];
            else if (a[2] == 42) {
                // Stable per-SSN draw for a range, exact for fixed orders.
                auto span = uint32_t(a[5] - a[4] + 1);
                u.attackDistance = a[4] + int((uint32_t(id) * 2654435761u) % span);
            } else if (a[2] == 41)
                u.attackDistance = a[4];
            else if (a[2] == 15)
                u.blind = a[4];
            else if (a[2] == 43)
                u.indestructible = a[4];
            else
                u.alert = a[2] == 5 ? Alert::Red : a[2] == 6 ? Alert::Green : Alert::Yellow;
        };
        if (a[1] < 5 || a[1] == 16 || (a[1] >= 46 && a[1] <= 49)) {
            for (int id : groups.at(a[3]))
                change(id);
        } else
            change(a[3]);
        return true;
    }

  private:
    std::map<int, Unit> units;
    std::map<int, std::vector<int>> groups;
    std::set<int> ambiguous, awaitingMembers, starts;
    bool validGroup(int id) const {
        auto it = groups.find(id);
        if (it == groups.end())
            return false;
        for (int ssn : it->second)
            if (!known(ssn))
                return false;
        return true;
    }
    // The sample uses 1 for Blue Players. Several SP maps explicitly
    // place the squad in group 1 instead. Preserve those real SSNs.
    bool playerGroup(int id) const { return id == 1 && (!groups.count(1) || awaitingMembers.count(1)); }
};
} // namespace bhd
