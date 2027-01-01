#pragma once
#include "carriage.hpp"
#include "replay_combat.hpp"
#include "session.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Predict one frame of vehicle translation and turn. Session moves the
// Humvee before it resolves the shot. Only past transforms are available.
inline void alleyConvoy(const std::filesystem::path &root, const Mission &m, const Terrain &t,
                        Session &s) {
    s.begin(root, m, t, false);
    const auto &objects = s.scene.positions();
    const auto &world = *s.scene.world();
    const auto &e = s.scene.missionEvents();
    const auto &p = s.player;
    auto truck = std::find_if(objects.begin(), objects.end(),
                              [](const Object &o) { return o.id == 261; });
    assert(truck != objects.end() && p.carrier == 261 && p.usingGun);
    Carriage gun;
    const auto index = size_t(truck - objects.begin());
    gun.board(root, m, world, int(index));
    assert(gun.weapon == "h50cal");
    const auto &hull = world.objects.at(gun.index);
    Vertex last = hull.position;
    double yaw = objects[index].heading;
    int credit = 0;
    constexpr double degrees = 57.2957795;
    for (int tick = 1; tick <= 1250; ++tick) {
        if (e.completed[0] && s.apply(t, s.input(Action::Board))) {
            for (int i = 0; i < 10; ++i)
                s.apply(t, s.input(Action::Frame, .1));
            assert(credit == 1138 && tick == 1141 && p.health == 46 && s.scene.charges() == 2);
            assert(!p.carrier && !p.usingGun && !s.rifle.mounted() && p.alive);
            assert(e.triggered[130] && e.triggered[131] && e.triggered[33]);
            std::cout << "BH04 credit " << credit << " dismount " << tick
                      << " health " << p.health << std::endl;
            return;
        }
        assert(!s.ended() && p.usingGun);
        auto c = s.input(Action::Frame, .1);
        c.held = false;
        const auto travel = hull.position - last;
        const double turn = std::remainder(objects[index].heading - yaw, 360.);
        last = hull.position;
        yaw = objects[index].heading;
        double best = 170;
        for (size_t j = m.actorStart; j < objects.size(); ++j) {
            const auto &o = objects[j];
            if (o.team != 2 || !e.life.alive(o.id))
                continue;
            double distance = std::hypot(p.x - o.x, p.y - o.y);
            if (distance > best)
                continue;
            auto view = p;
            view.heading = std::atan2(o.x - p.x, o.y - p.y) * degrees;
            auto eye = gun.eye(hull, view);
            Vertex target{o.x, o.y, o.z + 1.2};
            if (!exposedBody(world, j, eye, target, o.z))
                continue;
            auto ray = unitNormal(target - eye - travel);
            best = distance;
            c.heading = std::atan2(ray.x, ray.y) * degrees - turn;
            c.pitch = std::asin(ray.z) * degrees - s.rifle.kick * std::exp(-.8);
            c.held = true;
        }
        s.apply(t, c);
        if (!credit && e.completed[0])
            credit = tick;
    }
    throw std::runtime_error("BH04 convoy did not release the player");
}
// Start just the original gunship route. Isolate the waypoint orders
// from the convoy ambush by disabling enemy sight and other scripts.
inline void alleyGunRun(const std::filesystem::path &root, Mission m, const Terrain &t) {
    EventRuntime original(m);
    assert(original.implemented[51] && original.implemented[52]);
    for (auto &o : m.objects)
        if (o.team == 2)
            o.attributes |= 1;
    m.events = {m.events[5], m.events[51], m.events[52]};
    m.events[0].triggers.clear();
    m.events[0].delay = 0;
    m.script.clear();
    Session game;
    game.begin(root, m, t, false);
    const auto &events = game.scene.missionEvents();
    int start = 0, stop = 0, salvos = 0;
    for (int tick = 1; tick <= 2000 && (!stop || tick <= stop + 10); ++tick) {
        auto gun = events.life.find(623);
        assert(gun && game.player.alive);
        bool firing = gun->firing;
        game.apply(t, game.input(Action::Frame, .1));
        if (!start && events.triggered[1]) {
            start = tick;
            assert(events.triggered[0] && gun->firing && gun->firingAngle == -4);
            assert(gun->exclusive && gun->targetGroup == 29);
            assert(!events.life.alive(4237) && !events.life.alive(4240));
            assert(events.life.alive(4576));
        }
        if (!stop && events.triggered[2]) {
            stop = tick;
            assert(!gun->firing && !events.life.alive(4576));
        }
        for (const auto &shot : game.scene.shots())
            if (shot.id == 623) {
                assert(firing && shot.type == 1232);
                ++salvos;
            }
    }
    assert(start && stop > start && stop - start >= 19 && stop - start <= 20);
    assert(salvos >= 24 && salvos <= 25);
    std::cout << "BH04 gun run " << start << " to " << stop << " salvos " << salvos << std::endl;
}
} // namespace bhd::qa
