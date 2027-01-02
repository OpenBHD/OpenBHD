#include "combat.hpp"
#include "gameplay.hpp"
#include <cassert>
#include <iostream>
#include <map>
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

static void individualTargeting() {
    Mission m;
    m.actorStart = 1;
    m.objects = {{1276, 1821, 0, 25, 0, 0, "G_Jeep"},
                 {6270, 2482, 0, 0, 0, 0, "", 31},
                 {1744, 57, 0, 17, 0, 0, "", 7},
                 {1745, 59, 0, 20, 0, 0, "", 7}};
    for (auto &o : m.objects)
        o.team = o.id == 2482 ? 2 : 1;
    m.objects[1].attackDistance = 40;
    Lifecycle life(m);
    Combat combat(m);
    for (int i : {1, 2, 3})
        combat.arm(i);
    Player p(m.start), guest(m.start);
    std::vector<Player *> squad{&p, &guest};
    guest.y = 7;
    int hidden = -1;
    auto tick = [&] {
        combat.step(
            2, p, {0, 8, 1.68}, m.objects, [&](int i) { return life.alive(m.objects[i].id); },
            [&](int, int id, Vertex, Vertex) { return id != hidden; },
            [](int, Vertex, Vertex, double, bool) { return false; }, &life, &squad);
        return combat.target(1);
    };
    auto order = [&](int kind, int id) {
        assert(life.apply({0, kind, 0, kind >= 46 ? 31 : 2482, id, -1, -1, 0}));
    };
    assert(tick() == 4);
    auto marked = m;
    marked.objects.push_back({6001, 1, 0, 0, 0, 0, ""});
    life = Lifecycle(marked);
    order(47, 1);
    assert(!life.known(1) && tick() == -1);
    order(47, 10000);
    assert(tick() == 4);
    marked.objects.push_back(marked.objects.back());
    const Record markerOrder{0, 47, 0, 31, 1, -1, -1, 0};
    assert(!Lifecycle(marked).supports(markerOrder));
    marked.objects.back().type = 6005;
    assert(!Lifecycle(marked).supports(markerOrder));
    order(42, 1821);
    assert(tick() == 0);
    hidden = 0;
    assert(tick() == 4);
    order(43, 1821);
    assert(tick() == -1);
    hidden = -1;
    assert(tick() == 0);
    order(44, 7);
    assert(tick() == 2);
    order(45, 7);
    hidden = 2;
    assert(tick() == 3);
    order(46, 57);
    assert(tick() == 4);
    hidden = -1;
    assert(tick() == 2);
    order(47, 57);
    assert(life.kill(57) && tick() == -1);
    order(43, 10000);
    p.alive = false;
    assert(tick() == 4);
    guest.alive = false;
    assert(tick() == -1);
    order(48, 7);
    assert(tick() == 3 && !life.find(2482)->directOrder);
    assert(!life.apply({0, 42, 0, 2482, 999, -1, -1, 0}));
    assert(!life.apply({0, 47, 0, 31, 57, 0, -1, 0}));
    assert(!life.apply({0, 43, 0, 1821, 57, -1, -1, 0}));
    m.profile = SimulationProfile::Squad;
    assert(!Lifecycle(m).supports({0, 43, 0, 2482, 10000, -1, -1, 0}));
    m.profile = SimulationProfile::Current;
    m.objects.push_back(m.objects[1]);
    assert(!Lifecycle(m).supports({0, 47, 0, 31, 10000, -1, -1, 0}));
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
static void aircraftOrders() {
    Mission m;
    m.actorStart = 2;
    m.objects.resize(3);
    for (int i = 0; i < 3; ++i) {
        auto &o = m.objects[i];
        o.id = 100 + i;
        o.type = i == 2 ? 6305 : 1272;
        o.group = i + 1;
        o.team = i == 2 ? 2 : 1;
        o.y = i == 2 ? 0 : 60 + i * 35;
        o.z = i == 2 ? 0 : 25;
        o.attackDistance = 180;
        o.fov = 36;
    }
    Player p(m.start);
    auto acquire = [&](int flag, int requested) {
        Lifecycle life(m);
        Combat combat(m);
        combat.arm(2);
        if (flag >= 0)
            assert(life.apply({0, 3, 45, 3, flag, -1, -1, 0}));
        if (requested)
            assert(life.apply({0, 3, 44, 3, requested, -1, -1, 0}));
        int fired = 0;
        for (int i = 0; i < 80; ++i)
            combat.step(
                .05, p, {300, 0, 0}, m.objects, [](size_t) { return true; },
                [](int, int, Vertex, Vertex) { return true; },
                [&](int, Vertex, Vertex, double, bool) {
                    ++fired;
                    return false;
                }, &life);
        assert(bool(fired) == (combat.target(2) >= 0));
        return combat.target(2);
    };
    assert(acquire(-1, 0) == 0);
    assert(acquire(0, 101) == 1);
    assert(acquire(1, 101) == 1);
    m.objects[1].y = 200;
    assert(acquire(1, 101) == 0);
    m.objects[0].group = 3;
    assert(!Lifecycle(m).supports({0, 3, 45, 3, 1, -1, -1, 0}));
    m.objects[0].type = 6274;
    Lifecycle mixed(m);
    assert(mixed.apply({0, 3, 45, 3, 1, -1, -1, 0}));
    assert(!mixed.find(100)->firing && mixed.find(102)->firing);
    assert(!mixed.apply({0, 3, 45, 3, 2, -1, -1, 0}));
    m.objects[1].y = 95;
    m.objects[2].type = 1696;
    assert(acquire(-1, 101) == -1);
    m.objects[2].type = 6305;
    m.profile = SimulationProfile::Squad;
    assert(acquire(-1, 101) == -1);
}

static void alleyTarget() {
    Mission m;
    m.actorStart = 1;
    m.objects = {{4300, 4577, 0, 30, 3, 0, ""},
                 {1697, 4576, 0, 0, 0, 0, ""}};
    m.objects[0].attributes = 1u << 21;
    m.objects[1].team = 2;
    m.objects[1].attackDistance = 90;
    Record target{0, 43, 0, 4576, 4577, -1, -1, 0};
    for (bool flag : {false, true}) {
        m.objects[0].team = 0;
        Lifecycle life(m);
        Combat combat(m);
        combat.arm(1);
        Player p(m.start);
        assert(life.apply(target));
        if (flag)
            assert(life.apply({0, 21, 45, 4576, 1, -1, -1, 0}));
        assert(life.find(4576)->firing == flag);
        int fired = 0;
        auto step = [&] {
            for (int i = 0; i < 80; ++i)
                combat.step(
                    .05, p, {1, 10, 1}, m.objects, [&](size_t j) { return life.alive(m.objects[j].id); },
                    [](int, int, Vertex, Vertex) { return true; },
                    [&](int, Vertex, Vertex, double, bool player) {
                        assert(!player && combat.target(1) == 0);
                        ++fired;
                        return false;
                    }, &life);
        };
        step();
        assert(!fired);
        assert(life.apply({0, 24, 0, 4577, 1, -1, -1, 0}));
        m.objects[0].team = life.find(4577)->team;
        step();
        assert(fired);
        int count = fired;
        assert(life.apply({0, 20, 0, 4576, -1, -1, -1, 0}));
        step();
        assert(fired == count);
    }
    m.objects[0].attributes = 0;
    assert(!Lifecycle(m).supports(target));
    m.objects[0].attributes = 1u << 21;
    m.profile = SimulationProfile::Squad;
    assert(!Lifecycle(m).supports(target));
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

static void retailDamage() {
    Mission map;
    map.objects.resize(1);
    for (auto [type, hp] : std::map<int, int>{{1656, 250}, {1696, 40}, {1704, 40}, {1709, 300},
                                               {1711, 2}, {1752, 500}, {4514, 500}, {6201, 450},
                                               {6237, 2}, {9900, 100}}) {
        map.objects[0].type = type;
        map.legacyDamage = false;
        Combat current(map);
        assert(current.health(0) == hp);
        assert(current.damage(0, hp) && !current.damage(0, 1));
        map.legacyDamage = true;
        assert(Combat(map).health(0) == 100);
    }
    for (const auto name : {"WPN_CAR15AUTO", "WPN_CAR15M203AUTO", "WPN_G36AUTO",
                            "WPN_M249SAW", "WPN_M16BURST", "WPN_M16M203BURST"})
        assert(rifleProfile(name).actorDamage() == 51);
    assert(rifleProfile("wpn_mp5").actorDamage() == 40);
    assert(rifleProfile("WPN_M21").actorDamage() == 105);
    assert(rifleProfile("WPN_Barret").actorDamage() == 451);
    assert(rifleProfile("WPN_M60").actorDamage() == 115);
    assert(rifleProfile("WPN_G3AUTO").actorDamage() == 115);
}

int main(int argc, char **argv) {
    retailDamage();
    if (argc == 2) {
        vehicleOrder(load(argv[1], "BH01"), 15, 140, 5);
        auto pipeline = load(argv[1], "TS09");
        // SSN 58 is a vehicle. This fixture covers the two infantry orders.
        for (int shooter : {39, 25})
            vehicleOrder(pipeline, 47, shooter, 60);
    }
    alleyTarget();
    aircraftOrders();
    launcherCadence(SimulationProfile::Current);
    launcherCadence(SimulationProfile::Acquisition);
    groupTargeting();
    individualTargeting();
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
