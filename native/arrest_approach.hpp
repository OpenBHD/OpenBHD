#pragma once
#include "replay_combat.hpp"
#include "arrest_route.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Unmodified TS04. The route supplies steering targets, engagement
// distances and waits. Only Session input changes the simulation.
inline void arrestApproach(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session game;
    game.begin(root, m, t, false);
    const auto &p = game.player;
    const auto &e = game.scene.missionEvents();
    int tick = 0;
    while (p.carrier && tick < 2100) {
        game.apply(t, game.input(Action::Frame, .1));
        if (++tick % 5 == 0)
            game.apply(t, game.input(Action::Board));
    }
    assert(e.triggered[1] && !p.carrier && game.scene.charges() == 2);
    bool checkTerrain = false;
    auto advance = [&](double heading, bool walk, double range) {
        auto frame = combatFrame(game, m.actorStart, heading, walk, true, range,
                                 checkTerrain ? &t : nullptr);
        if (!frame.held)
            frame.pitch = 0;
        else
            frame.pressed = !game.rifle.cooldown;
        if (!game.rifle.magazine || (!frame.held && game.rifle.magazine < 5))
            game.apply(t, game.input(Action::Reload));
        game.apply(t, frame);
        ++tick;
    };
    auto follow = [&](const auto &path) {
        for (auto [x, y, range] : path) {
            int idle = 0;
            for (int frames = 0; std::hypot(x - p.x, y - p.y) >= .8; ++frames) {
                if (frames >= 700 || game.ended())
                    throw std::runtime_error("TS04 stopped at tick " + std::to_string(tick));
                auto before = p;
                advance(std::atan2(x - p.x, y - p.y) * 57.2957795, true, range);
                if (std::hypot(before.x - p.x, before.y - p.y) < .025) {
                    if (++idle % 10 == 0)
                        game.apply(t, game.input(Action::Jump));
                } else
                    idle = 0;
            }
        }
    };
    auto wait = [&](int frames, double range) {
        for (int i = 0; i < frames && !game.ended(); ++i)
            advance(p.heading, false, range);
    };
    auto equipment = [&](Action action, double heading, double pitch) {
        auto select = game.input(action);
        select.heading = heading;
        select.pitch = pitch;
        if (!game.apply(t, select) || !game.apply(t, game.input(Action::Use)))
            throw std::runtime_error("TS04 equipment failed at tick " + std::to_string(tick));
        game.apply(t, game.input(Action::Primary));
    };
    wait(12, 0);
    // Follow the ridge and clear the west side of the fence.
    follow(arrest::ridge);
    // Enter the compound from the south and clear the reinforcements.
    follow(arrest::compound);
    assert(e.triggered[31] && e.triggered[64]);
    follow(arrest::village);
    wait(700, 40);
    assert(e.triggered[46] && e.triggered[0] && e.triggered[43]);
    assert(e.completed[0] && e.completed[1]);
    // Reach the wreck, collect the pilot and retreat with him.
    follow(arrest::wreck);
    equipment(Action::Charge, 90, -8);
    follow(arrest::retreat);
    equipment(Action::Detonator, 0, 0);
    wait(60, 40);
    assert(e.completed[2] && e.completed[6] && e.triggered[38] && !game.scene.health(2209));
    assert(e.life.alive(1101) && p.alive && !game.ended());
    std::cout << "TS04 wreck tick " << tick << " health " << p.health << std::endl;
    // Head south to the bridge and cover the pilot across the deck.
    follow(arrest::south);
    wait(45, 65);
    checkTerrain = true;
    wait(90, 45);
    follow(arrest::bank);
    wait(230, 35);
    follow(arrest::deck);
    equipment(Action::Charge, 90, -8);
    follow(arrest::pickup);
    wait(110, 60);
    const auto &objects = game.scene.positions();
    auto pilot = std::find_if(objects.begin(), objects.end(),
                              [](const Object &o) { return o.id == 1101; });
    assert(pilot != objects.end() && pilot->x > 435 && pilot->z > 25 && e.life.alive(1101));
    equipment(Action::Detonator, 0, 0);
    wait(700, 160);
    std::cout << "TS04 extraction tick " << tick << " health " << p.health << std::endl;
    assert(p.alive && e.result == EventRuntime::Result::BlueWin);
    assert(!game.scene.health(1429) && e.triggered[8] && e.triggered[10] && e.triggered[12] &&
           e.triggered[15] && e.triggered[23] && e.life.alive(1101));
    for (int i = 0; i < 7; ++i)
        assert(e.completed[i] && !e.failed[i]);
}
} // namespace bhd::qa
