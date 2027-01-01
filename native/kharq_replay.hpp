#pragma once
#include "carriage.hpp"
#include "replay_combat.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Aim from the gun camera within the traverse limits of the bow mount.
inline void coverLanding(Session &run, const Mission &m, const Carriage &gun, Control &c) {
    constexpr double degrees = 57.2957795;
    const auto &objects = run.scene.positions();
    const auto &world = *run.scene.world();
    auto hull = std::find_if(world.objects.begin(), world.objects.end(),
                             [&](auto &v) { return objects[v.object].id == gun.ssn; });
    assert(hull != world.objects.end());
    double best = 220;
    c.held = false;
    for (size_t j = m.actorStart; j < objects.size(); ++j) {
        auto &o = objects[j];
        if (o.team != 2 || !run.scene.missionEvents().life.alive(o.id))
            continue;
        auto view = run.player;
        double distance = std::hypot(view.x - o.x, view.y - o.y);
        view.heading = std::atan2(o.x - view.x, o.y - view.y) * degrees;
        if (distance > best ||
            std::abs(std::remainder(view.heading - objects[hull->object].heading, 360.)) > 84)
            continue;
        auto eye = gun.eye(*hull, view);
        Vertex target{o.x, o.y, o.z + 1.2};
        if (!exposedBody(world, j, eye, target, o.z))
            continue;
        auto ray = unitNormal(target - eye);
        best = distance;
        c.heading = std::atan2(ray.x, ray.y) * degrees;
        c.pitch = std::asin(ray.z) * degrees - run.rifle.kick * std::exp(-.4);
        c.held = true;
    }
}

inline void kharqLanding(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session run;
    run.begin(root, m, t, false);
    auto &scene = run.scene;
    auto &p = run.player;
    auto &events = scene.missionEvents();
    auto unit = [&](int id) -> const Object & {
        auto &all = scene.positions();
        auto it = std::find_if(all.begin(), all.end(), [&](auto &o) { return o.id == id; });
        assert(it != all.end());
        return *it;
    };
    bool splash = false;
    for (int tick = 1; tick <= 2000; ++tick) {
        int f = tick > 1000 && tick <= 1100;
        if (tick > 1200 && !p.carrier) {
            double dx = (tick < 1560 ? -1583.2 : -1581.4) - p.x,
                   dy = (tick < 1560 ? 1152.6 : 1156.7) - p.y;
            p.heading = std::atan2(dx, dy) * 57.295779513;
            f = std::hypot(dx, dy) > .25;
        }
        run.apply(t, run.input(Action::Frame, .05, f));
        splash |= p.waterSound == WaterSound::Entry;
        assert(p.alive);
        if (tick == 920)
            assert(events.triggered[5] && !events.triggered[6] && !scene.dismount(p, t));
        if (tick == 1000) {
            assert(p.carrier == 1700 && events.triggered[6] && !events.triggered[7]);
            assert(std::hypot(p.x + 1602.3, p.y - 1140.3) < 2.);
            assert(std::abs(p.heading - 321) < 2.);
        }
        if (tick == 1250) {
            assert(!p.carrier && splash && events.triggered[8] && !events.triggered[9]);
            for (auto id : {264, 265, 267})
                assert(std::abs(unit(id).z - t.water + 1.37) < .1);
        }
        if (tick == 1650) {
            assert(p.carrier == 268);
            for (auto id : {264, 265, 267})
                assert(unit(id).z > t.water && unit(id).z < t.water + .7);
        }
    }
    for (int i = 0; i < 12; ++i)
        assert(events.triggered[i]);
    auto &boat = unit(268);
    assert(boat.route == 1 && boat.x > -1500 && p.carrier == 268);
    for (auto id : {264, 265, 267})
        assert(std::hypot(unit(id).x - boat.x, unit(id).y - boat.y) < 3.4);
    assert(scene.toggleBowGun(p) && p.usingGun && scene.equipped() == "ug50cal");
    assert(scene.toggleBowGun(p) && !p.usingGun && scene.equipped() == m.primary);
    assert(!scene.dismount(p, t));
    Carriage gun;
    gun.weapon = "ug50cal";
    gun.index = 0;
    gun.ssn = 268;
    for (auto &socket : sockets(root, "rhib.3di"))
        if (socket.name == "ewep01")
            gun.mount = socket.position;
    for (auto &socket : sockets(root, "ug50cal.3di"))
        if (socket.name == "camera")
            gun.camera = socket.position;
    assert(run.apply(t, run.input(Action::Mount)));
    constexpr int exit = 3520;
    for (int tick = 2001; tick <= 4100 && !events.triggered[38]; ++tick) {
        assert(!run.ended());
        if (tick == exit) {
            assert(events.triggered[33] && !events.triggered[35]);
            assert(run.apply(t, run.input(Action::Mount)));
            assert(run.apply(t, run.input(Action::Board)));
            assert(!p.carrier && !p.usingGun);
        }
        auto c = run.input(Action::Frame, .05);
        if (tick > 2600 && tick < exit)
            coverLanding(run, m, gun, c);
        if (tick >= exit) {
            // Swim away from the tube and round the bow before heading inland.
            c.held = c.pressed = false;
            c.pitch = 0;
            c.heading = tick < exit + 64 ? 150 : tick < exit + 120 ? 85 :
                        std::atan2(-420 - p.x, -273 - p.y) * 57.2957795;
            c.forward = std::hypot(-420 - p.x, -273 - p.y) > .7;
        }
        run.apply(t, c);
        if (tick == 3500)
            for (int id : {264, 265}) {
                auto &rider = unit(id);
                assert(events.life.alive(id) && rider.route == 2);
                assert(std::hypot(rider.x - boat.x, rider.y - boat.y) > 4);
            }
        if (tick == 3600)
            assert(!p.carrier && p.z < t.water && !events.triggered[35]);
        if (events.triggered[38])
            std::cout << "TS06 departure tick " << tick << " health " << p.health << '\n';
    }
    for (int i = 33; i <= 38; ++i)
        assert(events.triggered[i]);
    assert(!run.ended() && !events.triggered[143] && !p.carrier && p.z >= t.water);
    assert(boat.route == 65 && boat.y < -300);
}
} // namespace bhd::qa
