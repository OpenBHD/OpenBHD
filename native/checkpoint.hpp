#pragma once
#include "session.hpp"
#include "rockets.hpp"
#include <cstring>
#include <functional>

namespace bhd {
namespace checkpoint {
inline void require(bool ok, const char *message = "Invalid checkpoint input") {
    if (!ok)
        throw std::runtime_error(message);
}

// Explicit little-endian fields keep the format independent of struct padding.
inline void append(std::string &out, uint64_t bits) {
    for (int i = 0; i < 8; ++i)
        out.push_back(char(bits >> (8 * i)));
}
inline void number(std::string &out, double value) {
    uint64_t bits;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    append(out, bits);
}
struct Reader {
    std::string_view data;
    unsigned byte() {
        require(!data.empty());
        auto b = static_cast<unsigned char>(data.front());
        data.remove_prefix(1);
        return b;
    }
    uint64_t integer() {
        uint64_t bits = 0;
        for (int i = 0; i < 8; ++i)
            bits |= uint64_t(byte()) << (8 * i);
        return bits;
    }
    double real() {
        auto bits = integer();
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        require(std::isfinite(value));
        return value;
    }
    Control next() {
        unsigned a = byte(), axes = byte(), flags = byte();
        require(a <= unsigned(Action::View) && axes < 81 && flags < 8);
        Control c{Action(a), real(), real(), real(), int(axes % 3) - 1, int(axes / 3 % 3) - 1,
                  int(axes / 9 % 3) - 1, int(axes / 27) - 1, bool(flags & 1), bool(flags & 2), bool(flags & 4)};
        require(std::abs(c.heading) <= 36000 && std::abs(c.pitch) <= 45 && c.dt >= 0 && c.dt <= .1);
        require(c.action == Action::Frame || c.dt == 0);
        return c;
    }
};
struct Journal {
    static constexpr size_t stride = 27, limit = 2000000;
    std::string records;
    bool overflow = false;
    void record(const Control &c) {
        if (records.size() >= limit * stride) {
            overflow = true;
            return;
        }
        records.push_back(char(c.action));
        records.push_back(char(40 + c.forward + 3*c.right + 9*c.turn + 27*c.lean));
        records.push_back(char(c.held + 2*c.pressed + 4*c.sight));
        number(records, c.heading);
        number(records, c.pitch);
        number(records, c.dt);
    }
};
struct Digest {
    uint64_t value = 14695981039346656037ull;
    void add(uint64_t n) { value = (value ^ n) * 1099511628211ull; }
    void position(double x) { add(std::llround(x * 1000)); }
    void weapon(const Rifle &gun) {
        for (char ch : gun.profile.primary)
            add(ch);
        add(gun.magazine); add(gun.reserve); add(gun.pending);
        position(gun.cooldown); position(gun.reload); position(gun.kick); position(gun.aim);
    }
};
inline uint64_t missionDigest(const std::filesystem::path &root, const Mission &map) {
    bool ts = map.code.substr(0, 2) == "TS";
    auto stem = (ts ? "tsbhd_" : "spbhd_") + map.code.substr(2);
    Digest d;
    for (auto b : member(root / (ts ? "EXP1.PFF" : "localres.pff"), stem + ".bms"))
        d.add(b);
    for (unsigned char b : map.script)
        d.add(b);
    return d.value;
}
inline uint64_t stateDigest(const Session &s) {
    Digest d;
    const auto &p = s.player;
    d.position(p.x); d.position(p.y); d.position(p.z); d.position(p.heading); d.position(s.pitch);
    d.position(p.eyeHeight()); d.position(p.breath);
    d.add(p.health); d.add(p.carrier); d.add(p.usingGun); d.add(unsigned(p.posture));
    d.weapon(s.rifle);
    if (s.stowed)
        d.weapon(*s.stowed);
    d.add(s.scene.nightVision); d.add(unsigned(s.scene.slot())); d.add(s.scene.charges());
    const auto &events = s.scene.missionEvents();
    d.add(events.fired); d.add(unsigned(events.result));
    for (auto b : events.triggered)
        d.add(b);
    for (const auto &entry : events.variables) {
        d.add(entry.first); d.add(entry.second);
    }
    for (size_t i = 0; i < events.completed.size(); ++i)
        d.add(events.completed[i] + 2*events.failed[i] + 4*events.visible[i] + 8*events.lossVisible[i]);
    for (const auto &o : s.scene.positions()) {
        d.add(o.id); d.position(o.x); d.position(o.y); d.position(o.z); d.position(o.heading);
        if (auto unit = events.life.find(o.id)) {
            if (events.rosterRevision)
                d.add(unit->group);
            d.add(unit->active); d.add(unit->dead); d.add(unit->target);
            d.add(s.scene.health(o.id));
        }
    }
    return d.value;
}
inline std::string save(const Session &s, const Journal &history, const Mission &map,
                        const std::filesystem::path &root) {
    require(!s.ended(), "Mission has ended");
    require(!history.overflow, "Mission exceeds the quicksave length limit");
    Journal last;
    last.record(s.input(Action::View));
    std::string out = map.code;
    append(out, missionDigest(root, map));
    append(out, stateDigest(s));
    return out + history.records + last.records;
}
inline std::string mission(std::string_view payload) {
    require(payload.size() >= 20 + Journal::stride && (payload.size() - 20) % Journal::stride == 0 &&
            (payload.size() - 20) / Journal::stride <= Journal::limit + 1, "Invalid checkpoint size");
    return std::string(payload.substr(0, 4));
}
// Reject malformed journals before loading a scene or spending time replaying a long prefix.
inline void validateControls(Reader in) {
    while (!in.data.empty()) {
        auto c = in.next();
        require((c.action == Action::View) == in.data.empty(), "Invalid final view record");
    }
}
using Observer = std::function<void(const Session &, const Control &, SimulationProfile)>;
inline Session restore(std::string_view payload, Journal &history, const std::filesystem::path &root,
                       const Mission &map, const Terrain &terrain, bool enhanced,
                       const Observer &observe = {}) {
    require(mission(payload) == map.code, "Wrong mission for checkpoint");
    Reader in{payload.substr(4)};
    require(in.integer() == missionDigest(root, map), "Mission files have changed");
    auto expected = in.integer();
    validateControls(in);
    Session next;
    auto replay = [&](Mission rules, bool legacy = true) {
        Reader records = in;
        rules.legacyAllyProtection |= legacy;
        next.begin(root, rules, terrain, enhanced);
        while (!records.data.empty()) {
            auto c = records.next();
            next.apply(terrain, c);
            if (observe)
                observe(next, c, rules.profile);
            if (next.ended())
                return false;
        }
        return stateDigest(next) == expected;
    };
    auto priorClock = [&] {
        if (!map.batchedStartup || std::none_of(map.events.begin(), map.events.end(),
                [](const Event &e) { return e.triggers.empty() && e.delay > 0; }))
            return false;
        Mission prior = map;
        prior.legacyPatrolBoats = true;
        prior.batchedStartup = false;
        return replay(prior);
    };
    auto priorPaths = [&] {
        if (!map.vehiclePathRules() || std::none_of(map.objects.begin(), map.objects.end(), [](const Object &o) {
                return o.vehiclePoint >= 0 || (!o.route && dispatchJeep(o.type));
            }))
            return false;
        Mission prior = map;
        prior.legacyVehiclePaths = true;
        prior.legacyPatrolBoats = true;
        prior.batchedStartup = false;
        return replay(prior);
    };
    auto priorPatrolBoats = [&] {
        if (!map.patrolBoatRules() || std::none_of(map.objects.begin(), map.objects.end(),
                                                  [](const Object &o) { return o.type == 6330; }))
            return false;
        Mission prior = map;
        prior.legacyPatrolBoats = true;
        return replay(prior);
    };
    auto priorBoats = [&] {
        if (std::none_of(map.objects.begin(), map.objects.end(), [](const Object &o) {
                return o.type == 6252 || o.type == 6283;
            }))
            return false;
        Mission prior = map;
        prior.profile = SimulationProfile::Squad;
        return replay(prior);
    };
    auto priorSquad = [&] {
        if (std::none_of(map.objects.begin(), map.objects.end(), squadRunner))
            return false;
        Mission prior = map;
        prior.profile = SimulationProfile::Groups;
        return replay(prior);
    };
    auto priorGroups = [&] {
        if (!next.scene.missionEvents().hasTransfers)
            return false;
        Mission prior = map;
        prior.profile = SimulationProfile::Approach;
        return replay(prior);
    };
    auto priorApproach = [&] {
        if (map.code != "BH13")
            return false;
        Mission prior = map;
        prior.profile = SimulationProfile::Recipients;
        return replay(prior);
    };
    auto priorRecipients = [&] {
        if (!next.scene.missionEvents().hasVacantOrders)
            return false;
        Mission prior = map;
        prior.profile = SimulationProfile::Launcher;
        return replay(prior);
    };
    auto priorLauncher = [&] {
        if (std::none_of(map.objects.begin(), map.objects.end(),
                         [](const Object &o) { return o.type == Rockets::soldier; }))
            return false;
        Mission prior = map;
        prior.profile = SimulationProfile::Acquisition;
        return replay(prior);
    };
    auto originalConvoy = [&] {
        if (map.code != "BH01") {
            bool humvee = false, rpg = false;
            for (const auto &o : map.objects) {
                humvee |= o.type == 1226 && o.group > 0;
                rpg |= o.type == Rockets::soldier;
            }
            if (!humvee || !rpg)
                return false;
        }
        Mission prior = map;
        prior.profile = SimulationProfile::Road;
        if (replay(prior))
            return true;
        if (map.code != "BH01")
            return false;
        prior.profile = SimulationProfile::Departure;
        if (replay(prior))
            return true;
        prior.profile = SimulationProfile::Patrol;
        return replay(prior);
    };
    auto priorAllyProtection = [&] {
        if (map.legacyAllyProtection || std::none_of(map.objects.begin(), map.objects.end(),
                [](const Object &o) { return o.team == 1; }))
            return false;
        return replay(map);
    };
    auto priorDamage = [&] {
        if (!map.retailDamage() || map.actorStart >= map.objects.size())
            return false;
        Mission prior = map;
        prior.legacyDamage = true;
        return replay(prior, false);
    };
    if (!replay(map, false) && !priorDamage() && !priorAllyProtection() &&
        !priorPatrolBoats() && !priorClock() &&
        !priorPaths() && !priorBoats() && !priorSquad() &&
        !priorGroups() && !priorApproach() && !priorRecipients() && !priorLauncher() && !originalConvoy()) {
        // Retry each earlier profile at most once, with the same validated
        // input records. Only a full state match can replace the live scene.
        Mission prior = map;
        prior.profile = SimulationProfile::Campaign;
        if (!replay(prior)) {
            prior.profile = SimulationProfile::Slots;
            std::array<bool, 125> repeated{};
            for (const auto &o : prior.objects)
                if (o.repeatedTail && o.route > 0 && o.route < 125)
                    repeated[o.route] = true;
            for (auto &o : prior.objects)
                if (o.type == 6005 && o.route > 0 && o.route < 125 && repeated[o.route]) {
                    o.nextMarker = -1;
                    o.repeatedTail = false;
                }
            require(replay(prior), "Checkpoint diverged from saved mission state");
        }
    }
    history.records.assign(payload.substr(20, payload.size() - 20 - Journal::stride));
    history.overflow = false;
    // A held button from the old session must never fire on load.
    next.rifle.held = next.rifle.pressed = next.rifle.sight = false;
    return next;
}
} // namespace checkpoint
} // namespace bhd
