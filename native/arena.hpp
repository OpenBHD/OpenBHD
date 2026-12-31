#pragma once
#include "coop_wire.hpp"
#include "session.hpp"

namespace bhd::coop {
// The server selects all rules in the hello packet. Peers only submit controls.
// All simulation timers advance in host frame time, including respawns.
struct Arena {
    unsigned mode = 0, fragLimit = 10, minutes = 15, winner = 0;
    std::array<int, maxPlayers> frags{}, deaths{};
    std::array<double, maxPlayers> respawn{};
    unsigned slots = 0;
    double remaining = 0;
    bool finished = false;
    std::string name;
    std::array<std::vector<Object>, 2> bases;

    Mission loadMap(const std::filesystem::path &root, uint32_t &fingerprint) {
        for (auto &c : name)
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        const std::string prefix = mode == 2 ? "tdm" : "dm";
        require(name.size() >= 6 && name.size() <= 8 && name.rfind(prefix, 0) == 0 &&
                name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos,
                "Invalid arena name for this game mode");
        auto raw = member(root / (name[prefix.size()] == 'r' ? "EXP1.PFF" : "localres.pff"),
                          name + ".bms");
        require(raw.size() > 139 && raw[139] == (mode == 2 ? 32 : 2), "Incorrect BMS mode");
        for (auto b : raw) fingerprint = (fingerprint ^ b) * 16777619u;
        Mission map = parse(raw, name, MapMode::Arena);
        for (const auto &o : map.objects) {
            if (mode == 1 && o.type == 6002) bases[0].push_back(o);
            if (mode == 2 && (o.type == 6003 || o.type == 6004))
                bases[o.type - 6003].push_back(o);
        }
        require(bases[0].size() >= 4 && (mode != 2 || bases[1].size() >= 2),
                "Too few authored arena spawn markers");
        return map;
    }

    bool enabled() const { return mode != 0; }
    unsigned team(unsigned i) const { return mode == 2 ? 1 + i % 2 : 0; }
    unsigned side(unsigned i) const { return team(i) ? team(i) : i + 1; }

    void configure(Mission &m, unsigned count) {
        require(m.code == "BH00" || m.code == name, "Invalid deathmatch map");
        require(count >= 2 && count <= maxPlayers, "Invalid arena roster");
        require(mode == 1 || (mode == 2 && count >= 4 && count % 2 == 0),
                "Team deathmatch requires two equal teams of at least two");
        slots = count;
        require(fragLimit >= 1 && fragLimit <= 100 && minutes >= 1 && minutes <= 120,
                "Invalid deathmatch round settings");
        remaining = 60 * minutes;
        if (name.empty()) m.title = mode == 1 ? "Deathmatch" : "Team Deathmatch";
        m.events.clear();
        m.areas.clear();
        m.script.clear();
        m.objects.resize(m.actorStart);
        m.satchels = false;
        m.primary = "WPN_CAR15AUTO";
    }

    Object start(const Terrain &t, unsigned i) const {
        if (!name.empty()) {
            const auto &pool = bases[mode == 1 ? 0 : i % 2];
            // Keep each slot on its own sequence of authored start points.
            unsigned lane = mode == 1 ? i : i / 2;
            unsigned step = mode == 1 ? 4 : 2;
            if (slots > 4) step = mode == 1 ? slots : slots / 2;
            // Smaller maps share a marker among several slots. Separate
            // these ranks in a 3 by 3 formation and preserve raised decks.
            unsigned rank = lane / pool.size();
            lane %= pool.size();
            size_t routes = std::max<size_t>(1, pool.size() / step);
            auto marker = pool[lane + step * (deaths[i] % routes)];
            if (rank) {
                static constexpr int dx[] = {0, -1, 1, 0, 0, -1, 1, -1, 1};
                static constexpr int dy[] = {0, 0, 0, -1, 1, -1, -1, 1, 1};
                require(rank < std::size(dx), "Insufficient arena spawn space");
                marker.x += 1.5 * dx[rank];
                marker.y += 1.5 * dy[rank];
            }
            marker.z = std::max(marker.z, t.height(marker.x, marker.y));
            return marker;
        }
        Object marker;
        marker.x = i % 2 ? 1259 : 1248;
        marker.y = 162 + 5 * (i / 2);
        marker.z = t.height(marker.x, marker.y);
        marker.heading = i % 2 ? 270 : 90;
        return marker;
    }

    void spawn(Session &s, const Terrain &t, unsigned i) {
        s.player = Player(start(t, i));
        s.rifle = Rifle("WPN_CAR15AUTO");
        s.stowed.reset();
        s.pitch = s.passengerPitch = 0;
        s.scene.nightVision = false;
        respawn[i] = 0;
    }

    void advance(std::array<Session, maxPlayers> &players, unsigned count, const Terrain &t, double dt) {
        remaining = std::max(0., remaining - dt);
        for (unsigned i = 0; i < count; ++i) {
            if (players[i].player.alive) continue;
            respawn[i] -= dt;
            if (respawn[i] > 0) continue;
            players[i].scene.respawn(i);
            spawn(players[i], t, i);
        }
    }

    void score(unsigned count) {
        int totals[maxPlayers + 1]{};
        for (unsigned i = 0; i < count; ++i) totals[side(i)] += frags[i];
        int best = -1;
        unsigned leader = 0;
        for (unsigned i = 1; i <= (mode == 2 ? 2u : count); ++i) {
            if (totals[i] > best) {
                best = totals[i];
                leader = i;
            } else if (totals[i] == best) leader = 0;
        }
        if (best >= int(fragLimit) || remaining <= 0) {
            finished = true;
            winner = leader;
        }
    }
};
} // namespace bhd::coop
