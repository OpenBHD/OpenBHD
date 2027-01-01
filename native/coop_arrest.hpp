#pragma once
#include "arrest_route.hpp"
#include "coop.hpp"
#include "replay_combat.hpp"
#include <iostream>
#include <thread>

namespace bhd::qa {
class ArrestPeer {
    enum class Order { Walk, Wait, Plant, Detonate };
    struct Step {
        arrest::Leg target;
        Order order;
    };
    std::vector<Step> course;
    size_t next = 0, ridge = 0, turn = 0;
    int frames = 0, idle = 0;
    bool restore = false;

  public:
    ArrestPeer(unsigned slot, unsigned count) {
        auto walk = [&](const auto &path) {
            for (auto leg : path)
                course.push_back({leg, Order::Walk});
        };
        course.push_back({{0, 12, 0}, Order::Wait});
        walk(arrest::ridge);
        // Guests land on the other side of the helicopter.
        if (slot)
            course[1].target = {62, -910, 0};
        walk(arrest::compound);
        walk(arrest::village);
        if (slot)
            course.back().target = {174, -640, 40};
        // Stagger the departure from the compound.
        course.push_back({{0, slot ? 745. + slot * 12 : 700., 40}, Order::Wait});
        walk(arrest::wreck);
        if (!slot)
            course.push_back({{0, 90, -8}, Order::Plant});
        walk(arrest::retreat);
        if (!slot)
            course.push_back({{}, Order::Detonate});
        course.push_back({{0, 60, 40}, Order::Wait});
        turn = course.size();
        walk(arrest::south);
        if (slot)
            course[course.size() - 2].target.x = 294;
        course.push_back({{0, 45, 65}, Order::Wait});
        ridge = course.size();
        course.push_back({{0, 90, 45}, Order::Wait});
        walk(arrest::bank);
        double cover = slot == 0 ? 230 : slot == 1 ? 80 : 90;
        course.push_back({{0, cover, 35}, Order::Wait});
        walk(arrest::deck);
        if (!slot)
            course.push_back({{0, 90, -8}, Order::Plant});
        auto crossing = course.size();
        walk(arrest::pickup);
        if (!slot && count == 2)
            course[crossing + 2].target.x = 409.8;
        // Spread out to cover the landing zone.
        constexpr arrest::Leg coverPoints[] = {{448, -827, 55}, {444, -825, 55},
                                               {446, -829, 55}, {449, -825, 55}};
        course.back().target = coverPoints[slot];
        course.push_back({{0, 110, 60}, Order::Wait});
        if (!slot)
            course.push_back({{}, Order::Detonate});
        course.push_back({{0, 510, 160}, Order::Wait});
    }
    coop::Input controls(coop::Match &game, const Terrain &terrain) {
        coop::Input c;
        auto action = [&](Action a) { game.actions |= 1u << int(a); };
        const auto &s = game.players[game.local];
        const auto &p = s.player;
        if (p.carrier) {
            if (game.tick % 5 == 0)
                action(Action::Board);
            return c;
        }
        if (restore) {
            action(Action::Primary);
            restore = false;
        }
        while (next < course.size()) {
            auto [target, order] = course[next];
            auto [x, y, range] = target;
            if (next == turn && !game.local && game.count > 2 && game.tick >= 4000) {
                x = 287;
                y = -706;
            }
            if (order == Order::Plant || order == Order::Detonate) {
                action(order == Order::Plant ? Action::Charge : Action::Detonator);
                action(Action::Use);
                c.heading = y;
                c.pitch = range;
                restore = true;
                ++next;
                return c;
            }
            bool walk = order == Order::Walk;
            if (walk ? std::hypot(x - p.x, y - p.y) < .8 : frames >= y) {
                ++next;
                frames = idle = 0;
                continue;
            }
            // Steer around tree 653 on the descent to the wreck.
            if (x == 279 && p.x > 263 && p.x < 266 && frames > 80)
                y = -650;
            if (walk && idle && idle % 10 == 0)
                action(Action::Jump);
            ++frames;
            double yaw = std::atan2(x - p.x, y - p.y) * 57.2957795;
            auto aim = combatFrame(s, game.map.actorStart, yaw, walk, true, range,
                                   next >= ridge ? &terrain : nullptr);
            c.f = aim.forward;
            c.s = aim.right;
            c.heading = aim.heading;
            c.pitch = aim.held ? aim.pitch : 0;
            c.held = aim.held;
            c.sight = aim.sight;
            c.pressed = aim.held && !s.rifle.cooldown;
            if (!s.rifle.magazine || (!c.held && s.rifle.magazine < 5))
                action(Action::Reload);
            return c;
        }
        return c;
    }
    void moved(const Player &p, const Player &before) {
        idle = std::hypot(p.x - before.x, p.y - before.y) < .025 ? idle + 1 : 0;
    }
};

inline void arrestRescue(coop::Match &game, const Terrain &terrain) {
    using coop::require;
    require(game.map.code == "TS04" && game.generatedStarts, "Install Campaign Co-op TS04");
    ArrestPeer controller(game.local, game.count);
    auto &me = game.players[game.local];
    const auto &events = me.scene.missionEvents();
    auto step = [&] {
        auto before = me.player;
        auto input = controller.controls(game, terrain);
        bool fired = false;
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        double dt = .1;
        while (!game.update(terrain, dt, input, fired)) {
            require(std::chrono::steady_clock::now() < limit, "TS04 rescue timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::microseconds(150));
        }
        controller.moved(me.player, before);
        require(me.player.alive, "Lost a player during TS04");
    };
    while (game.tick < 4080) {
        require(!me.ended(), "TS04 ended before the rescue");
        step();
    }
    for (int id : {1, 31, 64, 46, 0, 43, 9, 38})
        require(events.triggered.at(id), "Missing rescue event");
    for (int i : {0, 1, 2, 6})
        require(events.completed[i] && !events.failed[i], "Missing rescue objective");
    require(events.life.alive(1101) && !me.scene.health(2209), "Invalid rescue outcome");
    std::cout << "rescue " << game.count << ' ' << game.tick;
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &p = game.players[i].player;
        require(p.alive && !p.carrier && p.x > 260 && p.y < -660, "Player missed the wreck");
        std::cout << ' ' << p.health << ',' << std::lround(p.x * 100) << ',' << std::lround(p.y * 100);
    }
    while (game.tick < 6100 && !me.ended())
        step();
    require(events.result == EventRuntime::Result::BlueWin, "TS04 extraction failed");
    require(events.life.alive(1101) && !me.scene.health(1429), "Invalid bridge outcome");
    for (int id : {8, 10, 12, 15, 23})
        require(events.triggered.at(id), "Missing pickup event");
    for (int i = 0; i < 7; ++i)
        require(events.completed[i] && !events.failed[i], "Missing TS04 objective");
    std::cout << " pickup " << game.tick;
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &p = game.players[i].player;
        require(p.alive && !p.carrier && std::hypot(p.x - 455., p.y + 833.) < 16,
                "Player missed extraction");
        std::cout << ' ' << p.health << ',' << std::lround(p.x * 100) << ',' << std::lround(p.y * 100);
    }
    std::cout << " ammo";
    for (unsigned i = 0; i < game.count; ++i)
        std::cout << ' ' << game.players[i].rifle.ammoText();
    std::cout << " events";
    for (size_t i = 0; i < events.triggered.size(); ++i)
        if (events.triggered[i])
            std::cout << ' ' << i;
    std::cout << std::endl;
}
} // namespace bhd::qa
