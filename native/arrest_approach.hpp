#pragma once
#include "replay_combat.hpp"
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
    struct Leg { double x, y, range; };
    auto follow = [&](std::initializer_list<Leg> path) {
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
    follow({{68, -890, 0}, {93, -829, 0}, {88, -779, 0}, {87, -754, 0},
            {87, -732, 30}, {116, -715, 30}, {107, -703, 30}, {107, -688, 33},
            {117, -673, 35}, {140, -673, 35}, {141, -664, 40}, {145, -664, 40},
            {146, -656, 40}, {145, -664, 35}, {141, -664, 35}, {141, -673, 35}});
    // Enter the compound from the south and clear the reinforcements.
    follow({{136, -673, 35}, {137, -685.7, 30}, {149, -685.7, 30}, {149, -673, 40},
            {151, -671, 45}, {159, -670, 45}, {160, -660, 40}, {160.7, -658, 45},
            {160.7, -650, 45}, {161.5, -658.5, 40}, {157, -658.5, 40}, {162, -658.5, 40},
            {171, -658.5, 40}, {175, -658.5, 40}});
    assert(e.triggered[31] && e.triggered[64]);
    follow({{175.6, -655, 30}, {175.6, -640, 30}, {171.8, -639.6, 40}});
    wait(700, 40);
    assert(e.triggered[46] && e.triggered[0] && e.triggered[43]);
    assert(e.completed[0] && e.completed[1]);
    // Reach the wreck, collect the pilot and retreat with him.
    follow({{176, -640, 40}, {176, -658, 40}, {189, -658, 40}, {240, -658, 40},
            {279, -658, 40}, {292, -660, 40}, {296.7, -660, 40}});
    equipment(Action::Charge, 90, -8);
    follow({{285, -660, 40}});
    equipment(Action::Detonator, 0, 0);
    wait(60, 40);
    assert(e.completed[2] && e.completed[6] && e.triggered[38] && !game.scene.health(2209));
    assert(e.life.alive(1101) && p.alive && !game.ended());
    std::cout << "TS04 wreck tick " << tick << " health " << p.health << std::endl;
    // Head south to the bridge and cover the pilot across the deck.
    follow({{285, -711, 45}, {263, -716, 35}, {263, -757, 35}, {275, -787, 28},
            {275, -797, 25}, {304, -809, 28}, {300, -823, 65}});
    wait(45, 65);
    checkTerrain = true;
    wait(90, 45);
    follow({{335, -826, 65}, {348, -826, 40}});
    wait(230, 35);
    follow({{360, -826, 55}, {367.9, -826, 0}});
    equipment(Action::Charge, 90, -8);
    follow({{389, -824.6, 0}, {397, -824.6, 0}, {410, -826, 55},
            {435, -826, 55}, {448, -827, 55}});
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
