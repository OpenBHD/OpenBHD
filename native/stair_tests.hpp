#pragma once
#include "scene.hpp"
#include <cassert>
#include <cmath>
#include <stdexcept>

namespace bhd::qa {
// Collision fixture. Start at the foot of the BH08 stairs and turn off
// enemy vision so that each frame rate exercises the same route.
inline void stairwell(const std::filesystem::path &root, Mission m, const Terrain &t) {
    for (auto &o : m.objects)
        if (o.team == 2)
            o.attributes |= 1;
    auto start = [&] {
        Player p(m.start);
        p.x = 488.87;
        p.y = -1713.76;
        p.z = 35.055;
        return p;
    };
    for (double dt : {.1, .05, .016}) {
        Scene scene;
        scene.load(root, m, t);
        Player p = start();
        scene.move(p, t, dt, 0, 0, 0);
        auto walk = [&](double x, double y) {
            for (double elapsed = 0; elapsed < 2.6; elapsed += dt) {
                if (std::hypot(x - p.x, y - p.y) <= .26)
                    return;
                p.heading = std::atan2(x - p.x, y - p.y) * 57.29577951308232;
                scene.move(p, t, dt, 1, 0, 0);
            }
            throw std::runtime_error("BH08 stairwell blocked at " + std::to_string(p.x) + ", " +
                                     std::to_string(p.y) + ", " + std::to_string(p.z));
        };
        walk(487.05, -1713.7);
        walk(482.1, -1715.7);
        assert(std::abs(p.z - 39.855) < .05);
        walk(482.78, -1717.45);
        walk(488.97, -1714.9);
        assert(std::abs(p.z - 44.655) < .05);
        walk(488.3, -1713.25);
        walk(482.1, -1715.7);
        assert(std::abs(p.z - 49.446) < .05);
        walk(488.3, -1713.25);
        walk(488.97, -1714.9);
        walk(482.78, -1717.45);
        walk(482.1, -1715.7);
        walk(488.87, -1713.76);
        for (double elapsed = 0; elapsed < .8; elapsed += dt)
            scene.move(p, t, dt, 0, 0, 0);
        assert(p.alive && std::abs(p.z - 35.055) < .05);
    }
    // Move the generator above the first tread as a low ceiling.
    // There is room at the foot of the stairs but no standing clearance
    // for the next step. The same approach above must now stop.
    for (auto &o : m.objects)
        if (o.id == 1) {
            o.x = 487.3;
            o.y = -1713.7;
            o.z = 36.94;
        }
    Scene blocked;
    blocked.load(root, m, t);
    Player p = start();
    blocked.move(p, t, .1, 0, 0, 0);
    for (int i = 0; i < 12; ++i) {
        p.heading = std::atan2(487.05 - p.x, -1713.7 - p.y) * 57.29577951308232;
        blocked.move(p, t, .1, 1, 0, 0);
    }
    assert(p.x > 487.5 && p.x < 488.1 && std::abs(p.z - 35.055) < .05);
}
} // namespace bhd::qa
