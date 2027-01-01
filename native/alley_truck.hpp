#pragma once
#include "scene.hpp"
#include <cassert>

namespace bhd::qa {
// Isolate the rear step on level ground, without the convoy or enemy fire.
inline void alleyTruck(const std::filesystem::path &root, Mission m, const Terrain &t) {
    m.script.clear();
    m.events.clear();
    for (auto &o : m.objects) {
        if (o.team == 2)
            o.attributes |= 1;
        if (o.id == 4564) {
            o.attributes &= ~1;
            m.start.x = o.x = 0;
            m.start.y = -8.52;
            o.heading = o.y = 0;
            m.start.z = o.z = t.height(0, 0);
        }
    }
    Scene scene;
    scene.load(root, m, t);
    Player a(m.start), b(m.start);
    scene.team({&a, &b}, 0, false);
    auto wait = [&](int ticks) {
        while (ticks-- > 0)
            for (int i : {0, 1}) {
                scene.participant(i);
                scene.move(i ? b : a, t, .1, 0, 0, 0);
            }
        scene.participant(0);
    };
    wait(16);
    a.y = 2;
    assert(!scene.reboard(a, t));
    a.y = -8.52;
    assert(scene.reboard(a, t));
    scene.participant(1);
    assert(scene.reboard(b, t));
    wait(8);
    assert(!a.carrier && !b.carrier);
    wait(1);
    assert(a.carrier == 4564 && b.carrier == 4564 && std::abs(a.x - b.x) > 2);
    assert(scene.dismount(a, t));
    scene.participant(1);
    assert(!scene.dismount(b, t));
    wait(18);
    assert(!a.carrier && b.carrier == 4564 && std::abs(a.y + 8.52) < .01);
    scene.participant(1);
    assert(!scene.dismount(b, t));
    a.x += 3;
    assert(scene.dismount(b, t));
    wait(18);
    assert(!b.carrier && std::abs(b.y + 8.52) < .01);
}
} // namespace bhd::qa
