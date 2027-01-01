#include "events.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

static void engagementOrders() {
    Mission m;
    m.objects.resize(2);
    for (int i = 0; i < 2; ++i) {
        auto &o = m.objects[i];
        o.type = 1696;
        o.id = 81 + i;
        o.group = 7;
    }
    // Group defaults followed by an override on just one guard.
    m.events = {{{}, {{0, 3, 8, 7, 0, -1, -1, 0}, {0, 3, 41, 7, 450, -1, -1, 0},
                      {0, 21, 8, 82, 100, -1, -1, 0}, {0, 21, 41, 82, 0, -1, -1, 0}}},
                {{}, {{0, 3, 41, 7, 120, -1, -1, 0}, {0, 21, 8, 81, 101, -1, -1, 0}}}};
    EventRuntime events(m);
    const auto &life = events.life;
    assert(life.find(81)->accuracy == -1 && life.find(82)->attackDistance == -1);
    events.step(0, Player(m.start));
    assert(events.triggered[0] && !events.implemented[1]);
    assert(life.find(81)->accuracy == 0 && life.find(81)->attackDistance == 450);
    assert(life.find(82)->accuracy == 100 && life.find(82)->attackDistance == 0);
    assert(!life.supports({0, 3, 8, 7, -1, -1, -1, 0}));
    assert(!life.supports({0, 3, 41, 7, 451, -1, -1, 0}));
    assert(!life.supports({0, 21, 41, 82, -1, -1, -1, 0}));
    assert(!life.supports({0, 21, 8, 81, 50, 1, -1, 0}));
    assert(!life.supports({0, 3, 8, 8, 50, -1, -1, 0}));
}

static void gunshipOrders() {
    Mission m;
    m.objects = {{1232, 10, 0, 0, 0, 0, "", 6}, {1232, 11, 0, 0, 0, 0, "", 6}};
    Lifecycle life(m);
    Record angle{0, 3, 46, 6, -4, -1, -1, 0};
    Record fire{0, 3, 45, 6, 1, -1, -1, 0};
    assert(life.apply(angle) && life.apply(fire));
    for (int id : {10, 11})
        assert(life.find(id)->firing && life.find(id)->firingAngle == -4);
    assert(!life.apply({0, 3, 46, 6, -91, -1, -1, 0}));
    assert(!life.apply({0, 3, 45, 6, 2, -1, -1, 0}));
    assert(life.apply({0, 3, 45, 6, 0, -1, -1, 0}));
    assert(!life.find(10)->firing && !life.find(11)->firing);
    life.reserveGroup(9);
    assert(!life.supports({0, 3, 45, 9, 1, -1, -1, 0}));
    m.profile = SimulationProfile::Squad;
    assert(!Lifecycle(m).supports(fire) && !Lifecycle(m).supports(angle));
    m.profile = SimulationProfile::Current;
    m.objects.back().type = 6305;
    Lifecycle mixed(m);
    assert(!mixed.apply(fire) && !mixed.apply(angle) && !mixed.find(10)->firing);
}

static void groupOrders() {
    Mission m;
    m.objects = {{1696, 10, 0, 0, 0, 0, "", 31}, {1696, 11, 0, 0, 0, 0, "", 31},
                 {1744, 22, 0, 0, 0, 0, "", 3}};
    Lifecycle life(m);
    assert(life.apply({0, 48, 0, 31, 3, -1, -1, 0}));
    for (int id : {10, 11})
        assert(life.find(id)->targetGroup == 3 && !life.find(id)->exclusive);
    assert(life.apply({0, 49, 0, 31, 1, -1, -1, 0}));
    assert(life.find(11)->targetGroup == 1 && life.find(11)->exclusive);
    assert(!life.find(22)->targetGroup);
    assert(!life.apply({0, 48, 0, 31, 0, -1, -1, 0}));
    assert(!life.apply({0, 49, 0, 31, 9, -1, -1, 0}));
    assert(!life.apply({0, 49, 0, 1, 3, -1, -1, 0}));
    assert(!life.apply({0, 48, 1, 31, 3, -1, -1, 0}));
    assert(!life.apply({0, 48, 0, 31, 3, 1, -1, 0}));
    assert(life.find(11)->exclusive && life.find(11)->targetGroup == 1);
    assert(life.apply({0, 49, 0, 31, 0, -1, -1, 0}));
    assert(!life.find(11)->exclusive && !life.find(11)->targetGroup);
    m.objects.push_back(m.objects.back());
    assert(!Lifecycle(m).supports({0, 48, 0, 31, 3, -1, -1, 0}));
}

static void retailOrders(const std::filesystem::path &root) {
    {
        auto alley = load(root, "BH04");
        EventRuntime runtime(alley);
        assert(runtime.implemented[64]);
        for (int id : {1063, 1062, 808, 810, 4346, 4360, 4362})
            assert(runtime.life.kill(id));
        runtime.step(1.99, Player(alley.start));
        assert(!runtime.triggered[64]);
        runtime.step(.01, Player(alley.start));
        assert(runtime.triggered[64] && runtime.visible[3] && runtime.variables.at(1) == 1);
        for (int id : {4661, 4662, 4664}) {
            const auto *unit = runtime.life.find(id);
            assert(unit && unit->exclusive && unit->directOrder && unit->target == 10000);
        }
    }
    auto m = load(root, "BH11");
    EventRuntime events(m);
    auto &life = events.life;
    assert(events.implemented[4] && events.implemented[14]);
    // Event 4 is gated by group 9 entering area 20. At route 14 point 3,
    // event 14 switches the insertion team and redirects hostile fire.
    bool reached = false;
    EventRuntime::Movement movement{m.objects, [&](size_t i, int route, int n) {
                                        return reached && m.objects[i].id == 90 &&
                                               route == 14 && n == 3;
                                    }};
    movement.issue = [](const auto &) { return true; };
    for (auto &a : m.areas)
        if (a[0] == 20)
            for (auto &o : m.objects)
                if (o.id == 90) {
                    o.x = (double(a[1]) + a[2]) / 131072;
                    o.y = (double(a[3]) + a[4]) / 131072;
                }
    events.step(.1, Player(m.start), &movement);
    assert(events.triggered[4] && !events.triggered[14]);
    assert(!life.blind(109) && life.find(109)->targetGroup == 3 && !life.find(109)->exclusive);
    reached = true;
    events.step(.1, Player(m.start), &movement);
    assert(events.triggered[14]);
    assert(life.find(57)->team == 1);
    for (int id : {56, 58, 61})
        assert(life.find(id)->targetGroup == 20 && life.find(id)->exclusive && !life.blind(id));
    assert(life.find(108)->targetGroup == 7 && life.find(108)->exclusive && !life.blind(108));
}

static void antiAircraftGun() {
    Mission m;
    m.objects.resize(1);
    auto &gun = m.objects.front();
    gun.type = 6334;
    gun.id = 834;
    Lifecycle current(m);
    assert(current.damageStructure(gun.id, 99) && current.alive(gun.id));
    assert(current.damageStructure(gun.id, 1) && !current.alive(gun.id));
    assert(!current.damageStructure(gun.id, 100));

    m.profile = SimulationProfile::Patrol;
    Lifecycle old(m);
    assert(!old.damageStructure(gun.id, 100) && old.alive(gun.id));
    m.profile = SimulationProfile::Current;
    gun.attributes = 1u << 21;
    Lifecycle protectedGun(m);
    assert(!protectedGun.damageStructure(gun.id, 100) && protectedGun.alive(gun.id));
}

static void garageTargets() {
    Mission m;
    for (int type : {2119, 2120, 2135}) {
        m.objects = {{type, 50, 0, 0, 0, 0, "", 56}};
        m.objects.front().attributes = 1u << 21;
        Lifecycle life(m);
        assert(!life.damageStructure(50, 150));
        assert(life.apply({0, 3, 43, 56, 0, -1, -1, 0}));
        assert(life.damageStructure(50, 99) && life.alive(50));
        assert(life.damageStructure(50, 1) && !life.alive(50));
        auto legacy = m;
        legacy.profile = SimulationProfile::Patrol;
        legacy.objects.front().attributes = 0;
        assert(!Lifecycle(legacy).damageStructure(50, 150));
    }
}

int main(int argc, char **argv) {
    garageTargets();
    antiAircraftGun();
    engagementOrders();
    gunshipOrders();
    groupOrders();
    Mission m;
    Player p(m.start);
    Object a;
    a.type = 1696;
    a.id = 23;
    a.group = 5;
    a.attributes = 1;
    Object b = a;
    b.id = 24;
    b.attributes = 2 | (1u << 21);
    m.objects = {a, b};
    Record destroyed{0, 1, 4, 5, -1, -1, -1, 0};
    Record alive{0, 1, 5, 5, -1, -1, -1, 0};
    Record lost{0, 1, 6, 5, 1, -1, -1, 0};
    Record objective{0, 14, 0, 4, -1, -1, -1, 0};
    Record unprotect{0, 21, 43, 24, 0, -1, -1, 0};
    Record kill{0, 20, 0, 24, -1, -1, -1, 0};
    m.events = {{{lost}, {unprotect, kill}}, {{destroyed}, {objective}}};
    EventRuntime ev(m);
    auto &life = ev.life;
    assert(life.blind(23) && life.find(24)->guarding && life.indestructible(24));
    assert(life.apply({0, 3, 15, 5, 0, -1, -1, 0}) && !life.blind(23));
    assert(life.apply({0, 3, 5, 5, -1, -1, -1, 0}));
    assert(life.find(23)->alert == Lifecycle::Alert::Red);
    assert(!life.kill(24) && life.alive(24));
    assert(!life.matches({1, 2, 4, 57, -1, -1, -1, 0}, p));
    assert(!life.matches({1, 1, 4, 7, -1, -1, -1, 0}, p));
    assert(!life.accepts({0, 2, 6, 23, 1, -1, -1, 0}));
    assert(life.matches({0, 2, 5, 10000, -1, -1, -1, 0}, p));
    assert(life.kill(23) && life.active(23) && !life.alive(23));
    assert(life.matches(lost, p) && life.matches(alive, p) && !life.matches(destroyed, p));
    ev.step(.1, p);
    assert(ev.completed[3] && life.matches(destroyed, p));
    assert(life.apply({0, 22, 0, 23, -1, -1, -1, 0}));
    assert(life.known(23) && !life.active(23) && !life.matches(destroyed, p));
    assert(!life.matches({1, 2, 5, 23, -1, -1, -1, 0}, p));
    m.objects[0].attributes = 0x10;
    m.objects[0].removeIfLess = 2;
    m.objects[1].attributes = 0x20;
    m.objects[1].removeIfMore = 2;
    assert(!Lifecycle(m, 1).active(23) && Lifecycle(m, 2).active(23));
    assert(Lifecycle(m, 2).active(24) && !Lifecycle(m, 3).active(24));
    m.objects.push_back(a);
    Lifecycle duplicate(m);
    assert(!duplicate.known(23) && !duplicate.accepts(alive));
    if (argc > 1) {
        retailOrders(argv[1]);
        size_t actors = 0, orders = 0;
        for (auto &code : catalog(argv[1])) {
            auto mission = load(argv[1], code);
            Lifecycle roster(mission);
            for (const auto &event : mission.events)
                for (const auto &a : event.actions) {
                    if ((a[1] != 3 && a[1] != 21) || (a[2] != 8 && a[2] != 41))
                        continue;
                    if (!roster.apply(a)) {
                        // TS01 addresses group 1 without any AI members.
                        assert(code == "TS01" && a[1] == 3 && a[2] == 41 && a[3] == 1);
                        continue;
                    }
                    ++orders;
                    bool found = false;
                    for (const auto &o : mission.objects) {
                        if ((a[1] == 3 ? o.group : o.id) != a[3] || !roster.known(o.id))
                            continue;
                        const auto *unit = roster.find(o.id);
                        assert((a[2] == 8 ? unit->accuracy : unit->attackDistance) == a[4]);
                        found = true;
                    }
                    assert(found);
                }
            for (size_t i = mission.actorStart; i < mission.objects.size(); ++i) {
                const auto &o = mission.objects[i];
                assert(roster.known(o.id));
                assert(roster.blind(o.id) == bool(o.attributes & 1));
                assert(roster.indestructible(o.id) == bool(o.attributes & (1u << 21)));
                ++actors;
            }
        }
        assert(orders > 0);
        std::cout << actors << " actor states and " << orders << " engagement orders checked\n";
    }
}
