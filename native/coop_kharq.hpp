#pragma once
#include "coop.hpp"
#include "kharq_replay.hpp"
#include <thread>

namespace bhd::qa::kharq {
using coop::Input;
using coop::Match;
using coop::require;

inline void sendFrame(Match &game, const Terrain &t, Input c, double dt) {
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    bool fired = false;
    while (!game.update(t, dt, c, fired)) {
        require(std::chrono::steady_clock::now() < limit, "Kharq peer timeout");
        dt = 0;
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    for (unsigned i = 0; i < game.count; ++i)
        require(game.players[i].player.alive, "Kharq player lost");
}

inline void insertion(Match &game, const Terrain &t, const std::filesystem::path &root) {
    const auto &m = game.map;
    auto &s = game.players[game.local];
    const auto &p = s.player;
    Carriage gun;
    gun.weapon = "ug50cal";
    gun.index = 0;
    gun.ssn = 268;
    for (auto &pt : sockets(root, "rhib.3di"))
        if (pt.name == "ewep01")
            gun.mount = pt.position;
    for (auto &pt : sockets(root, "ug50cal.3di"))
        if (pt.name == "camera")
            gun.camera = pt.position;
    for (int tick = 1; tick <= 4050; ++tick) {
        Input c;
        c.heading = p.heading;
        c.pitch = s.pitch;
        c.f = tick > 1000 && tick <= 1100;
        if (tick > 1200 && !p.carrier && tick < 2000) {
            double dx = (tick < 1560 ? -1583.2 : -1581.4) - p.x;
            double dy = (tick < 1560 ? 1152.6 : 1156.7) - p.y;
            c.heading = std::atan2(dx, dy) * 57.295779513;
            c.f = std::hypot(dx, dy) > .25;
        }
        if ((tick == 2001 || tick == 3520) && !game.local)
            game.actions |= 1u << int(Action::Mount);
        if (tick > 2600 && tick < 3520 && p.usingGun) {
            auto frame = s.input(Action::Frame, .05);
            coverLanding(s, m, gun, frame);
            c.heading = frame.heading;
            c.pitch = frame.pitch;
            c.held = frame.held;
        }
        if (tick >= 3520) {
            if (p.carrier)
                game.actions |= 1u << int(Action::Board);
            c.heading = tick < 3584 ? 150 : tick < 3640 ? 85 :
                        std::atan2(-420 - p.x, -273 - p.y) * 57.2957795;
            c.f = std::hypot(-420 - p.x, -273 - p.y) > .7;
            c.pitch = 0;
        }
        bool passenger = game.local && tick > 3030 && tick < 3520;
        if (passenger || tick >= 3780) {
            auto aim = combatFrame(s, m.actorStart, c.heading, c.f, true,
                                   passenger ? 240 : 220, &t, !passenger);
            c.f = aim.forward;
            c.s = aim.right;
            c.held = aim.held && (!passenger || !s.rifle.cooldown);
            c.sight = aim.sight;
            c.pitch = aim.pitch + s.rifle.kick * (std::exp(-.8) - std::exp(-.4));
            c.heading = aim.heading;
            if (!s.rifle.magazine)
                game.actions |= 1u << int(Action::Reload);
        }
        // Exercise a slower host cadence under fire with the full roster.
        // Keep the rest of the route on the same 20 Hz clock.
        bool slow = game.count == 4 && tick >= 3300 && tick < 3520;
        sendFrame(game, t, c, slow ? .1 : .05);
        if (slow)
            ++tick;
        if (tick == 1000)
            require(p.carrier == 1700, "Missed helicopter insertion");
        if (tick == 2000) {
            require(p.carrier == 268, "Missed RHIB");
            for (unsigned i = 0; i < game.local; ++i) {
                const auto &peer = game.players[i].player;
                require(std::hypot(p.x - peer.x, p.y - peer.y) >= .7, "Shared RHIB position");
            }
        }
    }
    require(!p.carrier && p.z >= t.water && s.scene.missionEvents().triggered[38],
            "Missed island landing");
}

inline void assault(Match &game, const Terrain &t) {
    auto &s = game.players[game.local];
    const auto &p = s.player;
    const auto &lead = game.players[0].player;
    const auto &events = s.scene.missionEvents();
    std::vector<Vertex> previous;
    int steps = 0;
    // The host leads each leg. Each peer independently covers visible
    // enemies and catches up during reloads.
    auto advance = [&](double x, double y, bool stop = false) {
        double dx = x - p.x, dy = y - p.y;
        double yaw = std::atan2(dx, dy) * 57.2957795;
        auto aim = combatFrame(s, game.map.actorStart, yaw, false, true,
                               game.local ? 100 : 140, &t, true, &previous);
        const auto &objects = s.scene.positions();
        previous.resize(objects.size());
        for (size_t i = game.map.actorStart; i < objects.size(); ++i)
            previous[i] = {objects[i].x, objects[i].y, objects[i].z};
        Input c;
        c.held = aim.held;
        c.sight = aim.sight;
        c.heading = aim.heading;
        c.pitch = aim.pitch;
        if (!aim.held || s.rifle.reload || !s.rifle.magazine) {
            c.heading = yaw;
            c.f = !stop && std::hypot(dx, dy) > 1;
        }
        if (!s.rifle.magazine)
            game.actions |= 1u << int(Action::Reload);
        sendFrame(game, t, c, .1);
        ++steps;
        require(events.result != EventRuntime::Result::RedWin, "Kharq squad lost");
    };
    auto approach = [&](double x, double y, double radius, int limit) {
        while (limit-- > 0 && !game.players[0].ended() &&
               std::hypot(x - lead.x, y - lead.y) > radius)
            advance(x, y);
    };
    while (!events.triggered[58] && steps < 800)
        advance(-157, -336);
    require(events.triggered[58], "Missed southern approach");
    approach(-178, -348, 2, 95);
    approach(-165.56, -344, 2, 115);
    approach(-165.564, -338.617, 1.32, 60);
    approach(-160, -341, 2, 48);
    approach(-60, -209, 2, 920);
    require(events.triggered[62], "Kharq defenders remain");
    while (!events.triggered[63] && steps < 2400)
        advance(0, 0, true);
    require(events.completed[0], "First objective missing");

    auto use = [&](int id, bool plant) {
        if (game.authority)
            game.actions |= (1u << int(plant ? Action::Charge : Action::Detonator)) |
                            (1u << int(Action::Use));
        Input c;
        for (const auto &o : s.scene.positions())
            if (o.id == id)
                c.heading = std::atan2(o.x - p.x, o.y - p.y) * 57.2957795;
        c.pitch = -10;
        sendFrame(game, t, c, .1);
        if (game.authority)
            game.actions |= 1u << int(Action::Primary);
        if (!plant)
            require(!events.life.alive(id), "Gun survived detonation");
    };
    approach(2, -167, 2, 240);
    approach(17, -167, 2, 85);
    approach(17.207, -177.426, 2.9, 85);
    use(834, true);
    approach(18, -159, 2, 80);
    use(834, false);
    approach(73, -124, 2, 240);
    approach(85, -124, 2, 50);
    approach(85.37, -113.16, 2.9, 65);
    use(833, true);
    approach(85, -129, 2, 65);
    use(833, false);
    approach(87, -112, 2, 75);
    approach(84, -111, 2, 40);
    approach(82.5, -109, 2, 50);
    approach(82.44, -112.34, 1.32, 35);
    approach(87, -112, 2, 25);
    approach(82.44, -112.34, 1.32, 25);
    approach(82.5, -109, 2, 35);
    approach(82, -112.8, 1.32, 15);
    approach(85, -124, 2, 90);
    approach(215, -125, 2, 420);
    approach(216.355, -114.355, 2.9, 80);
    use(832, true);
    approach(215, -130, 2, 75);
    use(832, false);
    require(events.completed[1], "Missing gun objective");
    approach(174, -155, 2, 185);
    approach(182, -176, 2, 125);
    approach(232, -172, 2, 194);
    approach(181, -157, 2, 60);
    approach(223, -161, 2, 140);
    approach(249, -166, 2, 190);
    approach(286, -190, 2, 150);
    approach(290, -239, 2, 175);
    approach(306, -226, 2, 65);
    approach(306, -250, 2, 80);
    approach(284, -245, 2, 85);
    approach(215, -160, 2, 400);
    require(events.result == EventRuntime::Result::BlueWin, "Kharq mission incomplete");
    for (int i = 0; i < 3; ++i)
        require(events.completed[i] && !events.failed[i], "Missing Kharq objective");
    for (int i = 82; i <= 107; ++i)
        require(events.triggered[i], "Missing helicopter order");
    for (int id : {844, 1794, 834, 833, 832})
        require(!events.life.alive(id), "Kharq supply or target still active");
    std::cout << "kharq " << game.count << " win " << game.tick;
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &player = game.players[i].player;
        std::cout << ' ' << player.health << ',' << std::lround(player.x * 100)
                  << ',' << std::lround(player.y * 100) << ',' << std::lround(player.z * 100)
                  << ',' << game.players[i].rifle.ammoText();
    }
    std::cout << " events";
    for (size_t i = 0; i < events.triggered.size(); ++i)
        if (events.triggered[i])
            std::cout << ' ' << i;
    std::cout << std::endl;
}
} // namespace bhd::qa::kharq
