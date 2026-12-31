#pragma once
#include "gameplay.hpp"
#include "scene.hpp"
#include <algorithm>
#include <stdexcept>

namespace bhd {
// Controlled TS08 demolition check. Call on a fresh scene with enemies
// blinded. Keep original target, ammo box and trigger positions.
template <class Snapshot>
void platformDemolition(Scene &scene, const Mission &m, const Terrain &t, Player &p, Rifle &gun,
                        Snapshot save) {
    auto &events = scene.missionEvents();
    auto check = [](bool ok, const char *error) {
        if (!ok)
            throw std::runtime_error(error);
    };
    auto wait = [&](int ticks) {
        while (ticks-- > 0)
            scene.move(p, t, .05, 0, 0, 0, 0, 0, &gun);
        check(p.alive, "Player died during platform test");
    };
    auto near = [&](int id, double dx) {
        auto it = std::find_if(m.objects.begin(), m.objects.end(),
                               [&](auto &o) { return o.id == id; });
        check(it != m.objects.end(), "Missing platform test object");
        p.x = it->x + dx;
        p.y = it->y;
        p.z = it->z;
        p.heading = 90;
    };
    wait(3);
    check(scene.charges() == 2 && scene.select(p, Scene::Slot::Charge), "Missing charge kit");
    int count = 0;
    for (int id : {2917, 2916, 2918}) {
        if (count == 2) {
            check(!scene.charges() && !scene.useEquipment(t, p, 0), "Unexpected third pack");
            gun.reserve = 0;
            near(2582, 0);
            p.z += 4;
            wait(1);
            check(!scene.charges() && events.life.active(2582), "Resupply through deck");
            near(2582, 0);
            wait(1);
            check(scene.charges() == 2 && gun.magazine + gun.reserve == gun.profile.total &&
                      !events.life.active(2582),
                  "Platform pickup failed");
        }
        near(id, -2);
        check(scene.useEquipment(t, p, -50), "Platform placement failed");
        // Evaluate with the player back on the pier, outside all three zones.
        p.x = m.start.x;
        p.y = m.start.y;
        p.z = m.start.z;
        wait(45);
        check(events.triggered[27 + count] && scene.health(id) > 0, "Placement was not credited");
        ++count;
        check(events.variables.at(2) == count && events.completed[5] == (count == 3),
              "Incorrect launcher objective");
        near(id, -4);
        save("-planted-" + std::to_string(count), false, -16);
    }
    near(2582, 0);
    wait(1);
    check(scene.charges() == 1, "Reused consumed crate");
    check(scene.select(p, Scene::Slot::Detonator) && scene.useEquipment(t, p, 0),
          "Platform detonation failed");
    wait(20);
    for (int id : {2917, 2916, 2918})
        check(!scene.health(id), "Missile launcher survived demolition");
    check(events.variables.at(3) == 3, "Missing launcher destruction credit");
    near(2918, -4);
    save("-demolished", false, -16);
}
} // namespace bhd
