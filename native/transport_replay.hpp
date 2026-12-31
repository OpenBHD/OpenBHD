#pragma once
#include "scene.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bhd {
// Run on the original insertion path with enemy vision disabled.
// Try the exit every half second, including during the approach.
template <class Snapshot>
void transportInsertion(Scene &scene, const Terrain &t, Player &p, const std::string &code,
                        Snapshot save) {
    const bool river = code == "BH03";
    const int land = river ? 6 : 2, id = river ? 87 : code == "TS01" ? 69 : 263;
    auto &objects = scene.positions();
    auto aircraft =
        std::find_if(objects.begin(), objects.end(), [&](auto &o) { return o.id == id; });
    const auto &events = scene.missionEvents();
    if (aircraft == objects.end() || !events.implemented.at(land))
        throw std::runtime_error("Missing insertion aircraft or landing order");
    auto observe = [&](const char *name) {
        auto camera = p;
        camera.carrier = -1;
        camera.heading = aircraft->heading + 114.;
        double yaw = camera.heading * .017453292519943295;
        camera.x = aircraft->x - 19 * std::sin(yaw);
        camera.y = aircraft->y - 19 * std::cos(yaw);
        camera.z = aircraft->z - .85;
        save(name, false, 1., &camera, 1.4);
    };
    int exit = -1;
    bool approach = false;
    double ground = 0;
    for (int i = 0; i < 1050 && p.alive; ++i) {
        scene.move(p, t, .1, 0, 0, 0);
        if (river && (i == 29 || i == 99 || i == 199 || i == 249 || i == 299))
            save("-cabin-" + std::to_string((i + 1) / 10), false, 0., nullptr, 1.);
        if (!approach && events.triggered[land]) {
            observe("-approach");
            approach = true;
        }
        if (exit < 0 && i >= 250 && i % 5 == 0 && scene.dismount(p, t)) {
            if (!approach || std::abs(aircraft->z - t.height(aircraft->x, aircraft->y) - 3.52) > .3)
                throw std::runtime_error("Passenger left before touchdown");
            exit = i;
            ground = aircraft->z;
            observe("-touchdown");
        }
        if (exit < 0)
            continue;
        if (i == exit + 10) {
            if (p.carrier || std::abs(p.z - t.height(p.x, p.y)) > .7)
                throw std::runtime_error("Passenger did not reach the ground");
            save("-outside", false, 0., nullptr, 1.);
            if (!river)
                return;
        }
        if (river && i == exit + 70) {
            if (!events.triggered[7] || !events.triggered[9] || aircraft->route != 41 ||
                aircraft->z < ground + 5)
                throw std::runtime_error("River aircraft failed to depart");
            observe("-departure");
            return;
        }
    }
    throw std::runtime_error("Insertion did not complete");
}
// Controlled TS02 replay. Replace two enemy redirects with the same
// group removals used in the disposable retail run. Preserve the
// clearance predicates, flight commands, radio protection and WAC.
inline Mission campFixture(Mission m) {
    auto &a = m.events.at(5).actions;
    if (m.code != "TS02" || a.at(1)[3] != 1315 || a.at(2)[3] != 1949)
        throw std::runtime_error("Unexpected camp orders");
    a[1] = {0, 2, 0, 9, -1, -1, -1, 0};
    a[2] = {0, 2, 0, 10, -1, -1, -1, 0};
    return m;
}

template <class Snapshot>
void campTransfer(Scene &scene, const Terrain &t, Player &p, Snapshot save) {
    auto &all = scene.positions();
    auto find = [&](int id) -> const Object & {
        auto it = std::find_if(all.begin(), all.end(), [&](auto &obj) { return obj.id == id; });
        if (it == all.end())
            throw std::runtime_error("Missing camp object");
        return *it;
    };
    auto &ship = find(1310);
    auto &e = scene.missionEvents();
    Player door = p;
    bool outside = false;
    for (int i = 1; i <= 2050; ++i) {
        scene.move(p, t, .1, 0, 0, 0);
        if (!p.alive)
            throw std::runtime_error("Camp transfer casualty");
        if (i == 900)
            save("-descent", false, 0., nullptr, 1.);
        if (i > 620 && i < 965 && i % 5 == 0 && !outside && scene.dismount(p, t)) {
            if (!e.triggered.at(14) || !e.completed[0] || !e.visible[1] ||
                std::abs(ship.z - t.height(ship.x, ship.y) - 3.52) > .3 || scene.reboard(p, t))
                throw std::runtime_error("Premature exit from camp flight");
            outside = true;
        }
        if (i == 965) {
            if (!outside || p.carrier || !e.life.indestructible(1317) ||
                !e.life.indestructible(2808))
                throw std::runtime_error("Missing protected radio objective");
            door = p;
            save("-camp", false, 0., nullptr, 1.);
            // Isolate the room trigger from the walk up the tower.
            p.x = -625;
            p.y = -345;
            p.z = 22.14;
        }
        if (i >= 966 && i < 990) {
            if (!e.triggered.at(15) || scene.reboard(p, t))
                throw std::runtime_error("Radio room trigger or boarding range failed");
            for (int id : {1317, 2808}) {
                if (!scene.health(id))
                    continue;
                auto &radio = find(id);
                double dx = radio.x - p.x, dy = radio.y - p.y;
                p.heading = std::atan2(dx, dy) * 57.29577951308232;
                double pitch =
                    std::atan2(radio.z + .05 * (i % 10) - p.z - p.eyeHeight(), std::hypot(dx, dy)) *
                    57.29577951308232;
                if (i == 966)
                    save("-radios", false, pitch, nullptr, 1.);
                scene.fire(t, p, pitch);
                break;
            }
        }
        if (i == 1000) {
            if (!e.triggered.at(17) || !e.completed[1] || e.triggered.at(22))
                throw std::runtime_error("Departure did not wait for the player");
            p = door;
            if (!scene.reboard(p, t) || p.carrier || scene.reboard(p, t))
                throw std::runtime_error("Cabin boarding failed");
        }
        if (i == 1100) {
            if (p.carrier != 1310 || ship.route != 20 || !e.triggered.at(23) || !e.completed[2] ||
                scene.dismount(p, t))
                throw std::runtime_error("Departure failed");
            save("-return", false, 0., nullptr, 1.);
        }
    }
    if (!e.triggered.at(26) || std::abs(ship.z - t.height(ship.x, ship.y) - 3.52) > .3 ||
        !scene.dismount(p, t))
        throw std::runtime_error("Second airfield landing failed");
    for (int i = 0; i < 10; ++i)
        scene.move(p, t, .1, 0, 0, 0);
    save("-second-landing", false, 0., nullptr, 1.);
}
} // namespace bhd
