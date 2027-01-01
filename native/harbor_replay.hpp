#pragma once
#include "session.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

namespace bhd::qa {
// Original TS01 placement, combat and script. Use the passenger control
// after touchdown, walk clear of the cabin and wait for the transfer.
inline void harborInsertion(const std::filesystem::path &root, const Mission &m, const Terrain &t,
                            int hz) {
    Session game;
    game.begin(root, m, t, false);
    const auto &events = game.scene.missionEvents();
    auto &p = game.player;
    int transfer = 0;
    for (int tick = 0; tick < 135 * hz; ++tick) {
        if (tick == 66 * hz) {
            assert(events.triggered[3] && p.carrier == 69);
            if (!game.apply(t, game.input(Action::Board)))
                throw std::runtime_error("TS01 dismount failed");
        }
        bool clear = tick >= 66 * hz && tick < 697 * hz / 10;
        bool north = tick >= 105 * hz && tick < 120 * hz;
        auto frame = game.input(Action::Frame, 1. / hz, clear || north ? 1 : 0);
        // At 20 Hz the shorter step lands closer to the hull. Walk out
        // perpendicular to the door before turning north.
        frame.heading = tick >= 105 * hz ? 0 : hz == 10 ? 36 : tick < 676 * hz / 10 ? 105 : 15;
        game.apply(t, frame);
        if (game.ended())
            throw std::runtime_error("TS01 insertion interrupted");
        if (!transfer && events.triggered[4])
            transfer = tick + 1;
    }
    assert(transfer > 66 * hz && transfer < 105 * hz && !p.carrier && p.alive);
    int squad = 0, aircraft = 0;
    for (const auto &o : game.scene.positions()) {
        if (o.id >= 32 && o.id <= 34) {
            assert(o.route == 126 && o.group == 1 && events.life.alive(o.id));
            assert(std::hypot(o.x - p.x, o.y - p.y) < 8);
            ++squad;
        }
        if (o.group == 3 || o.group == 5) {
            assert(o.route == 11 && o.waypoint >= 2 && o.z > t.height(o.x, o.y) + 5);
            ++aircraft;
        }
    }
    assert(squad == 3 && aircraft == 2);
    std::cout << "TS01 " << hz << " Hz squad transfer tick " << transfer << std::endl;
}

// Controlled TS01 pickup. Keep the original boat, pilot and river routes,
// start in the water beside the landing and leave the enemy force out.
inline void harborPickup(const std::filesystem::path &root, Mission m, const Terrain &t) {
    std::vector<Object> objects;
    for (const auto &o : m.objects)
        if (o.id == 67 || o.id == 65 || o.id == 66 ||
            (o.type == 6005 && (o.route == 15 || o.route == 16)))
            objects.push_back(o);
    m.actorStart = objects.size();
    for (const auto &o : m.objects)
        if (o.id == 38)
            objects.push_back(o);
    m.objects = objects;
    m.script.clear();
    m.events = {{{}, {{0, 1, 0, 8, 15, 0, -1, 0}, {0, 3, 30, 8, 15, -1, -1, 0}}},
                {{{0, 1, 7, 8, 15, 2, -1, 0}}, {{0, 1, 0, 8, 16, 0, -1, 0}}, 0, 0,
                 10 * 4194304}};
    m.start.x = -1041;
    m.start.y = -579;
    m.start.z = t.water - 1.37;
    m.start.stance = 0;
    Session game;
    game.begin(root, m, t, false);
    auto &p = game.player;
    auto unit = [&](int id) -> const Object & {
        const auto &all = game.scene.positions();
        auto it = std::find_if(all.begin(), all.end(), [id](auto &o) { return o.id == id; });
        assert(it != all.end());
        return *it;
    };
    auto &boat = unit(67);
    auto &pilot = unit(38);
    bool boarded = false, landed = false;
    for (int i = 0; i < 1100; ++i) {
        bool atStop = boat.route == 15 && boat.waypoint == 3;
        auto frame = game.input(Action::Frame, .1, atStop && !p.carrier);
        frame.heading = 270;
        game.apply(t, frame);
        assert(!game.ended());
        for (int id : {65, 66, 67})
            assert(std::abs(unit(id).z - t.water) < .25);
        assert(std::abs(std::hypot(pilot.x - boat.x, pilot.y - boat.y) - 4.17) < .1);
        assert(pilot.z > t.water + .8 && pilot.z < t.water + 1.4);
        if (p.carrier) {
            assert(p.carrier == 67 && p.z > t.water + .8);
            boarded = true;
        }
        if (boat.route == 16 && !landed) {
            assert(boarded && p.carrier == 67);
            if (boat.waypoint >= 3) {
                if (!game.apply(t, game.input(Action::Board)))
                    throw std::runtime_error("Harbor boat exit failed");
                landed = true;
            }
        }
    }
    assert(boarded && landed && !p.carrier && p.z < t.water);
    std::cout << "TS01 harbor pickup, passage and exit passed\n";
}

// Isolate the original TS01 demolition rules. Detach the player from the insertion carrier,
// suppress enemy vision and place the swimmer at each hull in turn.
inline void harborDemolition(const std::filesystem::path &root, Mission m, const Terrain &t) {
    for (auto &o : m.objects) {
        if (o.id == 69)
            o.id = 9900;
        if (o.team == 2)
            o.attributes |= 1;
    }
    m.start.stance = 0;
    enum class Case { Village, Early, Protected };
    for (auto test : {Case::Village, Case::Early, Case::Protected}) {
        const bool early = test == Case::Early;
        const bool protectedHull = test == Case::Protected;
        if (protectedHull)
            for (auto &o : m.objects)
                if (o.id == 65)
                    o.attributes |= 1u << 21;
        Scene scene;
        scene.load(root, m, t);
        Player p(m.start);
        const auto &events = scene.missionEvents();
        auto wait = [&](int ticks) {
            for (int i = 0; i < ticks; ++i)
                scene.move(p, t, .1, 0, 0, 0);
        };
        auto retreat = [&] {
            p.x = -914;
            p.y = early ? -290 : -188;
            p.z = t.surface(p.x, p.y);
            wait(8);
        };
        retreat();
        assert(events.triggered[46] == !early && scene.charges() == 2);
        for (int id : {65, 66}) {
            auto &objects = scene.positions();
            auto it = std::find_if(objects.begin(), objects.end(),
                                   [id](const Object &o) { return o.id == id; });
            assert(it != objects.end() && scene.health(id) > 0);
            // In the negative case hit the protected hull and miss the other one.
            p.x = it->x + (protectedHull && id == 66 ? 16 : 4);
            p.y = it->y;
            p.z = t.water - 1.37;
            p.heading = 270;
            assert(scene.select(p, Scene::Slot::Charge));
            assert(scene.useEquipment(t, p, -8));
            retreat();
            assert(scene.select(p, Scene::Slot::Detonator));
            assert(scene.useEquipment(t, p, 0));
            wait(8);
            assert(p.alive && scene.health(id) == (protectedHull ? 100 : 0));
            assert(events.triggered[10] == (id == 66 && !protectedHull));
        }
        assert(events.triggered[61] == early && scene.charges() == 0);
        wait(22);
        assert(events.result == (early ? EventRuntime::Result::RedWin : EventRuntime::Result::Running));
    }
    std::cout << "TS01 drug boat demolition and early failure passed\n";
}
} // namespace bhd::qa
