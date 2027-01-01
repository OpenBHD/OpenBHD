#pragma once
#include "alley_replay.hpp"

namespace bhd::qa {
inline void markaReplay(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session run;
    run.begin(root, m, t, false);
    auto &scene = run.scene;
    const auto &events = scene.missionEvents();
    const auto &p = run.player;
    const auto &objects = scene.positions();
    auto vehicle =
        std::find_if(objects.begin(), objects.end(), [](const Object &o) { return o.id == 5; });
    assert(vehicle != objects.end() && p.carrier == 5 && p.usingGun);
    size_t index = size_t(vehicle - objects.begin());
    Carriage gun;
    gun.board(root, m, *scene.world(), int(index));
    const auto &hull = scene.world()->objects.at(gun.index);
    Vertex last = hull.position;
    double yaw = vehicle->heading;
    for (int i = 0; i < 2250; ++i) {
        auto c = run.input(Action::Frame, .1);
        c.held = false;
        alleyAim(c, m, run, gun, hull, index, last, yaw, 1.0);
        run.apply(t, c);
    }
    assert(events.triggered[35] && events.completed[0]);
    assert(run.apply(t, run.input(Action::Board)));
    for (int i = 0; i < 10; ++i)
        run.apply(t, run.input(Action::Frame, .1));
    assert(!p.carrier && p.alive);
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
    auto wait = [&](int count) {
        while (count-- > 0 && !run.ended()) {
            auto c = run.input(Action::Frame, .1);
            c.held = c.pressed = false;
            run.apply(t, c);
            ++steps;
        }
    };

    go(1546.33, 280.67, .55, 80);
    go(1555.17, 284.5, .55, 40);
    // Let the aircraft reach its holding point before the next skirmish.
    wait(515);
    go(1616.67, 346.33, .55, 235);
    go(1649.67, 392.33, .55, 145);
    go(1652.67, 447.83, .55, 190);
    go(1649.5, 460.83, .55, 95);
    go(1649.67, 497.33, .55, 100);
    run.apply(t, run.input(Action::Reload));
    wait(460);
    for (int i = 0; i < 4; ++i)
        assert(events.completed[i]);
    assert(!run.apply(t, run.input(Action::Board)));
    go(1655.5, 496.05, .45, 25);
    assert(run.apply(t, run.input(Action::Board)));
    wait(1);
    assert(!p.carrier && !events.completed[4]);
    wait(199);
    assert(p.carrier == 245 && events.triggered[78] && events.completed[4]);
    wait(4500);
    std::cout << "BH01 extraction " << steps << " carrier " << p.carrier << " health " << p.health
              << std::endl;
    for (int i = 0; i < 6; ++i)
        assert(events.completed[i] && !events.failed[i]);
    assert(p.alive && p.carrier == 245 && !events.failed[6]);
    assert(events.triggered[98] && events.triggered[108] &&
           events.result == EventRuntime::Result::BlueWin);
}
} // namespace bhd::qa
