#include "combat.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

static void scriptEffects() {
    Mission m;
    m.objects.resize(1);
    auto &o = m.objects[0];
    o.type = 1696;
    o.id = 11;
    o.group = 9;
    o.team = 2;
    o.heading = 180;
    o.y = 400;
    o.attackDistance = 10;
    Lifecycle life(m);
    Combat combat(m);
    combat.arm(0);
    Player p(m.start);
    int shots = 0;
    double error = 0;
    auto step = [&] {
        for (int i = 0; i < 80; ++i)
            combat.step(
                .05, p, {0, 0, 1.76}, m.objects, [](size_t) { return true; },
                [](int, int, Vertex, Vertex) { return true; },
                [&](int, Vertex, Vertex ray, double, bool) {
                    ++shots;
                    error += std::abs(ray.x) + std::abs(ray.z);
                    return false;
                },
                &life);
    };
    step();
    assert(!shots);
    assert(life.apply({0, 3, 41, 9, 450, -1, -1, 0}));
    assert(life.apply({0, 3, 8, 9, 100, -1, -1, 0}));
    step();
    assert(shots > 0 && error < 1.e-8);
    int aimed = shots;
    assert(life.apply({0, 21, 8, 11, 0, -1, -1, 0}));
    step();
    assert(shots > aimed && error > .001);
    int before = shots;
    assert(!life.apply({0, 21, 42, 11, 51, 50, -1, 0}));
    assert(!life.apply({0, 21, 42, 99, 50, 50, -1, 0}));
    assert(life.apply({0, 21, 42, 11, 50, 50, -1, 0}));
    step();
    assert(!combat.engaged(0) && shots == before);
    o.y = 49;
    step();
    assert(shots > before);
    before = shots;
    assert(life.apply({0, 21, 41, 11, 0, -1, -1, 0}));
    o.y = .5;
    step();
    assert(!combat.engaged(0) && shots == before && o.attackDistance == 10);
}

static void convoy() {
    Mission m;
    m.actorStart = 1;
    m.objects = {{1276, 5, 0, 10, 0, 0, "g_jeep", 4}, {1696, 15, 0, 20, 0, 180, "", 7}};
    m.objects[0].team = 1;
    m.objects[1].team = 2;
    m.objects[1].attackDistance = 50;
    Lifecycle life(m);
    Combat c(m);
    c.arm(1);
    c.setHealth(1, 175);
    assert(c.health(1) == 175);
    Player p(m.start);
    auto tick = [&] {
        c.step(
            1, p, {0, 0, 1.68}, m.objects, [](int) { return true; },
            [](int, int, Vertex, Vertex) { return true; },
            [](int, Vertex, Vertex, double, bool) { return false; }, &life);
    };
    tick();
    assert(c.target(1) == 0);
    assert(life.apply({0, 21, 44, 15, 10000, -1, -1, 0}));
    tick();
    assert(c.target(1) == 2);
    assert(life.apply({0, 21, 44, 15, 0, -1, -1, 0}));
    tick();
    assert(c.target(1) == 0);
    c.damage(1, 175);
    c.setHealth(1, 1000);
    assert(c.health(1) == 0);
}
static void humveeAcquisition() {
    // BH00 controlled contact probe. The observers face away from the
    // player and can only acquire the Humvee. Both protection states were tested.
    auto acquired = [](double distance, bool protectedHull, int order, SimulationProfile profile) {
        Mission m;
        m.profile = profile;
        m.actorStart = 1;
        m.objects = {{1226, 200, 0, distance, 0, 0, "g_jeep", 4},
                     {1698, 300, 0, 0, 0, 15, "", 40}};
        m.objects[0].team = 1;
        m.objects[0].attributes = protectedHull ? 1u << 21 : 0;
        auto &soldier = m.objects[1];
        soldier.team = 2;
        soldier.fov = 180;
        soldier.attackDistance = 140;
        Lifecycle life(m);
        if (order)
            assert(life.apply({0, 21, 44, 300, order, -1, -1, 0}));
        Combat combat(m);
        combat.arm(1);
        Player p(m.start);
        bool seen = false;
        combat.step(1., p, {0, -48, 1.7}, m.objects, [](int) { return true; },
                    [&](int, int target, Vertex, Vertex) {
                        seen |= target == 0;
                        return true;
                    }, [](int, Vertex, Vertex, double, bool) { return false; }, &life);
        assert(seen == (combat.target(1) == 0));
        return seen;
    };
    for (bool hull : {false, true}) {
        assert(acquired(40., hull, 0, SimulationProfile::Current));
        assert(!acquired(41., hull, 0, SimulationProfile::Current));
        assert(!acquired(118., hull, 0, SimulationProfile::Current));
        assert(acquired(118., hull, 200, SimulationProfile::Current));
        assert(acquired(118., hull, 0, SimulationProfile::Road));
    }
}

static void groupTargeting() {
    Mission m;
    m.actorStart = 1;
    m.objects = {{1236, 157, 0, 28, 3, 0, "h_ah6b_z", 3},
                 {1698, 109, 0, 0, 0, 0, "", 31},
                 {1744, 57, 0, 17, 0, 0, "", 7},
                 {1745, 59, 0, 20, 0, 0, "", 7},
                 {1744, 56, 0, 22, 0, 0, "", 1}};
    for (auto &o : m.objects)
        o.team = o.id == 109 ? 2 : 1;
    m.objects[1].attackDistance = 40;
    Lifecycle life(m);
    Combat c(m);
    for (int i : {1, 2, 3, 4})
        c.arm(i);
    Player p(m.start);
    p.carrier = 157;
    bool hidden = false;
    auto tick = [&] {
        c.step(
            2, p, {0, 7, 1.68}, m.objects, [&](int i) { return life.alive(m.objects[i].id); },
            [&](int, int i, Vertex, Vertex) { return !hidden || (i != 2 && i != 3); },
            [](int, Vertex, Vertex, double, bool) { return false; }, &life);
        return c.target(1);
    };
    assert(tick() == 5);
    assert(life.apply({0, 48, 0, 31, 3, -1, -1, 0}));
    assert(tick() == 0); // explicitly ordered player aircraft
    assert(life.apply({0, 48, 0, 31, 7, -1, -1, 0}));
    assert(tick() == 2);
    hidden = true;
    assert(tick() == 5); // priority permits a visible fallback
    hidden = false;
    assert(tick() == 2);
    assert(life.apply({0, 49, 0, 31, 7, -1, -1, 0}));
    hidden = true;
    assert(tick() == -1); // exclusive forbids the same fallback
    hidden = false;
    assert(life.kill(57) && tick() == 3);
    m.objects[3].y = 50;
    assert(tick() == -1);
    assert(life.apply({0, 49, 0, 31, 1, -1, -1, 0}));
    assert(tick() == 5); // local player and the authored group 1 squad
    p.alive = false;
    assert(tick() == 4);
    assert(life.apply({0, 49, 0, 31, 0, -1, -1, 0}));
    m.objects[3].y = 20;
    assert(tick() == 3);
}

static void launcherCadence(SimulationProfile profile) {
    Mission m;
    m.profile = profile;
    bool current = profile == SimulationProfile::Current;
    m.objects = {{1698, 109, 0, 0, 0, 0, "", 31}};
    auto &gunner = m.objects.front();
    gunner.team = 2;
    gunner.attackDistance = 200;
    Player p(m.start);
    Combat c(m);
    c.arm(0);
    int last = -1000, shots = 0;
    for (int tick = 0; tick < (current ? 1080 : 240); ++tick) {
        c.step(
            .05, p, {0, 30, 1.68}, m.objects, [](int) { return true; },
            [&](int, int, Vertex, Vertex) { return !current || tick < 100 || tick > 200; },
            [&](int, Vertex, Vertex, double, bool) {
                if (current && !shots)
                    assert(tick >= 32 && tick <= 48);
                if (shots && current)
                    assert(tick - last >= 480 && tick - last <= 481);
                if (shots && !current)
                    assert(tick - last >= 100);
                ++shots;
                last = tick;
                return false;
            });
    }
    assert(shots == 3 && p.health == 100);
}
// Keep the installed SSN orders and teams. Use controlled sight lines and
// positions so the player is closer than the requested carrier.
static void vehicleOrder(const Mission &m, size_t event, int ssn, int carrier) {
    auto index = [&](int id) {
        auto it = std::find_if(m.objects.begin(), m.objects.end(), [id](auto &o) { return o.id == id; });
        assert(it != m.objects.end());
        return size_t(it - m.objects.begin());
    };
    const auto &actions = m.events.at(event).actions;
    Record command{0, 21, 44, ssn, carrier, -1, -1, 0};
    assert(std::find(actions.begin(), actions.end(), command) != actions.end());
    auto shooter = index(ssn), vehicle = index(carrier);
    assert(shooter >= m.actorStart && vehicle < m.actorStart);
    auto objects = m.objects;
    auto &o = objects[shooter];
    auto &v = objects[vehicle];
    assert(o.team == 2 && v.team == 1);
    o.x = o.y = o.z = o.heading = 0;
    o.attackDistance = 50;
    v.x = 0;
    v.y = 30;
    v.z = 5;
    Combat combat(m);
    combat.arm(shooter);
    Lifecycle life(m);
    Player p(m.start);
    p.carrier = carrier;
    bool blocked = false;
    auto tick = [&] {
        combat.step(2, p, {0, 10, 1.68}, objects,
                    [&](int i) { return life.alive(objects[i].id); },
                    [&](int, int i, Vertex, Vertex) { return !blocked || i != int(vehicle); },
                    [](int, Vertex, Vertex, double, bool) { return false; }, &life);
        return combat.target(shooter);
    };
    int player = int(objects.size());
    assert(tick() == player);
    assert(life.apply(command));
    assert(tick() == int(vehicle));
    blocked = true;
    assert(tick() == player);
    blocked = false;
    v.y = 60;
    assert(tick() == player);
    v.y = 30;
    v.team = o.team;
    assert(tick() == player);
    v.team = 1;
    assert(tick() == int(vehicle));
    assert(life.apply({0, 21, 44, ssn, 0, -1, -1, 0}));
    assert(tick() == player);
}

int main(int argc, char **argv) {
    if (argc == 2) {
        vehicleOrder(load(argv[1], "BH01"), 15, 140, 5);
        auto pipeline = load(argv[1], "TS09");
        // SSN 58 is a vehicle. This fixture covers the two infantry orders.
        for (int shooter : {39, 25})
            vehicleOrder(pipeline, 47, shooter, 60);
    }
    launcherCadence(SimulationProfile::Current);
    launcherCadence(SimulationProfile::Acquisition);
    groupTargeting();
    humveeAcquisition();
    convoy();
    scriptEffects();
    Mission m;
    m.objects.resize(2);
    m.actorStart = 1;
    auto &o = m.objects[1];
    o.id = 42;
    o.y = 5;
    o.team = 2;
    o.attackDistance = 50;
    Player p(m.start);
    Combat c(m);
    bool active = true, clear = true;
    int shots = 0;
    auto step = [&](int ticks) {
        for (int j = 0; j < ticks; j++)
            c.step(
                .05, p, {0, 0, 1.68}, m.objects, [&](int) { return active; },
                [&](int i, int target, Vertex, Vertex) {
                    assert(i == 1 && target == 2);
                    return clear;
                },
                [&](int i, Vertex, Vertex ray, double distance, bool hit) {
                    assert(i == 1 && std::abs(dot(ray, ray) - 1) < 1e-8 && distance > 5 &&
                           distance < 5.01 && hit);
                    shots++;
                    return true;
                });
    };
    step(50);
    c.arm(1);
    step(50);
    assert(!shots);
    o.heading = 180;
    active = false;
    step(50);
    active = true;
    clear = false;
    step(50);
    clear = true;
    o.attackDistance = 4;
    step(50);
    assert(!shots && p.health == 100);
    o.attackDistance = 50;
    for (int i = 0; i < 50 && !shots; i++)
        step(1);
    assert(shots == 1 && c.firing(1) && p.health == 82 && p.hurt > 0 && p.hurtHeading == 0);
    step(150);
    assert(!p.alive && !p.health && shots == 6 && !c.firing(1));
    p = Player(m.start);
    assert(!c.damage(0, 100) && !c.damage(1, 34) && c.health(1) == 66);
    assert(c.damage(1, 80) && !c.damage(1, 1));
    step(100);
    assert(p.health == 100 && shots == 6);
    std::cout << "Combat perception, damage and death passed\n";
}
