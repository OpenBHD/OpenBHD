#pragma once
#include "carriage.hpp"
#include "replay_combat.hpp"
#include "session.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Predict one frame of vehicle translation and turn. Session moves the
// Humvee before it resolves the shot. Only past transforms are available.
template <class Frame>
inline void alleyAim(Frame &c, const Mission &m, const Session &s, const Carriage &gun,
                     const Instance &hull, size_t index, Vertex &last, double &yaw, double clearance = 0) {
    const auto &objects = s.scene.positions();
    const auto &world = *s.scene.world();
    const auto &e = s.scene.missionEvents();
    const auto &p = s.player;
    constexpr double degrees = 57.2957795;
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
        // Leave room for a friendly crossing the predicted line during
        // the next 100 ms, including a missed shot beyond the target.
        bool unsafe = false;
        for (size_t k = m.actorStart; clearance > 0 && k < objects.size(); ++k) {
            const auto &ally = objects[k];
            if (ally.team != 1 || !e.life.alive(ally.id))
                continue;
            auto delta = Vertex{ally.x, ally.y, ally.z + 1} - eye - travel;
            double along = dot(delta, ray);
            if (along < 1 || along > 170)
                continue;
            auto offset = delta - ray * along;
            if (dot(offset, offset) < clearance * clearance) {
                unsafe = true;
                break;
            }
        }
        if (unsafe)
            continue;
        best = distance;
        c.heading = std::atan2(ray.x, ray.y) * degrees - turn;
        c.pitch = std::asin(ray.z) * degrees - s.rifle.kick * std::exp(-.8);
        c.held = true;
    }
}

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
    for (int tick = 1; tick <= 1250; ++tick) {
        if (e.completed[0] && s.apply(t, s.input(Action::Board))) {
            for (int i = 0; i < 10; ++i)
                s.apply(t, s.input(Action::Frame, .1));
            assert(credit == 1138 && tick == 1141 && p.health == 67 && s.scene.charges() == 2);
            assert(!p.carrier && !p.usingGun && !s.rifle.mounted() && p.alive);
            assert(e.triggered[130] && e.triggered[131] && e.triggered[33]);
            std::cout << "BH04 credit " << credit << " dismount " << tick
                      << " health " << p.health << std::endl;
            return;
        }
        assert(!s.ended() && p.usingGun);
        auto c = s.input(Action::Frame, .1);
        c.held = false;
        alleyAim(c, m, s, gun, hull, index, last, yaw);
        s.apply(t, c);
        if (!credit && e.completed[0])
            credit = tick;
    }
    throw std::runtime_error("BH04 convoy did not release the player");
}

template <class Move, class Crouch, class Check>
inline void alleyApproach(Move go, Crouch crouch, Check checkApproach, bool wideExit) {
    go(-407, 431, 1, 60);
    if (wideExit)
        go(-417, 435.4, .55, 40);
    go(-425, 448, 1, 100);
    go(-433.33, 443.5, .55, 46);
    go(-438, 443.83, .55, 26);
    go(-442.83, 452, .55, 46);
    go(-449, 478, .9, 130);
    go(-460, 493, 1, 65);
    go(-462.17, 495, .55, 28);
    go(-463.33, 508.17, .8, 80);
    go(-472, 518, 1, 70);
    go(-501, 521, .7, 100);
    // Cross the western approach to credit the second objective.
    go(-501.17, 505.8, .7, 80);
    checkApproach();
    go(-496, 497, .65, 55);
    go(-495, 492.7, .5, 38);
    crouch();
    go(-491, 492.8, .5, 45);
    crouch();
    go(-480.5, 495.5, .5, 62);
    go(-479.67, 496.17, .47, 18);
    go(-479.33, 498.33, .47, 25);
    go(-476.5, 503.67, .55, 66);
    go(-479.5, 498, .55, 37);
    go(-479.8, 495.4, .55, 30);
    go(-484, 494.7, .65, 40);
    go(-487, 492, .55, 29);
}

// Continue directly from the convoy replay without moving any actors.
inline void alleyGarage(const Mission &m, const Terrain &t, Session &run) {
    auto &scene = run.scene;
    const auto &events = scene.missionEvents();
    const auto &p = run.player;
    bool rush = false;
    int steps = 0;
    std::vector<Vertex> previous;
    auto advance = [&](double x, double y) {
        double dx = x - p.x, dy = y - p.y;
        double heading = std::atan2(dx, dy) * 57.2957795;
        auto c = combatFrame(run, m.actorStart, heading, false, true, 140, &t, true, &previous);
        auto &objects = scene.positions();
        previous.resize(objects.size());
        for (size_t i = m.actorStart; i < objects.size(); ++i)
            previous[i] = {objects[i].x, objects[i].y, objects[i].z};
        if (rush)
            c.held = false;
        if (!c.held || run.rifle.reload || !run.rifle.magazine) {
            c.heading = heading;
            c.forward = std::hypot(dx, dy) > .45;
        }
        if (!run.rifle.magazine && !run.rifle.reload)
            run.apply(t, run.input(Action::Reload));
        // The M16 starts a burst on a fresh press, not a held button.
        c.pressed = c.held;
        run.apply(t, c);
        ++steps;
    };
    auto go = [&](double x, double y, double radius, int limit) {
        while (limit-- > 0 && !run.ended() && std::hypot(x - p.x, y - p.y) > radius)
            advance(x, y);
        assert(!run.ended());
    };
    alleyApproach(go, [&] { assert(run.apply(t, run.input(Action::Crouch))); },
                  [&] { assert(events.completed[1]); }, false);
    assert(events.completed[2] && events.triggered[64]);
    for (int id : {1062, 1063, 808, 810, 4346, 4360, 4362})
        assert(!events.life.alive(id));
    const auto &objects = scene.positions();
    auto target = std::find_if(objects.begin(), objects.end(),
                               [](const Object &o) { return o.id == 4214; });
    assert(target != objects.end());
    auto charge = run.input(Action::Charge);
    charge.heading = std::atan2(target->x - p.x, target->y - p.y) * 57.2957795;
    charge.pitch = -10;
    assert(run.apply(t, charge));
    assert(run.apply(t, run.input(Action::Use)));
    assert(run.apply(t, run.input(Action::Primary)));
    assert(scene.charges() == 1);
    assert(steps == 521);
    auto wait = [&](int count) {
        while (count-- > 0 && !run.ended()) {
            auto c = run.input(Action::Frame, .1);
            c.held = c.pressed = false;
            run.apply(t, c);
            ++steps;
        }
    };
    wait(3);
    previous.clear();
    // Sprint through the low opening before the reinforcements arrive.
    rush = true;
    run.apply(t, run.input(Action::Reload));
    go(-491, 492.8, .5, 30);
    assert(run.apply(t, run.input(Action::Crouch)));
    go(-496, 493, .55, 40);
    assert(run.apply(t, run.input(Action::Crouch)));
    go(-497.5, 488, .6, 40);
    rush = false;
    go(-495.83, 474.17, .55, 60);
    go(-494.17, 470.67, .55, 35);
    go(-457.67, 447.33, .55, 180);
    run.apply(t, run.input(Action::Reload));
    go(-442, 426, .5, 110);
    go(-430, 425, .6, 65);
    assert(run.apply(t, run.input(Action::Crouch)));
    // Faster kills shift the time we reach cover. Wait for the scripted
    // reinforcement event before moving out to detonate.
    for (int i = 0; i < 1500 && !run.ended() && !events.triggered[109]; ++i)
        wait(1);
    assert(!run.ended() && events.triggered[109]);
    for (int n : {100, 101, 102, 103, 104, 105, 108})
        assert(events.triggered[n]);
    for (int i = 0; i < 5; ++i)
        assert(events.completed[i] && !events.failed[i]);
    assert(!events.completed[5] && !events.life.indestructible(4214));
    assert(events.life.alive(4214));
    rush = true;
    assert(run.apply(t, run.input(Action::Crouch)));
    assert(run.apply(t, run.input(Action::Detonator)));
    assert(run.apply(t, run.input(Action::Use)));
    assert(run.apply(t, run.input(Action::Primary)));
    advance(p.x, p.y);
    assert(!events.life.alive(4214));
    go(-442, 425, .55, 60);
    go(-457, 433, .5, 85);
    assert(run.apply(t, run.input(Action::Board)));
    wait(38);
    std::cout << "BH04 extraction " << steps << " carrier " << p.carrier
              << " health " << p.health << std::endl;
    assert(p.alive && p.carrier && events.triggered[113] && events.triggered[114]);
    assert(events.completed[5] && events.result == EventRuntime::Result::BlueWin);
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
