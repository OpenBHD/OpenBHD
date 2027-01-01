#pragma once
#include "harbor_route.hpp"
#include "replay_combat.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Replay with the original G3 and two charges. Each leg describes inputs
// to the same Session used for gameplay. Coordinates are steering targets.
inline void harborFinish(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session game;
    game.begin(root, m, t, false);
    auto &p = game.player;
    const auto &events = game.scene.missionEvents();
    int tick = 0;
    for (; tick < 1050; ++tick) {
        if (tick == 660 && !game.apply(t, game.input(Action::Board)))
            throw std::runtime_error("TS01 helicopter exit failed");
        auto frame = game.input(Action::Frame, .1, tick >= 660 && tick < 697);
        frame.heading = 36;
        game.apply(t, frame);
    }

    using namespace harbor;
    for (size_t i = 0; i < std::size(route) && !game.ended(); ++i) {
        auto [x, y, leg] = route[i];
        if (leg == Exit) {
            if (p.carrier != 67 || !game.apply(t, game.input(Action::Board)))
                throw std::runtime_error("TS01 river exit failed");
            continue;
        }
        if (leg == Plant || leg == Detonate) {
            auto equip = game.input(leg == Plant ? Action::Charge : Action::Detonator);
            equip.heading = y;
            equip.pitch = -8;
            if (!game.apply(t, equip) || !game.apply(t, game.input(Action::Use)))
                throw std::runtime_error("TS01 demolition failed at leg " + std::to_string(i + 1));
            game.apply(t, game.input(Action::Primary));
            continue;
        }
        bool run = leg == Walk;
        for (int n = 0; !game.ended(); ++n) {
            if (run ? p.carrier || std::hypot(x - p.x, y - p.y) <= .8 : n >= y)
                break;
            if (n > 600)
                throw std::runtime_error("TS01 stalled at leg " + std::to_string(i + 1));
            double yaw = std::atan2(x - p.x, y - p.y) * 57.2957795;
            double range = p.y > -315 ? 70. : (i >= 28 && i < 54 ? 58. : 160.);
            auto frame = combatFrame(game, m.actorStart, yaw, run, true, range);
            if (!frame.held)
                frame.pitch = 0;
            if (i < 3 || i + 1 == std::size(route)) {
                frame = game.input(Action::Frame, .1, 1);
                frame.heading = yaw;
                if (i >= 3)
                    frame.pitch = 0;
                frame.held = frame.sight = false;
            }
            // Conserve the last ammunition pickup with short bursts.
            if (i >= 63 && tick % 2)
                frame.held = false;
            if (!game.rifle.magazine || (!frame.held && game.rifle.magazine < 10))
                game.apply(t, game.input(Action::Reload));
            auto before = p;
            game.apply(t, frame);
            if (i >= 115 && std::hypot(p.x - before.x, p.y - before.y) < .035)
                game.apply(t, game.input(Action::Jump));
            ++tick;
        }
    }
    std::cout << "TS01 finish tick " << tick << " health " << p.health << std::endl;
    assert(p.alive && events.result == EventRuntime::Result::BlueWin);
    for (int id : {4, 10, 11, 12, 15, 26, 27, 46})
        assert(events.triggered[id]);
    for (int i = 0; i < 6; ++i)
        assert(events.completed[i] && !events.failed[i]);
    assert(!events.triggered[61] && !game.scene.charges());
    assert(game.scene.health(65) == 0 && game.scene.health(66) == 0);
}
} // namespace bhd::qa
