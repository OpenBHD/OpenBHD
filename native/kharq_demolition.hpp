#pragma once
#include "scene.hpp"
#include <algorithm>
#include <cassert>

namespace bhd::qa {
// Isolate the three gun emplacements from the helicopter insertion.
// Retain the authored targets, pickup, terrain and event rules.
inline void kharqDemolition(const std::filesystem::path &root, Mission m, const Terrain &t) {
    m.start.x = 20;
    m.start.y = -177;
    m.start.z = 27.5;
    for (auto &o : m.objects)
        if (o.team == 2 && o.type != 6334)
            o.attributes |= 1;
    Scene scene;
    scene.load(root, m, t);
    auto &events = scene.missionEvents();
    Player p(m.start);
    auto position = [&](int id, double offset) {
        const auto &objects = scene.positions();
        auto it = std::find_if(objects.begin(), objects.end(), [&](auto &o) { return o.id == id; });
        assert(it != objects.end());
        p.x = it->x + offset;
        p.y = it->y;
        p.z = it->z;
        p.heading = -90;
    };
    auto wait = [&]() {
        for (int n = 0; n < 15; ++n)
            scene.move(p, t, .05, 0, 0, 0);
    };
    assert(scene.charges() == 2);
    for (int id : {834, 833, 832}) {
        position(id, 2.6);
        assert(events.life.alive(id) && !events.triggered[78]);
        assert(scene.select(p, Scene::Slot::Primary));
        for (int n = 0; n < 4; ++n)
            scene.fire(t, p, -10);
        assert(events.life.find(id)->structureHealth == 100);
        assert(scene.select(p, Scene::Slot::Charge));
        assert(scene.useEquipment(t, p, -10));
        assert(scene.select(p, Scene::Slot::Detonator));
        p.x += 14;
        wait();
        assert(events.life.alive(id) && scene.useEquipment(t, p, 0));
        scene.move(p, t, .05, 0, 0, 0);
        wait();
        assert(p.alive && !events.life.alive(id));
        if (id == 833) {
            assert(events.triggered[77] && scene.charges() == 0);
            position(1794, 0);
            scene.move(p, t, .05, 0, 0, 0);
            assert(!events.life.alive(1794) && scene.charges() == 2);
        }
    }
    assert(events.triggered[78] && events.completed[1] && scene.charges() == 1);
}
} // namespace bhd::qa
