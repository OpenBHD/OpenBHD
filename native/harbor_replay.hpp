#pragma once
#include "session.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

namespace bhd::qa {
// Original TS01 placement, combat and script. Use the passenger control
// after touchdown, walk clear of the cabin and wait for the transfer.
inline void harborInsertion(const std::filesystem::path &root, const Mission &m, const Terrain &t,
                            int hz) {
    Session game;
    game.begin(root, m, t, false);
    const auto &events = game.scene.missionEvents();
    auto &p = game.player;
    int transfer = 0;
    for (int tick = 0; tick < 135 * hz; ++tick) {
        if (tick == 66 * hz) {
            assert(events.triggered[3] && p.carrier == 69);
            if (!game.apply(t, game.input(Action::Board)))
                throw std::runtime_error("TS01 dismount failed");
        }
        bool clear = tick >= 66 * hz && tick < 697 * hz / 10;
        bool north = tick >= 105 * hz && tick < 120 * hz;
        auto frame = game.input(Action::Frame, 1. / hz, clear || north ? 1 : 0);
        // At 20 Hz the shorter step lands closer to the hull. Walk out
        // perpendicular to the door before turning north.
        frame.heading = tick >= 105 * hz ? 0 : hz == 10 ? 36 : tick < 676 * hz / 10 ? 105 : 15;
        game.apply(t, frame);
        if (game.ended())
            throw std::runtime_error("TS01 insertion interrupted");
        if (!transfer && events.triggered[4])
            transfer = tick + 1;
    }
    assert(transfer > 66 * hz && transfer < 105 * hz && !p.carrier && p.alive);
    int squad = 0, aircraft = 0;
    for (const auto &o : game.scene.positions()) {
        if (o.id >= 32 && o.id <= 34) {
            assert(o.route == 126 && o.group == 1 && events.life.alive(o.id));
            assert(std::hypot(o.x - p.x, o.y - p.y) < 8);
            ++squad;
        }
        if (o.group == 3 || o.group == 5) {
            assert(o.route == 11 && o.waypoint >= 2 && o.z > t.height(o.x, o.y) + 5);
            ++aircraft;
        }
    }
    assert(squad == 3 && aircraft == 2);
    std::cout << "TS01 " << hz << " Hz squad transfer tick " << transfer << std::endl;
}
} // namespace bhd::qa
