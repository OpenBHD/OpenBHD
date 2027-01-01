#pragma once
#include "coop.hpp"
#include "replay_combat.hpp"
#include "valiant_route.hpp"
#include <iostream>
#include <thread>

namespace bhd::qa {
class ValiantPeer {
    struct Leg {
        valiant::Point target;
        int wait;
        double radius, range;
        int reload;
        bool high;
    };
    std::vector<Leg> course;
    size_t next = 0;
    int frames = 0, idle = 0;

  public:
    ValiantPeer() {
        double range = 160;
        int reload = 5;
        bool high = false;
        auto walk = [&](const auto &path, double radius = .8) {
            for (auto target : path)
                course.push_back({target, 0, radius, range, reload, high});
        };
        auto defend = [&](int ticks) {
            course.push_back({{}, ticks, 0, range, reload, high});
        };
        walk(valiant::intersection);
        defend(30);
        walk(valiant::firstRescue);
        // Cover the first building before committing the squad to the pickup.
        course[course.size() - 2] = {{}, 200, 0, range, reload, high};
        defend(160);
        walk(valiant::approach);
        defend(62);
        walk(valiant::entrance);
        walk(valiant::lowerStairs, .32);
        walk(valiant::upperStairs, .32);
        defend(160);
        walk(valiant::descent, .32);
        walk(valiant::ammunition);
        walk(valiant::crossing);
        defend(8);
        walk(valiant::thirdRescue);
        defend(50);
        walk(valiant::corner);
        reload = 11;
        walk(valiant::cover);
        high = true;
        walk(valiant::rooftops);
        range = 25;
        walk(valiant::house);
        range = 40;
        defend(120);
        walk(valiant::resupply);
        range = 160;
        walk(valiant::counterattack);
        walk(valiant::street);
        walk(valiant::extraction);
        defend(80);
    }

    coop::Input controls(coop::Match &game, const Terrain &terrain) {
        const auto &s = game.players[game.local];
        const auto &p = s.player;
        while (next < course.size()) {
            auto [target, wait, radius, range, reload, high] = course[next];
            auto [x, y] = target;
            if (wait ? frames >= wait : std::hypot(p.x - x, p.y - y) < radius) {
                ++next;
                frames = idle = 0;
                continue;
            }
            ++frames;
            if (!wait && idle && idle % 10 == 0)
                game.actions |= 1u << int(Action::Jump);
            double yaw = std::atan2(x - p.x, y - p.y) * 57.2957795;
            auto aim = combatFrame(s, game.map.actorStart, yaw, !wait, true, range, &terrain, high);
            coop::Input c;
            c.f = aim.forward;
            c.s = aim.right;
            c.heading = aim.heading;
            c.pitch = aim.held ? aim.pitch : 0;
            c.held = aim.held;
            c.sight = aim.sight;
            c.pressed = aim.held && !s.rifle.cooldown;
            if (!s.rifle.magazine || (!c.held && s.rifle.magazine < reload))
                game.actions |= 1u << int(Action::Reload);
            return c;
        }
        return {};
    }

    void moved(const Player &p, const Player &before) {
        idle = std::hypot(p.x - before.x, p.y - before.y) < .025 ? idle + 1 : 0;
    }
};

inline void valiantFinish(coop::Match &game, const Terrain &terrain) {
    using coop::require;
    require(game.generatedStarts && game.map.code == "BH17", "Install Campaign Co-op BH17");
    ValiantPeer controller;
    auto &me = game.players[game.local];
    const auto &events = me.scene.missionEvents();
    while (game.tick < 4000 && !me.ended()) {
        auto before = me.player;
        auto input = controller.controls(game, terrain);
        bool fired = false;
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        double dt = .1;
        while (!game.update(terrain, dt, input, fired)) {
            require(std::chrono::steady_clock::now() < limit, "BH17 peer timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::microseconds(150));
        }
        controller.moved(me.player, before);
        require(me.player.alive, "Lost a player in BH17");
    }
    require(events.result == EventRuntime::Result::BlueWin, "BH17 extraction failed");
    for (int id : {18, 54, 86, 89, 96, 105, 106, 113, 114, 115, 117, 118, 119})
        require(events.triggered.at(id), "Missing BH17 event");
    require(events.variables.at(99) == 4, "Missing rescue");
    for (int i = 0; i < 5; ++i)
        require(events.completed[i] && !events.failed[i], "Missing BH17 objective");
    std::cout << "valiant " << game.count << " pickup " << game.tick;
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &p = game.players[i].player;
        require(p.alive && std::hypot(p.x - 460, p.y + 2226) < 4, "Player missed extraction");
        std::cout << ' ' << p.health << ',' << std::lround(p.x * 100) << ',' << std::lround(p.y * 100)
                  << ',' << std::lround(p.z * 100) << ',' << game.players[i].rifle.ammoText();
    }
    std::cout << " events";
    for (size_t i = 0; i < events.triggered.size(); ++i)
        if (events.triggered[i])
            std::cout << ' ' << i;
    std::cout << std::endl;
}
} // namespace bhd::qa
