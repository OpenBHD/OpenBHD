#pragma once
#include "alley_replay.hpp"
#include "coop.hpp"
#include <thread>

namespace bhd::qa {
inline void alleyFinish(coop::Match &game, const Terrain &t, const std::filesystem::path &root) {
    using coop::Input;
    using coop::require;
    const auto &m = game.map;
    auto &s = game.players[game.local];
    const auto &objects = s.scene.positions();
    const auto &world = *s.scene.world();
    const auto &e = s.scene.missionEvents();
    const auto &p = s.player;
    auto truck =
        std::find_if(objects.begin(), objects.end(), [](const Object &o) { return o.id == 261; });
    require(truck != objects.end(), "Missing Humvee");
    Carriage gun;
    const auto index = size_t(truck - objects.begin());
    gun.board(root, m, world, int(index));
    require(gun.weapon == "h50cal", "Missing gun");
    const auto &hull = world.objects.at(gun.index);
    Vertex last = hull.position;
    double yaw = objects[index].heading;
    int credit = 0;
    constexpr double degrees = 57.2957795;
    require(p.carrier == 261 && p.usingGun == game.authority, "Incorrect Humvee seat");
    auto send = [&](Input c) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        bool fired = false;
        double dt = .1;
        while (!game.update(t, dt, c, fired)) {
            require(std::chrono::steady_clock::now() < deadline, "Alley peer timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::microseconds(100));
        }
        for (unsigned i = 0; i < game.count; i++)
            require(game.players[i].player.alive, "Alley player lost");
    };
    for (int tick = 1; tick <= 1190; tick++) {
        Input c;
        c.heading = p.heading;
        if (e.completed[0] && p.carrier)
            game.actions = 1u << int(Action::Board);
        if (!game.local && p.usingGun) {
            alleyAim(c, m, s, gun, hull, index, last, yaw);
        } else {
            auto a = combatFrame(s, m.actorStart, p.heading, false, true, 120, &t, true);
            c.heading = a.heading;
            c.pitch = a.pitch;
            c.held = c.pressed = a.held;
            if (!s.rifle.magazine)
                game.actions |= 1u << int(Action::Reload);
        }
        c.pitch = std::clamp(c.pitch, -45., 45.);
        send(c);
        if (!credit && e.completed[0])
            credit = tick;
    }
    require(credit == 1138 && !p.carrier && !p.usingGun, "Missed Humvee exit");
    auto &lead = game.players[0].player;
    bool rush = false;
    std::vector<Vertex> prev;
    auto advance = [&](double x, double y, bool stay = false) {
        double dx = x - p.x, dy = y - p.y;
        auto yaw = std::atan2(dx, dy) * degrees;
        Input c;
        if (!stay) {
            auto a = combatFrame(s, m.actorStart, yaw, false, true, 140, &t, true, &prev);
            prev.resize(objects.size());
            for (size_t i = m.actorStart; i < objects.size(); i++)
                prev[i] = {objects[i].x, objects[i].y, objects[i].z};
            c.heading = a.heading;
            c.pitch = a.pitch;
            c.sight = a.sight;
            c.pressed = c.held =
                !rush && a.held &&
                (game.count != 4 || !game.local || std::hypot(p.x - lead.x, p.y - lead.y) < 1.5);
            if (!c.held || s.rifle.reload || !s.rifle.magazine) {
                c.heading = yaw;
                c.f = std::hypot(dx, dy) > .45;
            }
            if (!s.rifle.magazine && !s.rifle.reload)
                game.actions |= 1u << int(Action::Reload);
        } else
            c.heading = p.heading;
        send(c);
    };
    auto go = [&](double x, double y, double r, int limit) {
        while (limit-- > 0 && std::hypot(x - lead.x, y - lead.y) > r)
            advance(x, y);
    };
    auto act = [&](Action a) { game.actions |= 1u << int(a); };

    alleyApproach(
        go, [&] { act(Action::Crouch); },
        [&] { require(e.completed[1], "Missed western approach"); }, game.count == 4);
    // Only the host handles the explosives. All players keep the same clock.
    auto equipment = [&](Action action) {
        if (!game.local) {
            act(action);
            act(Action::Use);
        }
        Input c;
        for (auto &o : objects)
            if (o.id == 4214)
                c.heading = std::atan2(o.x - p.x, o.y - p.y) * degrees;
        c.pitch = -10;
        send(c);
        if (!game.local)
            act(Action::Primary);
    };
    require(e.completed[2] && lead.x < -486, "Missed garage");
    equipment(Action::Charge);
    auto wait = [&](int n) {
        while (n-- > 0 && !s.ended())
            advance(0, 0, true);
    };
    wait(3);
    rush = true;
    act(Action::Reload);
    go(-491, 492.8, .5, 30);
    act(Action::Crouch);
    go(-496, 493, .55, 40);
    act(Action::Crouch);
    go(-497.5, 488, .6, 40);
    rush = false;
    go(-495.83, 474.17, .55, 60);
    go(-494.17, 470.67, .55, 35);
    go(-457.67, 447.33, .55, 180);
    act(Action::Reload);
    go(-442, 426, .5, 110);
    go(-430, 425, .6, 65);
    act(Action::Crouch);
    // Teams arrive at different times. Leave cover at 331.5 seconds on the mission clock.
    require(game.tick < 3315, "Late arrival at pickup");
    wait(3315 - game.tick);
    require(e.triggered[109], "Missed pickup convoy");
    require(e.triggered[108] && e.life.alive(4214), "Garage target missing");
    rush = true;
    act(Action::Crouch);
    equipment(Action::Detonator);
    go(-442, 425, .55, 60);
    go(-457, 433, .5, 85);
    act(Action::Board);
    wait(38);
    require(e.result == EventRuntime::Result::BlueWin, "Missed Gasoline Alley extraction");
    require(!e.life.alive(4214) && e.triggered[113] && e.triggered[114], "Missing extraction");
    for (int i = 0; i < 6; i++)
        require(e.completed[i] && !e.failed[i], "Missing Alley objective");
    std::cout << "alley " << game.count << " win " << game.tick;
    for (unsigned i = 0; i < game.count; i++) {
        const auto &peer = game.players[i];
        const auto &player = peer.player;
        require(player.carrier == 4564, "Passenger missed pickup");
        std::cout << " " << player.health << "," << player.carrier << ","
                  << std::lround(player.x * 100) << "," << std::lround(player.y * 100) << ","
                  << std::lround(player.z * 100) << "," << peer.rifle.ammoText();
    }
    std::cout << " events";
    for (size_t i = 0; i < e.triggered.size(); i++)
        if (e.triggered[i])
            std::cout << " " << i;
    std::cout << std::endl;
}
} // namespace bhd::qa
