#pragma once
#include "checkpoint.hpp"
#include "world.hpp"
#include <cassert>

namespace bhd::qa {
inline void generatorDoor(const std::filesystem::path &root, Mission m, const Terrain &terrain) {
    m.start.x = 516;
    m.start.y = -2293.68;
    m.start.z = 35;
    m.start.heading = 90;
    auto angle = [](const Session &s) {
        for (const auto &obj : s.scene.world()->objects)
            if (obj.type == 1132) {
                assert(obj.joints.size() == 1 && obj.joints.front().kind == Joint::door);
                return obj.joints.front().x.z;
            }
        throw std::runtime_error("Missing generator house");
    };
    Session s;
    s.begin(root, m, terrain, false);
    checkpoint::Journal log;
    auto walk = [&](int frames, int direction) {
        while (frames--) {
            auto step = s.input(Action::Frame, .1, direction);
            log.record(step);
            s.apply(terrain, step);
        }
    };
    walk(5, 1);
    assert(angle(s) == 0);
    walk(1, 1);
    auto partial = angle(s);
    assert(partial > 0 && partial < 1);
    auto save = checkpoint::save(s, log, m, root);
    s = checkpoint::restore(save, log, root, m, terrain, false);
    assert(angle(s) == partial);
    walk(8, 1);
    assert(s.player.x > 522 && angle(s) > .99);
    walk(24, -1);
    assert(s.player.x < 517 && angle(s) > .99);

    // An approaching guest must open the same door for a stationary host.
    s.begin(root, m, terrain, false);
    Player guest(m.start);
    guest.x = 519;
    s.scene.team({&s.player, &guest}, 0, false);
    s.scene.participant(1);
    s.scene.move(guest, terrain, .1, 0, 0, 0);
    assert(angle(s) == 0);
    s.scene.participant(0);
    s.scene.move(s.player, terrain, .1, 0, 0, 0);
    assert(angle(s) == partial);
}
} // namespace bhd::qa
