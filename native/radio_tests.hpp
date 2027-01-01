#pragma once
#include "world.hpp"
#include "scene.hpp"
#include <algorithm>
#include <cassert>

namespace bhd::qa {
// Placement fixture for BH08. Keep the original objects, event chain and
// enemy sight. Moving between floors here does not exercise the stairs.
inline void radioDemolition(const std::filesystem::path &root, Mission m, const Terrain &t) {
    auto tower = std::find_if(m.objects.begin(), m.objects.end(), [](auto &o) { return o.id == 618; });
    assert(tower != m.objects.end() && tower->type == 1615 && !(tower->attributes & (1u << 21)));
    enum class Test { Distant, Close, Protected };
    for (auto test : {Test::Distant, Test::Close, Test::Protected}) {
        if (test == Test::Protected)
            tower->attributes |= 1u << 21;
        Scene scene;
        scene.load(root, m, t);
        Player p(m.start);
        const auto &events = scene.missionEvents();
        auto advance = [&](int ticks) {
            for (int i = 0; i < ticks; ++i)
                scene.move(p, t, .05, 0, 0, 0);
            assert(p.alive);
        };
        auto place = [&](double x, double y, double z, double heading) {
            p.x = x;
            p.y = y;
            p.z = z;
            p.heading = heading;
            advance(1);
        };
        auto shoot = [&](int target, double pitch) {
            for (int i = 0; i < 10 && scene.health(target) > 0; ++i) {
                scene.fire(t, p, pitch);
                advance(1);
            }
        };
        place(510, -1724, 35, 0);
        assert(events.triggered.at(97));
        place(498.87, -1735.47, 35, 45);
        shoot(1, -6.45);
        assert(events.triggered.at(105));
        place(520.37, -1717, 49.45, 0);
        shoot(628, -11);
        assert(events.triggered.at(115) && events.completed[2] && !events.completed[3]);
        place(488, -1716.46, 54.65, -90);
        int initial = scene.health(618);
        shoot(618, -8);
        assert(initial > 0 && scene.health(618) == initial);
        if (test == Test::Distant)
            place(510, -1724, 35, 0);
        assert(scene.select(p, Scene::Slot::Charge) && scene.useEquipment(t, p, -8));
        advance(2);
        assert(events.triggered.at(120) == (test != Test::Distant));
        assert(!events.triggered.at(123) && scene.health(618) == initial);
        if (test == Test::Distant)
            place(498.87, -1735.47, 35, 45);
        else
            place(510, -1724, 35, 0);
        advance(15);
        assert(scene.select(p, Scene::Slot::Detonator) && scene.useEquipment(t, p, 0));
        advance(2);
        bool destroyed = test == Test::Close;
        assert(scene.health(618) == (destroyed ? 0 : initial));
        assert(events.triggered.at(123) == destroyed && events.completed[3] == destroyed);
        assert(!events.triggered.at(132) && !events.triggered.at(136));
        auto &objects = scene.world()->objects;
        auto mesh = std::find_if(objects.begin(), objects.end(), [&](auto &o) {
            return o.object == tower - m.objects.begin();
        });
        assert(mesh != objects.end() && mesh->visible != destroyed);
        advance(195);
        assert(events.triggered.at(132) == destroyed && events.triggered.at(136) == destroyed);
        assert(!events.completed[4] && events.result == EventRuntime::Result::Running);
    }
}
} // namespace bhd::qa
