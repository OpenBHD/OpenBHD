#include "events.hpp"
#include "wac.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace bhd;
static void startupClock() {
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    for (auto [count, width] : {std::pair{53, 15}, {60, 16}, {181, 47}}) {
        Mission m;
        m.batchedStartup = true;
        m.events.resize(count);
        for (auto &e : m.events) {
            e.actions.push_back(mark);
            e.delay = 64 * 65536;
        }
        EventRuntime runtime(m);
        Player p(m.start);
        runtime.step(79. / 62, p);
        assert(!runtime.fired && runtime.latched(0));
        for (int i = 1; i <= 4; ++i) {
            runtime.step((i == 1 ? 1 : 16) / 62., p);
            for (int j = 0; j < count; ++j)
                assert(runtime.triggered[j] == (j < i * width));
        }
        m.batchedStartup = false;
        EventRuntime legacy(m);
        legacy.step(1., p);
        assert(legacy.fired == size_t(count));
    }
    for (int spacing : {11, 16}) {
        Mission m;
        m.batchedStartup = true;
        m.events.resize(1);
        for (int i = 1; i <= 60; ++i) {
            int source = int(m.events.size());
            m.events.push_back({{}, {{0, 5, 1, i, 2, -1, -1, 0}}, 0, 0, i * spacing * 65536});
            m.events.push_back({{{0, 3, 0, source, -1, -1, -1, 0}}, {mark}});
            m.events.push_back({{{0, 4, 1, i, 2, -1, -1, 0}}, {mark}});
        }
        for (int hz : {32, 62, 64, 125}) {
            EventRuntime runtime(m);
            Player p(m.start);
            double elapsed = 0;
            auto snapshot = [&](int tick, int pairs) {
                double at = tick / 62.;
                while (elapsed < at) {
                    double dt = std::min(at - elapsed, 1. / hz);
                    runtime.step(dt, p);
                    elapsed += dt;
                }
                for (int i = 1; i <= 60; ++i) {
                    assert(runtime.latched(i * 3 - 2));
                    assert(runtime.triggered[i * 3 - 1] == (i <= pairs));
                    assert(runtime.triggered[i * 3] == (i <= pairs));
                }
            };
            if (spacing == 16) {
                snapshot(191, 8);
                snapshot(388, 20);
                snapshot(648, 36);
                snapshot(1327, 60);
            } else {
                snapshot(221, 15);
                snapshot(471, 34);
                snapshot(1246, 60);
            }
        }
    }
}

static void manualPickup() {
    Mission m;
    m.objects = {{2181, 925, 0, 0, 0, 0, "", 18}, {2181, 926, 5, 0, 0, 0, "", 19}};
    m.actorStart = 2;
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    for (int group : {18, 19, 20})
        for (int negate : {0, 1})
            m.events.push_back({{{negate, 2, 11, 10000, group, -1, -1, 0}}, {mark}});
    m.events.push_back({{{0, 2, 11, 10000, 18, -1, -1, 0},
                         {0, 4, 1, 77, 1, -1, -1, 0}}, {mark}});
    Player p(m.start), peer(m.start);
    EventRuntime e(m);
    EventRuntime::Movement movement{m.objects, {}};
    e.members = {&p, &peer};
    p.x = 1;
    peer.x = .75;
    peer.carrier = 7;
    e.step(0, p, &movement);
    assert(e.unsupported == 2 && e.triggered[1] && e.triggered[3] && !e.triggered[5]);
    peer.carrier = 0;
    peer.alive = false;
    e.step(.1, p, &movement);
    peer.alive = true;
    peer.z = 3;
    e.step(.1, p, &movement);
    assert(e.life.active(925) && !e.triggered[0]);
    peer.z = 0;
    e.step(.1, p, &movement);
    assert(!e.life.active(925) && e.triggered[0] && !e.triggered[6]);
    peer.x = p.x = 5;
    e.variables[77] = 1;
    e.step(.1, p, &movement);
    assert(e.triggered[6] && e.life.active(926) && !e.triggered[2]);
    m.objects[1].group = 18;
    assert(!EventRuntime(m).implemented[1]);
    m.objects[1].group = 19;
    m.objects[0].type = 2042;
    assert(!EventRuntime(m).implemented[1]);
}

static void startupProbe() {
    Mission m;
    const int second = 4194304;
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    const Record changed{0, 4, 1, 88, 1, -1, -1, 0};
    const Record initial{0, 4, 1, 88, 0, -1, -1, 0};
    const Record after{0, 3, 0, 4, -1, -1, -1, 0};
    m.events = {{{changed}, {mark}, 2}, {{changed}, {mark}},
                {{initial}, {mark}, 2}, {{initial}, {mark}},
                {{}, {{0, 5, 1, 88, 1, -1, -1, 0}}, 0, 0, 10 * second},
                {{after}, {mark}, 2}, {{after}, {mark}},
                {{initial}, {mark}, 2, 0, 12 * second},
                {{initial}, {mark}, 2, second},
                {{{0, 3, 0, 99, -1, -1, -1, 0}}, {mark}, 2}};
    Player p(m.start);
    EventRuntime e(m);
    assert(e.unsupported == 2 && !e.implemented[8] && !e.implemented[9]);
    e.step(0, p);
    assert(!e.latched(0) && !e.latched(1) && e.triggered[2] && e.triggered[3]);
    assert(!e.latched(5) && !e.latched(6) && e.latched(7) && !e.triggered[7]);
    e.step(10, p);
    e.step(2, p);
    assert(!e.latched(0) && e.triggered[1] && e.triggered[4]);
    assert(!e.latched(5) && e.triggered[6] && e.triggered[7]);
    EventRuntime large(m);
    large.step(12, p);
    large.step(0, p); // Revisit ordinary listeners earlier in file order.
    assert(large.triggered == e.triggered);
    m.profile = SimulationProfile::Squad;
    EventRuntime previous(m);
    assert(!previous.implemented[0] && !previous.implemented[2]);
}

static void flagProbe() {
    // Same operands as the disposable BH00 probe. The OR connector
    // belongs to the left operand and bit 0 negates its predicate.
    Mission m;
    auto cond = [](int flag, bool value) {
        return Record{flag, 4, 1, 88, !value, -1, -1, 0};
    };
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    for (bool a : {false, true})
        for (bool b : {false, true})
            m.events.push_back({{cond(3, a), cond(0, b)}, {mark}});
    m.events.push_back({{}, {{0, 7, 0, 0, 0, -1, -1, 0}}, 0, 0, 30 * 4194304});
    m.events.push_back({{}, {{0, 1, 0, 57, 0, -1, -1, 0}}});
    for (int i : {4, 5})
        m.events.push_back({{{0, 3, 0, i, -1, -1, -1, 0}}, {mark}});
    m.events.push_back({{cond(4, true)}, {mark}});
    m.events.push_back({{}, {{0, 7, 0, 0, 1, -1, -1, 0}}});
    m.events.push_back({{}, {{0, 1, 0, 57, 7, -1, -1, 0}}});
    EventRuntime e(m);
    Player p(m.start);
    e.step(3, p);
    assert(e.unsupported == 3);
    assert(e.triggered[0] && e.triggered[1] && !e.triggered[2] && e.triggered[3]);
    assert(e.latched(4) && !e.triggered[4] && !e.triggered[6]);
    assert(e.triggered[5] && e.triggered[7]);
    e.step(27, p);
    assert(e.triggered[4] && e.triggered[6] && e.dialogueRequests.empty());
}

static void harborOutcome(const Mission &m) {
    // Isolate the extraction and failure rules with controlled prerequisites.
    auto area = std::find_if(m.areas.begin(), m.areas.end(), [](const Record &a) {
        return a[0] == 10;
    });
    assert(area != m.areas.end());
    for (int missing : {0, 1, 2, 3}) {
        Player p(m.start);
        EventRuntime e(m);
        assert(!e.unsupported);
        e.step(0, p);
        if (missing != 1)
            e.triggered[10] = true;
        if (missing != 2) {
            p.x = (double((*area)[1]) + (*area)[2]) / 131072;
            p.y = (double((*area)[3]) + (*area)[4]) / 131072;
            p.z = (double((*area)[5]) + (*area)[6]) / 131072;
        }
        if (missing == 3)
            assert(e.life.apply({0, 2, 0, 17, -1, -1, -1, 0}));
        e.step(0, p);
        assert(e.triggered[15] == !missing && e.completed[5] == !missing);
        assert(e.result == (missing ? EventRuntime::Result::Running : EventRuntime::Result::BlueWin));
    }
    Player p(m.start);
    EventRuntime lost(m);
    lost.step(0, p);
    lost.variables[1] = 1;
    lost.step(1.99, p);
    assert(lost.latched(19) && lost.result == EventRuntime::Result::Running);
    lost.step(.01, p);
    assert(lost.triggered[19] && lost.result == EventRuntime::Result::RedWin);
}

static void radioAidid(const Mission &m) {
    EventRuntime events(m);
    assert(!events.unsupported && events.implemented[156] && events.implemented[178]);
    Player p(m.start);
    auto enter = [&](int id) {
        auto it = std::find_if(m.areas.begin(), m.areas.end(), [&](const Record &a) { return a[0] == id; });
        assert(it != m.areas.end());
        p.x = (double((*it)[1]) + (*it)[2]) / 131072;
        p.y = (double((*it)[3]) + (*it)[4]) / 131072;
        p.z = (double((*it)[5]) + (*it)[6]) / 131072;
    };
    // Supply the previous four milestones to isolate the extraction order.
    for (int i : {97, 136, 152, 153})
        events.triggered[i] = true;
    enter(30);
    bool dispatched = false;
    EventRuntime::Movement motion{m.objects, [](size_t, int, int) { return false; }};
    motion.issue = [&](const auto &batch) {
        for (auto &c : batch)
            if (c.id == 3159 && c.route == 39 && c.point == 0)
                dispatched = true;
        return true;
    };
    events.step(.99, p, &motion);
    assert(events.completed[4] && events.triggered[155] && !dispatched);
    assert(events.latched(156) && events.result == EventRuntime::Result::Running);
    events.step(.01, p, &motion);
    assert(events.result == EventRuntime::Result::BlueWin && dispatched);
    assert(events.variables.at(3) == 1 && events.closingRequests == std::vector<int>{15});

    EventRuntime lost(m);
    p = Player(m.start);
    for (int id : {633, 634})
        assert(lost.life.kill(id));
    lost.step(3, p);
    assert(!lost.latched(178));
    assert(lost.life.kill(635));
    lost.step(1.99, p);
    assert(!lost.failed[0] && lost.latched(178));
    lost.step(.01, p);
    assert(lost.failed[0] && lost.result == EventRuntime::Result::RedWin);
    assert(lost.closingRequests == std::vector<int>{30});

    // Flight through area 45 queues exactly one flyby and begins the
    // weather fade after variable 5 is set.
    auto positions = m.objects;
    enter(45);
    auto heli = std::find_if(positions.begin(), positions.end(), [](auto &o) { return o.id == 1271; });
    assert(heli != positions.end());
    heli->x = p.x;
    heli->y = p.y;
    WacRuntime script(m);
    EventRuntime live(m);
    live.variables[5] = 1;
    script.step(0, p, live, &positions);
    assert(script.audio.size() == 1 && script.audio.front().target == 15);
    script.step(1, p, live, &positions);
    assert(script.audio.empty() && script.weather.sky[0] > 4 && script.weather.sky[0] < 15);
    auto invalid = m;
    invalid.script += "\nif ssnarea(999999,45) then\nfogdist 40\nendif\n";
    assert(!EventRuntime(invalid).implemented[156]);
}

static void reliefConvoy(const Mission &m) {
    EventRuntime e(m);
    assert(!e.unsupported && e.implemented[19] && e.implemented[57] && !e.triggered[57]);
    assert(e.implemented[1] && e.implemented[12] && e.implemented[37] && e.implemented[171]);
    Player p(m.start);
    EventRuntime::Movement movement{
        m.objects, [](size_t, int route, int point) { return route == 37 && point == 10; }};
    e.step(2, p, &movement);
    assert(!e.triggered[37]);
    for (auto &a : m.areas)
        if (a[0] == 8) {
            p.x = (double(a[1]) + a[2]) / 131072;
            p.y = (double(a[3]) + a[4]) / 131072;
        }
    e.step(.9, p, &movement);
    assert(e.result == EventRuntime::Result::Running);
    e.step(.1, p, &movement);
    assert(e.triggered[37] && e.result == EventRuntime::Result::BlueWin);
    assert(!e.triggered[19]);
    EventRuntime casualty(m);
    assert(casualty.life.kill(3441));
    casualty.step(2, p, &movement);
    assert(casualty.triggered[19] && casualty.triggered[37]);
    assert(casualty.life.find(2377)->alert == Lifecycle::Alert::Red);
    assert(casualty.result == EventRuntime::Result::BlueWin);

    // Same dependencies as the disposable retail probe. The pickup
    // area fires the alert, then victory requires the alert's latch.
    auto probe = m;
    probe.events[19].triggers[0] = m.events[37].triggers[1];
    probe.events[37].triggers[0] = {0, 3, 0, 19, -1, -1, -1, 0};
    EventRuntime linked(probe);
    linked.step(.9, p);
    assert(linked.triggered[19] && !linked.triggered[37]);
    linked.step(.1, p);
    assert(linked.result == EventRuntime::Result::BlueWin);
    EventRuntime outside(m);
    p.x = p.y = -10000;
    outside.step(11.9, p);
    assert(!outside.triggered[171]);
    outside.step(.1, p);
    assert(outside.triggered[171] && outside.result == EventRuntime::Result::RedWin);
    auto blocked = [](const Mission &bad) {
        EventRuntime events(bad);
        assert(!events.implemented[37] && !events.implemented[171]);
    };
    for (auto extra : {"fogdist v50", "set v50 70000", "ammoarea(ammo_ai_mortar,85)",
                       "sound2tgt ss_BY_AH6, 8888", "if not area 85 then\nfogdist 45\nendif"}) {
        auto bad = m;
        bad.script += "\n" + std::string(extra) + "\n";
        blocked(bad);
    }
    auto bad = m;
    bad.events[19].actions[1][5] = 1;
    blocked(bad);
    bad = m;
    auto marker = std::find_if(bad.objects.begin(), bad.objects.end(),
                               [](const Object &o) { return o.type == 6005 && o.route == 23; });
    assert(marker != bad.objects.end());
    marker->route = 32;
    marker->waypoint = 1;
    blocked(bad);
    bad = m;
    bad.areas.push_back({36, 0, 1, 0, 1});
    bad.areas.push_back(bad.areas.back());
    blocked(bad);
    bad = m;
    bad.events[19].actions.push_back({0, 14, 0, 5, -1, -1, -1, 0});
    blocked(bad);
    bad = m;
    bad.events[12].actions[0][4] = 0;
    blocked(bad);
    bad = m;
    bad.events[0].actions.push_back({0, 5, 1, 50, 99, -1, -1, 0});
    blocked(bad);
}

static void convoyOutcome(const Mission &m) {
    Player p(m.start);
    for (int vehicle : {171, 170, 156, 158, 159}) {
        EventRuntime e(m);
        assert(!e.unsupported && e.implemented[7] && e.implemented[34] && e.implemented[35]);
        assert(e.life.apply({0, 3, 43, 3, 1, -1, -1, 0}));
        assert(!e.life.damageStructure(vehicle, 300));
        assert(e.life.apply({0, 3, 43, 3, 0, -1, -1, 0}));
        assert(e.life.damageStructure(vehicle, 150));
        if (vehicle < 170) {
            assert(e.life.alive(vehicle));
            assert(e.life.damageStructure(vehicle, 150));
        }
        e.step(.1, p);
        assert(e.triggered[34] && e.failed[1] && !e.completed[2] &&
               e.result == EventRuntime::Result::RedWin);
        assert(e.life.alive(1) == (vehicle != 171) && e.life.alive(2) == (vehicle != 170));
    }
    for (std::string extra : {"unknown()", "ammo2tgt(ammo_largelandmine,99)", "fogtype(4)",
                              "fogdist(v1)", "if chain(1) then"}) {
        Mission bad = m;
        bad.script += "\n" + extra + "\n";
        EventRuntime blocked(bad);
        assert(!blocked.implemented[34] && !blocked.implemented[35]);
    }
    Mission duplicate = m;
    auto marker = std::find_if(m.objects.begin(), m.objects.end(),
                               [](auto &o) { return o.type == 6088 && o.waypoint == 1; });
    assert(marker != m.objects.end());
    duplicate.objects.push_back(*marker);
    assert(!EventRuntime(duplicate).implemented[35]);
}
static void gunshipTests() {
    Mission m;
    m.objects = {{1232, 3, 0, 0, 65, 0, "h_ah6z"}, {1048, 1, 0, 0, 0, 0, ""}};
    Record hide{0, 38, 0, 0, 0, -1, -1, 0};
    Record fire{0, 21, 45, 3, 1, -1, -1, 0};
    Record low{1, 2, 12, 3, 2, -1, -1, 0};
    Record land{0, 21, 28, 3, 4, -1, -1, 0};
    m.events = {{{{1, 3, 0, 0, -1, -1, -1, 0}}, {fire}}, {{low}, {land, hide}},
                {{}, {{0, 38, 0, 1, 0, -1, -1, 0}}},     {{}, {{0, 21, 46, 3, -91, -1, -1, 0}}},
                {{}, {{0, 21, 45, 1, 1, -1, -1, 0}}},    {{{0, 3, 0, 5, -1, -1, -1, 0}}, {hide}}};
    EventRuntime e(m);
    Player p(m.start);
    auto &u = *e.life.find(3);
    e.step(0, p);
    assert(e.unsupported == 4 && e.triggered[0] && u.firing && e.groupZeroOn);
    assert(e.life.damageStructure(3, 98));
    e.step(.05, p);
    assert(!u.land && !e.triggered[1]);
    assert(e.life.damageStructure(3, 1));
    e.step(.05, p);
    assert(e.triggered[1] && !u.firing && u.land && !e.groupZeroOn);
    assert(e.life.damageStructure(3, 1) && !e.life.alive(3));
    assert(!e.life.damageStructure(3, 1));
    m.objects[0].attributes = 1u << 21;
    EventRuntime protectedShip(m);
    assert(!protectedShip.life.damageStructure(3, 100));
    protectedShip.step(10, p);
    assert(!protectedShip.triggered[1]);
}
static void injuryTests() {
    Mission m;
    m.objects = {
        {1276, 10, 0, 0, 0, 0, "G_Jeep"}, {1696, 11, 0, 0, 0, 0, ""}, {1696, 12, 0, 0, 0, 0, ""}};
    m.actorStart = 1;
    Record show{0, 35, 0, 1, 1, -1, -1, 0};
    for (int id : {10, 11, 12, 999})
        m.events.push_back({{{0, 2, 6, id, 3, -1, -1, 0}}, {show}});
    EventRuntime events(m);
    assert(!events.implemented[0] && !events.implemented[3]);
    auto p = Player(m.start);
    events.healthLoss(11, 100, 98);
    events.healthLoss(11, 98, 110);
    events.healthLoss(11, 98, -1);
    events.life.kill(12);
    events.step(.05, p);
    assert(!events.triggered[1] && !events.triggered[2]);
    events.healthLoss(11, 98, 97);
    events.step(.05, p);
    assert(events.triggered[1] && !events.triggered[2]);
}
static void vacantRecipients() {
    Mission m;
    m.objects = {{1276, 22, 0, 0, 0, 0, "G_Jeep", 8},
                 {6005, 659, 0, 100, 0, 0, "", 0, 22, 0}};
    m.actorStart = m.objects.size();
    Player p(m.start);
    Record before{0, 5, 1, 7, 1, -1, -1, 0}, after{0, 5, 1, 7, 2, -1, -1, 0};
    Record next{0, 3, 0, 0, -1, -1, -1, 0}, value{0, 4, 1, 7, 2, -1, -1, 0};
    Record show{0, 35, 0, 1, 1, -1, -1, 0};
    const Record redirect{0, 19, 0, 4207, 22, -1, -1, 0};
    for (const auto &a : std::vector<Record>{
             {0, 3, 28, 1, 5, -1, -1, 0}, {0, 3, 28, 1, 1, -1, -1, 0},
             {0, 3, 41, 1, 100, -1, -1, 0}, {0, 3, 42, 1, 10, 10, -1, 0},
             {0, 11, 0, 17, 30, -1, -1, 0},
             redirect, {0, 19, 0, 4207, 22, 0, -1, 0}, {0, 19, 0, 4207, 127, -1, -1, 0},
             {0, 19, 0, 4207, 126, -1, -1, 0}, {0, 1, 0, 58, 22, 0, -1, 0},
             {0, 1, 0, 58, 22, -1, -1, 0}, {0, 2, 0, 58, -1, -1, -1, 0},
             {0, 20, 0, 4207, -1, -1, -1, 0}, {0, 22, 0, 4207, -1, -1, -1, 0},
             {0, 21, 30, 4207, 30, -1, -1, 0}, {0, 21, 29, 4207, 90, -1, -1, 0},
             {0, 21, 15, 4207, 0, -1, -1, 0}, {0, 19, 0, 4207, 0, 0, -1, 0}}) {
        m.events = {{{}, {before, a, after}}, {{next, value}, {show}}};
        EventRuntime sim(m);
        sim.step(.05, p);
        assert(sim.fired == 2 && sim.hasVacantOrders && sim.variables.at(7) == 2);
        assert(!sim.life.known(4207) && sim.life.alive(22));
    }
    // A real order in the batch still has to commit before either event fires.
    m.events = {{{}, {redirect, {0, 19, 0, 22, 22, 0, -1, 0}, after}}, {{next, value}, {show}}};
    EventRuntime mixed(m);
    EventRuntime::Movement move{m.objects, {}};
    bool ready = false;
    move.issue = [&](const auto &batch) {
        assert(batch.size() == 1 && batch[0].id == 22 && batch[0].route == 22);
        return ready;
    };
    mixed.step(.05, p, &move);
    assert(!mixed.fired && mixed.variables.empty());
    ready = true;
    mixed.step(.05, p, &move);
    assert(mixed.fired == 2);
    auto reject = [&](Record a) {
        m.events = {{{}, {before, a, after}}, {{next, value}, {show}}};
        EventRuntime bad(m);
        bad.step(.05, p);
        assert(!bad.fired && bad.unsupported == 2 && bad.variables.empty());
    };
    reject({0, 11, 0, 17, -1, -1, -1, 0});
    reject({0, 11, 0, 17, 256, -1, -1, 0});
    reject({0, 11, 0, 1, 30, -1, -1, 0});
    reject({0, 11, 0, 17, 30, 0, -1, 0});
    reject({0, 3, 28, 1, 99, -1, -1, 0});
    m.objects[0].group = 1;
    reject({0, 3, 28, 1, 1, -1, -1, 0});
    m.objects[0].group = 8;
    reject({0, 19, 0, 659, 22, 0, -1, 0});
    reject({0, 19, 0, 4207, 23, 0, -1, 0});
    reject({0, 19, 0, 4207, 22, 1, -1, 0});
    reject({0, 19, 0, 10000, 22, 0, -1, 0});
    reject({0, 22, 0, 10000, -1, -1, -1, 0});
    reject({0, 2, 0, 1, -1, -1, -1, 0});
    reject({0, 21, 15, 4207, 1, -1, -1, 0});
    reject({0, 21, 30, 4207, -1, -1, -1, 0});
    m.objects.push_back(m.objects.front());
    reject({0, 19, 0, 22, 22, 0, -1, 0});
    m.profile = SimulationProfile::Launcher;
    reject(redirect);

    // Exact absent-actor predicates, with a live player control and
    // invalid subjects that must not satisfy even a negated test.
    m.profile = SimulationProfile::Current;
    m.events.clear();
    for (int id : {16, 73, 10000, 659, 22, 0, 10001})
        for (int kind : {4, 5})
            for (int negate : {0, 1})
                m.events.push_back({{{negate, 2, kind, id, -1, -1, -1, 0}}, {show}});
    EventRuntime life(m);
    life.step(.05, p);
    assert(life.fired == 6 && life.unsupported == 16);
    assert(life.triggered[0] && life.triggered[3] && life.triggered[4] && life.triggered[7]);
    assert(life.triggered[9] && life.triggered[10]);
    assert(!life.life.known(16) && !life.life.known(73));
}

static void bindingTests() {
    Mission m;
    Record reset{0, 21, 44, 34, 0, -1, -1, 0}, bind{0, 5, 1, 5, 34, -1, -1, 0};
    Player p(m.start);
    for (int subtype : {43, 44}) {
        reset[2] = subtype;
        m.events = {{{}, {reset, bind}}, {{}, {reset}}, {{}, {{0, 3, 28, 43, 4, -1, -1, 0}}}};
        EventRuntime events(m);
        events.step(0, p);
        assert(events.triggered[0] && !events.implemented[1] && events.triggered[2]);
        assert(events.variables.at(5) == 34 && !events.life.known(34) && !events.groups.count(43));
        auto reject = [&](Record first, Record second) {
            m.events[0].actions = {first, second};
            EventRuntime bad(m);
            bad.step(0, p);
            assert(!bad.implemented[0] && bad.variables.empty());
        };
        auto set = reset;
        set[4] = subtype == 43 ? 1 : 10000;
        reject(set, bind);
        auto other = bind;
        other[4] = 35;
        reject(reset, other);
        other = bind;
        other[2] = 2;
        reject(reset, other);
        other = bind;
        other[3] = 0;
        reject(reset, other);
        set = reset;
        other = bind;
        set[3] = other[4] = 10000;
        reject(set, other);
        // Marker and duplicate SSNs are not missing actors.
        m.objects = {{6005, 34, 0, 0, 0, 0, ""}};
        reject(reset, bind);
        m.objects = {{1048, 34, 0, 0, 0, 0, ""}, {1048, 34, 0, 0, 0, 0, ""}};
        reject(reset, bind);
        m.objects.clear();
    }
}

static void movementTests() {
    Mission m;
    m.objects = {{1276, 22, 0, 0, 0, 0, "G_Jeep", 8},
                 {1276, 23, 0, 0, 0, 0, "G_Jeep", 8},
                 {6005, 24, 0, 100, 0, 0, "", 0, 5, 1}};
    m.areas = {{3, -65536, 65536, 99 * 65536, 101 * 65536, 0, 0, 0}};
    Record show{0, 35, 0, 1, 1, -1, -1, 0};
    Record group{0, 1, 7, 8, 5, 1, -1, 0}, enter{0, 2, 10, 22, 3, -1, -1, 0};
    Record order{0, 1, 0, 8, 5, 1, -1, 0}, complete{0, 14, 0, 1, -1, -1, -1, 0};
    m.events = {{{group}, {show}},
                {{enter}, {order, complete}},
                {{{0, 3, 0, 1, -1, -1, -1, 0}}, {show}, 0, 0, 4194304}};
    Player p(m.start);
    EventRuntime sim(m);
    bool second = false, dispatched = false;
    EventRuntime::Movement movement{m.objects,
                                    [&](size_t index, int route, int number) {
                                        return (index == 1 && second) && route == 5 && number == 1;
                                    },
                                    [&](size_t source) { return source == 1 && dispatched; }};
    sim.step(1, p, &movement);
    assert(!sim.fired && !sim.completed[0]);
    second = true;
    m.objects[0].y = 100;
    sim.step(1, p, &movement);
    assert(sim.triggered[0] && !sim.triggered[1] && !sim.completed[0]);
    dispatched = true;
    sim.step(.05, p, &movement);
    assert(sim.completed[0] && sim.triggered[1] && !sim.triggered[2]);
    sim.step(.95, p, &movement);
    assert(sim.triggered[2]);
    m.objects.push_back(m.objects.back());
    EventRuntime duplicate(m);
    assert(!duplicate.implemented[0] && !duplicate.implemented[1] && !duplicate.implemented[2]);
}

static void waypointTests() {
    Mission mission;
    Player player(mission.start);
    Record hide{0, 40, 0, 0, -1, -1, -1, 0};
    Record show{0, 40, 0, 1, -1, -1, -1, 0};
    Record invalid{0, 40, 0, 2, -1, -1, -1, 0};
    mission.events = {{{}, {hide}, 2},
                      {{}, {show, invalid}},
                      {{{0, 3, 0, 0, -1, -1, -1, 0}}, {show}, 0, 0, 4194304}};
    EventRuntime events(mission);
    events.step(0, player);
    assert(events.triggered[0] && !events.implemented[1] && !events.waypointsVisible);
    events.step(1, player);
    assert(events.triggered[2] && events.waypointsVisible && events.unsupported == 1);
}

static void dependencyTests() {
    Mission m;
    Player p(m.start);
    Record show{0, 35, 0, 1, 1, -1, -1, 0};
    Record unknown{0, 99, 0, 1, -1, -1, -1, 0};
    Record win{0, 8, 0, -1, -1, -1, -1, 0};
    auto after = [](int i, int flag = 0) { return Record{flag, 3, 0, i, -1, -1, -1, 0}; };
    const int second = 4194304;
    m.events = {{{}, {show}, 0, 0, second},
                {{after(0)}, {}, 0, 0, 2 * second},
                {{after(0), after(1)}, {show}},
                {{after(1, 2), after(0)}, {show}},
                {{after(1, 1)}, {show}},
                {{after(8, 1)}, {show}},
                {{after(5, 2), after(0)}, {show}},
                {{after(99, 1)}, {show}},
                {{}, {show, unknown}},
                {{after(10)}, {show}},
                {{after(9)}, {show}},
                {{after(12, 1)}, {show}},
                {{}, {win}},
                {{after(0, 2), after(1), after(2)}, {show}},
                {{after(14)}, {show}},
                {{after(16)}, {show}},
                {{after(1)}, {show}}};
    EventRuntime e(m);
    assert(e.unsupported == 9 && e.implemented[13]);
    for (size_t i = 5; i <= 12; ++i)
        assert(!e.implemented[i]);
    e.step(2.99, p);
    assert(e.triggered[0] && !e.triggered[1] && !e.triggered[2] && e.triggered[3] &&
           e.triggered[4]);
    e.step(.01, p);
    assert(e.triggered[1] && e.triggered[2] && e.triggered[16]);
    e.step(0, p);
    assert(e.triggered[13] && e.triggered[15] && e.fired == 8 && !e.implemented[14]);
    for (size_t i = 5; i <= 12; ++i)
        assert(!e.triggered[i]);
}

static void contactIds() {
    using C = EventRuntime::Contact;
    for (int source : {127, 128, 266}) {
        for (int target : {126, 129, 276}) {
            Mission m;
            m.objects = {{1696, source, 0, 0, 0, 0, "", 40}, {1696, target, 0, 0, 0, 0, "", 4}};
            Record goal{0, 14, 0, 1, -1, -1, -1, 0};
            m.events = {
                {{{0, 1, 1, 40, 4, -1, -1, 0}}, {goal}},
                {{{0, 2, 1, source, 4, -1, -1, 0}}, {goal}},
                {{{0, 1, 16, 40, target, -1, -1, 0}}, {goal}},
                {{{0, 2, 16, source, target, -1, -1, 0}}, {goal}},
                {{{0, 1, 2, 40, 4, -1, -1, 0}}, {goal}},
                {{{0, 2, 2, source, 4, -1, -1, 0}}, {goal}},
                {{{0, 2, 5, source, -1, -1, -1, 0}}, {goal}},
                {{{0, 2, 17, source, target, -1, -1, 0}}, {goal}}};
            EventRuntime e(m);
            Player p(m.start);
            e.contact(C::Seen, source, target);
            e.contact(C::Targeted, source, target);
            e.step(0, p);
            assert(!e.unsupported && e.triggered[0] && e.triggered[4] && e.triggered[6]);
            assert(e.triggered[1] == (source == 127));
            assert(e.triggered[2] == (target == 126));
            assert(e.triggered[3] == (source == 127 && target == 126));
            assert(e.triggered[5] == (source == 127));
            if (source == 127 && target == 129) {
                assert(!e.triggered[7]);
                e.contact(C::Hit, source, target);
                e.step(.1, p);
                assert(e.triggered[7]);
            }
        }
    }
}

static void contacts() {
    Mission m;
    m.objects = {{1696, 10, 0, 0, 0, 0, "", 4}, {1696, 20, 0, 0, 0, 0, "", 8}};
    Record goal{0, 14, 0, 1, -1, -1, -1, 0};
    m.events = {
        {{{0, 1, 1, 4, 8, -1, -1, 0}}, {goal}},       {{{0, 2, 2, 10, 8, -1, -1, 0}}, {goal}},
        {{{0, 1, 17, 4, 20, -1, -1, 0}}, {goal}},     {{{0, 1, 13, 1, 8, -1, -1, 0}}, {goal}},
        {{{0, 2, 17, 10000, 20, -1, -1, 0}}, {goal}}, {{{0, 1, 12, 4, 1, -1, -1, 0}}, {goal}},
        {{{0, 2, 17, 999, 20, -1, -1, 0}}, {goal}}};
    EventRuntime e(m);
    Player p(m.start);
    using C = EventRuntime::Contact;
    e.contact(C::Seen, 10, 20);
    e.step(0, p);
    assert(e.triggered[0] && e.triggered[5] && e.fired == 2 && e.unsupported == 1);
    e.contact(C::Targeted, 10, 20);
    e.step(.1, p);
    assert(e.triggered[1] && e.fired == 3);
    e.contact(C::Hit, 10, 20);
    e.step(.1, p);
    assert(e.triggered[2] && e.fired == 4);
    e.contact(C::Hit, 10000, 20);
    e.step(.1, p);
    assert(e.triggered[3] && e.triggered[4] && e.fired == 6);
}

static void mixedCampaignOrders(const Mission &m) {
    Player player(m.start);
    if (m.code == "BH01") {
        EventRuntime civilians(m);
        assert(civilians.implemented[109]);
        civilians.contact(EventRuntime::Contact::Hit, 10000, 2434);
        civilians.step(.1, player);
        assert(civilians.triggered[109]);
        assert(civilians.life.find(2434)->coward && civilians.life.find(2430)->coward);
        assert(civilians.life.find(2434)->alert == Lifecycle::Alert::Red);
        assert(std::count(civilians.dialogueRequests.begin(), civilians.dialogueRequests.end(), 18));
        assert(!civilians.life.apply({0, 3, 21, 21, 2, -1, -1, 0}));
        assert(!civilians.life.apply({0, 3, 21, 6, 1, -1, -1, 0}));
        assert(civilians.life.apply({0, 3, 21, 21, 0, -1, -1, 0}));
        assert(!civilians.life.find(2434)->coward);
        // A casualty before truck 9 reaches the checkpoint fails goal two.
        for (bool arrived : {false, true}) {
            EventRuntime events(m);
            assert(events.implemented[131]);
            assert(events.life.apply({0, 20, 0, 3, -1, -1, -1, 0}));
            EventRuntime::Movement movement{m.objects, {}};
            events.step(0, player, &movement);
            assert(!events.triggered[131]);
            movement.visited = [&](size_t i, int route, int point) {
                return arrived && m.objects[i].id == 9 && route == 2 && point == 0;
            };
            events.step(0, player, &movement);
            assert(events.triggered[131] == !arrived && events.failed[1] == !arrived);
        }
    }
    if (m.code == "TS01") {
        for (bool arrived : {false, true}) {
            EventRuntime events(m);
            assert(events.life.apply({0, 2, 0, 21, -1, -1, -1, 0}));
            EventRuntime::Movement movement{m.objects, [&](size_t i, int route, int point) {
                                                return arrived && m.objects[i].group == 8 &&
                                                       route == 15 && point == 2;
                                            }};
            events.step(0, player, &movement);
            assert(events.triggered[64] == !arrived && events.life.alive(67) == arrived);
        }
    }
    if (m.code == "BH14") {
        EventRuntime events(m);
        for (int n = 0; n < 2; ++n) {
            events.contact(EventRuntime::Contact::Seen, 22, 10000);
            events.step(10, player);
            assert(events.triggered[105]);
            assert(std::count(events.dialogueRequests.begin(), events.dialogueRequests.end(), 11) ==
                   (n == 0 ? 1 : 0));
        }
    }
    if (m.code != "BH04")
        return;
    for (int zone : {21, 22, 23}) {
        EventRuntime events(m);
        bool redirected = false;
        EventRuntime::Movement movement{
            m.objects, [](size_t, int route, int point) { return route == 40 && point == 8; }};
        movement.plantedIn = [&](const Record &a) { return a[0] == zone; };
        movement.issue = [&](const auto &commands) {
            for (auto &c : commands)
                if (c.id == 2229 && c.route == 56 && c.point == 3)
                    redirected = true;
            return true;
        };
        // Event 108 reads ((105 AND zone 21) OR zone 22) OR zone 23.
        // The four-second delay on 105 only gates a pack in zone 21.
        events.step(zone == 21 ? 4.99 : .99, player, &movement);
        assert(events.triggered[105] == (zone == 21));
        assert(!events.triggered[108] && !redirected);
        events.step(.01, player, &movement);
        assert(events.triggered[108] && events.completed[4] && events.visible[5] && redirected);
        assert(std::count(events.dialogueRequests.begin(), events.dialogueRequests.end(), 45) == 1);
    }
}

static void repeatFlags() {
    constexpr int second = 4194304;
    Mission m;
    Player p(m.start);
    Record increment{0, 5, 4, 88, -1, -1, -1, 0};
    Record credit{0, 14, 0, 4, -1, -1, -1, 0};
    for (int repeat : {0, 1}) {
        m.events = {{{}, {increment}, repeat, 2 * second}, {{}, {credit}, 0, 10 * second, second}};
        EventRuntime e(m);
        e.step(.99, p);
        assert(e.variables.at(88) == 1 && !e.completed[3]);
        e.step(.01, p);
        assert(e.completed[3]);
        e.step(1, p);
        assert(e.variables.at(88) == 1 + repeat);
        e.step(2, p);
        assert(e.variables.at(88) == 1 + 2 * repeat);
    }
}

static void mixedTriggers() {
    // Retail BH18 probes use a living mortar and give the first
    // expression two objectives. The last expression is the control.
    auto condition = [](int flag, bool alive) {
        return Record{flag, 2, alive ? 5 : 4, 3157, -1, -1, -1, 0};
    };
    auto credit = [](int id) { return Record{0, 14, 0, id, -1, -1, -1, 0}; };
    Mission m;
    m.objects = {{1868, 3157, 0, 0, 0, 0, "mortar"}};
    Player p(m.start);
    for (bool second : {false, true}) {
        m.events = {
            {{condition(0, false), condition(2, second), condition(2, !second),
              condition(2, false)},
             {credit(1), credit(2)}},
            {{condition(2, !second), condition(0, second), condition(0, second)}, {credit(3)}},
            {{condition(2, true), condition(0, true), condition(0, true)}, {credit(4)}}};
        EventRuntime e(m);
        e.step(.1, p);
        assert(!e.unsupported && e.completed[3]);
        assert(e.completed[0] == !second && e.completed[1] == !second && e.completed[2] == second);
    }
}

static void satchelZones() {
    Mission m;
    m.areas = {{8, 0, 65536, 0, 65536, 65536, 131072, 2}};
    Record placed{0, 7, 37, 8, -1, -1, -1, 0};
    Record missing = placed;
    missing[0] = 1;
    m.events = {{{placed}, {{0, 14, 0, 1, -1, -1, -1, 0}}},
                {{missing}, {{0, 14, 0, 2, -1, -1, -1, 0}}}};
    Player p(m.start);
    p.x = p.y = 12;
    EventRuntime e(m);
    EventRuntime::Movement movement{m.objects, {}};
    e.step(.1, p, &movement);
    assert(!e.fired);
    Object pack;
    pack.x = pack.y = .5;
    movement.plantedIn = [&](const Record &a) { return contains(a, pack); };
    e.step(.1, p, &movement);
    assert(!e.completed[0] && e.completed[1]);
    pack.z = 1;
    e.step(.01, p, &movement);
    assert(e.completed[0] && e.fired == 2);
    m.areas.push_back(m.areas.front());
    assert(EventRuntime(m).unsupported == 2);
    m.areas.clear();
    assert(EventRuntime(m).unsupported == 2);
}

static void emptyGroups() {
    Mission m;
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    const Record takeoff{0, 3, 28, 16, 5, -1, -1, 0};
    m.events.push_back({{}, {mark}});
    for (int group : {16, 23, 24, 26, 58})
        for (int condition : {4, 5})
            for (int negate : {0, 1})
                m.events.push_back({{{negate, 1, condition, group, -1, -1, -1, 0}}, {mark}});
    m.events.push_back({{}, {takeoff, {0, 5, 1, 77, 1, -1, -1, 0}}});
    m.events.push_back({{{0, 3, 0, 21, -1, -1, -1, 0}, {0, 4, 1, 77, 1, -1, -1, 0}}, {mark}});
    m.events.push_back({{{0, 1, 5, 16, -1, -1, -1, 0}}, {takeoff}, 2});
    Player p(m.start);
    EventRuntime e(m);
    e.step(0, p);
    assert(!e.unsupported && e.fired == 13 && e.triggered[0]);
    for (int i = 1; i <= 20; ++i)
        assert(e.triggered[i] == (i % 4 == 1 || i % 4 == 0));
    assert(e.triggered[21] && e.triggered[22] && !e.latched(23));
    assert(!e.groups.count(16) && !e.life.known(16));
    for (int id : {0, 128, 10000}) {
        m.events = {{{{1, 1, 5, id, -1, -1, -1, 0}}, {mark}}};
        assert(EventRuntime(m).unsupported == 1);
    }
}

static void campClearance() {
    Mission m;
    m.objects = {{1239, 22, 0, 0, 0, 0, "G_Jeep", 9}, {1696, 23, 0, 0, 0, 0, "", 10}};
    Record squad{0, 1, 4, 10, -1, -1, -1, 0};
    Record truck{0, 1, 4, 9, -1, -1, -1, 0};
    Record vacant{0, 1, 4, 11, -1, -1, -1, 0};
    Record objective{0, 14, 0, 1, -1, -1, -1, 0};
    m.events = {{{squad, truck, vacant}, {objective}, 0, 0, 4194304}};
    Player player(m.start);
    EventRuntime e(m);
    assert(e.implemented[0] && e.life.kill(23));
    e.step(2, player);
    assert(!e.triggered[0]);
    assert(e.life.damageStructure(22, 100));
    e.step(.9, player);
    assert(!e.completed[0]);
    e.step(.1, player);
    assert(e.completed[0]);
    auto blocked = [&](std::vector<Record> tests) {
        m.events[0].triggers = tests;
        assert(!EventRuntime(m).implemented[0]);
    };
    m.profile = SimulationProfile::Squad;
    blocked({vacant});
    blocked({vacant, vacant});
    auto negative = vacant;
    negative[0] = 1;
    blocked({truck, negative});
    auto either = truck;
    either[0] = 2;
    blocked({either, vacant});
    m.profile = SimulationProfile::Current;
    m.objects.push_back(m.objects[1]);
    blocked({truck, squad, vacant});
}

static void alleyOrders() {
    Mission m;
    m.actorStart = 2;
    m.objects = {{6005, 50, 0, 0, 0, 0, "", 0, 2, 1},
                 {6005, 51, 0, 0, 0, 0, "", 0, 2, 3},
                 {1696, 52, 0, 0, 0, 0, "", 51}};
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    m.events = {{{}, {{0, 1, 0, 51, 52, 0, -1, 0}}},
                {{{0, 3, 0, 0, -1, -1, -1, 0}}, {mark}}};
    for (Record t : {Record{0, 1, 11, 1, 61, -1, -1, 0}, Record{0, 1, 7, 51, 2, 2, -1, 0}}) {
        m.events.push_back({{t}, {mark}});
        t[0] = 1;
        m.events.push_back({{t}, {mark}});
    }
    EventRuntime e(m);
    e.step(1, Player(m.start));
    assert(!e.unsupported && e.fired == 4 && e.triggered[0] && e.triggered[1]);
    assert(!e.triggered[2] && e.triggered[3] && !e.triggered[4] && e.triggered[5]);
    auto bad = m;
    bad.objects[1].waypoint = 4;
    bad.objects.push_back({1696, 53, 0, 0, 0, 0, "", 61});
    bad.events[0].actions[0][4] = 2;
    assert(EventRuntime(bad).unsupported == 6);
    bad = m;
    bad.objects.push_back({6005, 54, 0, 0, 0, 0, "", 0, 2, 3});
    assert(EventRuntime(bad).unsupported == 2);
    m.profile = SimulationProfile::Squad;
    assert(EventRuntime(m).unsupported == 6);
}

static void absentTriggers() {
    Mission m;
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    m.objects = {{6005, 50, 10, 10, 0, 0, "", 0, 33, 1}};
    m.events.push_back({{}, {mark}});
    for (Record test : {Record{0, 2, 7, 3500, 31, 5, -1, 0}, Record{0, 2, 7, 3500, 33, 1, -1, 0},
                        Record{0, 2, 2, 5139, 1, -1, -1, 0}, Record{0, 1, 10, 1, 70, -1, -1, 0}}) {
        m.events.push_back({{test}, {mark}});
        test[0] = 1;
        m.events.push_back({{test}, {mark}});
        test[0] = 2;
        m.events.push_back({{test, {0, 3, 0, 0, -1, -1, -1, 0}}, {mark}});
    }
    EventRuntime e(m);
    e.step(1, Player(m.start));
    assert(!e.unsupported && e.fired == 9);
    for (size_t i = 1; i < 13; i += 3)
        assert(!e.triggered[i] && e.triggered[i + 1] && e.triggered[i + 2]);
    auto bad = m;
    bad.objects.front().id = 3500;
    bad.areas = {{70, 0, 1, 0, 1}, {70, 0, 1, 0, 1}};
    bad.objects.push_back({1696, 5139, 0, 0, 0, 0, ""});
    bad.objects.push_back({1696, 5139, 0, 0, 0, 0, ""});
    assert(EventRuntime(bad).unsupported == 12);
    m.profile = SimulationProfile::Squad;
    assert(EventRuntime(m).unsupported == 12);
}

static void eventGuards() {
    const Record mark{0, 5, 1, 11, 1, -1, -1, 0};
    const Record left{1, 3, 0, 0, -1, -1, -1, 0}, right{1, 3, 0, 1, -1, -1, -1, 0};
    Mission m;
    m.events = {{{right}, {mark}}, {{left}, {mark}}};
    Player player(m.start);
    EventRuntime pair(m);
    pair.step(0, player);
    assert(!pair.unsupported && pair.triggered[0] && !pair.triggered[1]);

    auto blocked = [](Mission test) {
        EventRuntime runtime(test);
        assert(runtime.unsupported == test.events.size());
    };
    auto prior = m;
    prior.profile = SimulationProfile::Squad;
    blocked(prior);
    auto repeat = m;
    repeat.events[1].flags = repeat.events[1].interval = 1;
    blocked(repeat);
    auto positive = m;
    positive.events[1].triggers.front()[0] = 0;
    blocked(positive);
    positive.events[0].triggers.front()[0] = 0;
    blocked(positive);
    auto broken = m;
    broken.events[1].actions.front()[1] = 999;
    blocked(broken);
    // A separate positive cycle invalidates both guards and their downstream watcher.
    m.events[1].triggers.push_back({0, 3, 0, 2, -1, -1, -1, 0});
    m.events.push_back({{{0, 3, 0, 2, -1, -1, -1, 0}}, {mark}});
    m.events.push_back({{left}, {mark}});
    blocked(m);
}

static void rescueExtraction(const Mission &source) {
    for (int missing : {0, 18, 54, 86, 105, 117, 118, 99, 9}) {
        EventRuntime e(source);
        assert(!e.unsupported && e.implemented[119]);
        Player p(source.start);
        e.step(0, p);
        for (int id : {18, 54, 86, 105, 117, 118})
            e.triggered[id] = id != missing;
        e.variables[99] = missing == 99 ? 3 : 4;
        e.variables[9] = missing == 9;
        e.step(2.99, p);
        assert(e.result == EventRuntime::Result::Running && e.latched(119) == !missing);
        e.step(.01, p);
        assert(e.triggered[119] == !missing);
        assert(e.result == (missing ? EventRuntime::Result::Running : EventRuntime::Result::BlueWin));
    }

    // A late reassignment, invalid area or ambiguous dialogue must block victory.
    for (auto extra : {"set(v2,125)", "set(v69,1)", "ammoarea(ammo_AI_Mortar,9999)",
                       "ssnwave(v99, \"test.wav\", 200)"}) {
        Mission m = source;
        m.script += std::string("\nif never() then\n") + extra + "\nendif\n";
        assert(!EventRuntime(m).implemented[119]);
    }
    for (int change = 0; change < 3; ++change) {
        Mission m = source;
        if (change == 0)
            m.events[1].delay = 1;
        else if (change == 1)
            m.events[1].actions.push_back({0, 5, 1, 2, 125, -1, -1, 0});
        else
            m.events[89].triggers.pop_back();
        assert(!EventRuntime(m).implemented[119]);
    }
}

static void rescueLosses(const Mission &source) {
    // Isolate the five loss rules with a controlled roster and stage markers.
    // No other actions, WAC effects or extraction results are supplied.
    for (int stage = 0; stage <= 4; ++stage) {
        Mission m;
        m.code = source.code;
        m.events.resize(135);
        for (int i = 130; i <= 134; ++i)
            m.events[i] = source.events.at(i);
        int count = m.events[130 + stage].triggers.front()[4];
        for (int i = 0; i < count; ++i)
            m.objects.push_back({1745, 100 + i, 0, 0, 0, 0, "", 1});
        int index = 0;
        for (int id : {18, 54, 86, 105, 119}) {
            auto &marker = m.events[id];
            marker.actions.push_back({0, 5, 1, 12, 1, -1, -1, 0});
            if (index++ >= stage)
                marker.triggers.push_back({0, 4, 1, 15, 1, -1, -1, 0});
        }
        EventRuntime e(m);
        Player p(m.start);
        for (int i = 0; i < count; ++i)
            assert(e.life.kill(100 + i));
        e.step(1.99, p);
        assert(e.result == EventRuntime::Result::Running && e.latched(130 + stage));
        e.step(.01, p);
        assert(e.result == EventRuntime::Result::RedWin);
        for (int i = 0; i <= 4; ++i)
            assert(e.triggered[130 + i] == (i == stage));
    }
}

static void compilerDiagnostics() {
    using D = EventRuntime::Diagnostic;
    Mission m;
    Record show{0, 35, 0, 1, 1, -1, -1, 0};
    Record win{0, 8, 0, -1, -1, -1, -1, 0};
    Record unknown{0, 99, 0, 1, -1, -1, -1, 0};
    Record after{0, 3, 0, 1, -1, -1, -1, 0};
    m.events = {{{}, {show}}, {{}, {show, unknown}}, {{after}, {show}},
                {{}, {win}}, {{unknown}, {show}}, {{}, {show}, 1}, {}};
    std::vector<D> report;
    EventRuntime baseline(m), traced(m, &report);
    assert(baseline.implemented == traced.implemented && baseline.unsupported == 5);
    assert(traced.unsupported == baseline.unsupported && report.size() == m.events.size());
    assert(report[0].kind == D::Accepted && report[6].kind == D::Accepted);
    assert(report[1].kind == D::Action && report[1].index == 1);
    assert(report[2].kind == D::Dependency && report[3].kind == D::Outcome);
    assert(report[4].kind == D::Trigger && report[4].index == 0);
    assert(report[5].kind == D::Schedule);
    m.events.clear();
    EventRuntime empty(m, &report);
    assert(report.empty());
}

int main(int argc, char **argv) {
    eventGuards();
    alleyOrders();
    absentTriggers();
    emptyGroups();
    compilerDiagnostics();
    campClearance();
    repeatFlags();
    mixedTriggers();
    manualPickup();
    startupClock();
    startupProbe();
    flagProbe();
    satchelZones();
    contacts();
    contactIds();
    waypointTests();
    gunshipTests();
    injuryTests();
    bindingTests();
    vacantRecipients();
    movementTests();
    dependencyTests();
    Mission m;
    m.areas = {{1, -65536, 65536, -65536, 65536, 0, 0, 1}};
    Player p(m.start);
    Record show{0, 35, 0, 1, 1, -1, -1, 0};
    Record win{0, 8, 0, -1, -1, -1, -1, 0};
    Record presence{0, 2, 10, 10000, 1, -1, -1, 0};
    Record missing{1, 2, 10, 10000, 5, -1, -1, 0};
    Record unknown{0, 99, 0, 1, -1, -1, -1, 0};
    Record awol{0, 7, 36, 3, -1, -1, -1, 0};
    m.events = {{{presence}, {show}},
                {{missing}, {win}},
                {{}, {win, unknown}},
                {{awol}, {win}, 0, 0, 4194304}};
    EventRuntime sim(m);
    assert(sim.unsupported == 3);
    sim.step(0, p);
    assert(sim.visible[0] && sim.fired == 1);
    p.x = 2;
    sim.step(5, p);
    assert(sim.result == EventRuntime::Result::Running && sim.fired == 1);
    m.events.erase(m.events.begin() + 1, m.events.begin() + 3);
    sim = EventRuntime(m);
    p.x = 0;
    sim.step(0, p);
    p.x = 2;
    sim.step(2, p);
    assert(sim.awolSeconds == 2);
    p.x = 0;
    sim.step(.1, p);
    assert(sim.awolSeconds == 0);
    p.x = 2;
    sim.step(3, p);
    assert(sim.result == EventRuntime::Result::Running);
    sim.step(1, p);
    assert(sim.result == EventRuntime::Result::BlueWin && sim.fired == 2);
    if (argc == 2) {
        for (const auto &code : catalog(argv[1])) {
            auto mission = load(argv[1], code);
            auto nonempty = std::count_if(mission.events.begin(), mission.events.end(),
                                          [](const Event &e) {
                                              return !e.actions.empty() || !e.triggers.empty();
                                          });
            std::cout << code << " BMS rules " << nonempty << '\n';
            mixedCampaignOrders(mission);
            EventRuntime runtime(mission);
            Player player(mission.start);
            runtime.step(0, player);
            if (code == "BH13") {
                EventRuntime startup(mission);
                startup.step(0, player);
                // The route history becomes available after startup. Late
                // arrivals cannot reactivate the three initial group checks.
                EventRuntime::Movement arrived{mission.objects, [](size_t, int, int) { return true; }};
                startup.step(1, player, &arrived);
                for (int id : {80, 87, 88})
                    assert(startup.implemented[id] && !startup.latched(id));
            }
            if (code == "BH17") {
                rescueLosses(mission);
                rescueExtraction(mission);
                assert(runtime.triggered[0] && runtime.latched(72) && !runtime.triggered[72]);
                runtime.step(.99, player);
                assert(!runtime.triggered[72]);
                runtime.step(.01, player);
                assert(runtime.triggered[72]);
                assert(!runtime.life.known(16) && !runtime.life.known(73));
                assert(!runtime.life.known(2297));
            }
            if (code == "BH06" || code == "BH17") {
                // The missing entry must not suppress either end of the table.
                assert(runtime.triggered[1]);
                int first = code == "BH06" ? 15 : 1;
                int absent = code == "BH06" ? 140 : 1;
                auto ids = code == "BH06"
                               ? std::vector<int>{13, 14, 136, 151, 140, 10, 9, 11, 12, 139}
                               : std::vector<int>{120, 125, 123, 124, 122, 119, 1, 25};
                for (int id : ids) {
                    assert(runtime.variables.at(first) == id);
                    ++first;
                    assert(runtime.life.known(id) == (id != absent));
                    assert(!runtime.life.indestructible(id));
                }
            }
            if (code == "BH01" || code == "BH03" || code == "BH20") {
                // Empty cleanup groups must not cancel real recipients.
                EventRuntime events(mission);
                bool redirected = false;
                EventRuntime::Movement movement{mission.objects, [](size_t, int route, int wp) {
                                                    return route == 3 && wp == 16;
                                                }};
                movement.issue = [&](const auto &commands) {
                    for (auto &c : commands)
                        if (c.id == 4 && c.route == 9 && c.point == -1)
                            redirected = true;
                    return true;
                };
                Player at(mission.start);
                if (code == "BH20") {
                    assert(events.life.blind(77));
                    for (auto &a : mission.areas)
                        if (a[0] == 7) {
                            at.x = (double(a[1]) + a[2]) / 131072;
                            at.y = (double(a[3]) + a[4]) / 131072;
                            at.z = (double(a[5]) + a[6]) / 131072;
                        }
                }
                events.step(0, at, &movement);
                if (code == "BH01")
                    assert(events.triggered[22] && redirected);
                if (code == "BH03") {
                    assert(events.triggered[3] && events.visible[0] && !events.life.alive(3617));
                    assert(std::count(events.dialogueRequests.begin(),
                                      events.dialogueRequests.end(), 1) == 1);
                }
                if (code == "BH20")
                    assert(events.triggered[29] && !events.life.blind(77));
            }
            if (code == "TS01")
                harborOutcome(mission);
            if (code == "BH08")
                radioAidid(mission);
            if (code == "BH18")
                reliefConvoy(mission);
            if (code == "BH19")
                convoyOutcome(mission);
            if (code == "BH20") {
                assert(runtime.triggered[1] && runtime.triggered[2]);
                assert(runtime.variables.at(8) == 2874 && !runtime.life.known(34));
            }
            if (code == "TS08") {
                assert(runtime.implemented[0] && runtime.triggered[0] && runtime.waypointsVisible);
                for (const auto &o : mission.objects)
                    if (o.group == 14 || o.group == 32) {
                        auto unit = runtime.life.find(o.id);
                        assert(unit && unit->alert == Lifecycle::Alert::Green);
                        assert(unit->blind);
                        if (o.group == 14) {
                            // Event 36 blinds this group until the escort reaches area 10.
                            assert(runtime.triggered[36] && !runtime.triggered[13]);
                            assert(unit->accuracy == 10 && unit->attackDistance == 40);
                        }
                    }
                assert(runtime.unsupported && runtime.result == EventRuntime::Result::Running);
            }
            if (code == "TS06") {
                EventRuntime orders(mission);
                assert(!orders.unsupported && orders.implemented.at(128) && orders.implemented.at(132));
                Player visitor(mission.start);
                for (const auto &a : mission.areas)
                    if (a[0] == 3) {
                        visitor.x = (double(a[1]) + a[2]) / 131072;
                        visitor.y = (double(a[3]) + a[4]) / 131072;
                        visitor.z = (double(a[5]) + a[6]) / 131072;
                    }
                EventRuntime::Movement movement{mission.objects, [](size_t, int, int) { return false; }};
                orders.step(.1, visitor, &movement);
                assert(orders.latched(52) && !orders.triggered.at(52));
                assert(!orders.life.find(759)->exclusive);
                bool redirected = false;
                movement.issue = [&](const auto &batch) {
                    for (const auto &cmd : batch)
                        if (mission.objects.at(cmd.index).group == 18 && cmd.route == 16)
                            redirected = true;
                    return true;
                };
                orders.step(.1, visitor, &movement);
                assert(redirected);
                assert(orders.triggered.at(52));
                for (int id : {759, 760, 761, 765, 766, 767}) {
                    auto unit = orders.life.find(id);
                    assert(unit && unit->exclusive && unit->directOrder && unit->target == 1);
                }
                // Area 32 starts three dependent WAC timing markers.
                for (auto &a : mission.areas)
                    if (a[0] == 32) {
                        player.x = (double(a[1]) + a[2]) / 131072;
                        player.y = (double(a[3]) + a[4]) / 131072;
                    }
                runtime.step(15.99, player);
                assert(runtime.triggered[15] && runtime.triggered[16] && !runtime.triggered[17]);
                runtime.step(.01, player);
                assert(runtime.triggered[17] && !runtime.triggered[18]);
                runtime.step(10, player);
                assert(runtime.triggered[18]);
            }
            if (code == "TS03")
                for (int id : {31, 32, 33})
                    assert(runtime.triggered[id]);
            if (code == "TS03" || code == "BH03") {
                EventRuntime pickup(mission);
                auto item = std::find_if(mission.objects.begin(), mission.objects.end(),
                                         [](auto &o) { return o.type == 2181 && o.group == 18; });
                assert(item != mission.objects.end());
                Player visitor(*item);
                if (code == "BH03") {
                    // Isolate the pickup after both river checkpoints.
                    pickup.triggered[40] = pickup.triggered[15] = true;
                }
                EventRuntime::Movement move{mission.objects, {}};
                pickup.step(0, visitor, &move);
                assert(!pickup.life.active(item->id));
                if (code == "TS03")
                    assert(pickup.triggered[10] && pickup.completed[2]);
                else
                    assert(pickup.triggered[41] && pickup.completed[2] && pickup.variables[23] == 1);
            }
            if (code == "TS04") {
                assert(!runtime.unsupported);
                EventRuntime engagement(mission);
                EventRuntime::Movement flight{mission.objects, [&](size_t i, int route, int wp) {
                    return mission.objects.at(i).id == 1449 && route == 2 && wp == 1;
                }};
                flight.issue = [](const auto &) { return true; };
                engagement.step(0, player, &flight);
                assert(engagement.triggered[0] && !engagement.triggered[43]);
                for (int id : {1856, 2273, 2274}) {
                    auto *unit = engagement.life.find(id);
                    assert(unit && unit->firing && unit->target == 1449);
                }
                assert(engagement.life.damageStructure(1449, 100));
                engagement.step(0, player, &flight);
                engagement.step(3.99, player, &flight);
                assert(!engagement.completed[1]);
                engagement.step(.01, player, &flight);
                assert(engagement.triggered[43] && engagement.completed[1]);
                for (int id : {1449, 1856, 2273, 2274, 1559, 1560})
                    assert(!engagement.life.active(id));
                assert(runtime.implemented[32]);
                assert(runtime.implemented[6] && !runtime.latched(6));
                runtime.step(1.99, player);
                assert(!runtime.triggered[32]);
                runtime.step(.01, player);
                assert(runtime.triggered[32]);
                player.alive = false;
                EventRuntime dead(mission);
                dead.step(5, player);
                assert(!dead.triggered[32]);
            }
            if (code == "BH00") {
                assert(std::all_of(runtime.visible.begin(), runtime.visible.end(),
                                   [](bool x) { return x; }));
                player.x = 1235;
                player.y = 163;
                runtime.step(0, player);
                assert(runtime.groups.at(3).minDistance == 300);
                runtime.step(5, player);
                assert(!runtime.awolSeconds && !runtime.failed[0]);
                player.x = 0;
                runtime.step(5, player);
                assert(runtime.failed[0] && !runtime.failed[1]);
                runtime.step(15, player);
                assert(runtime.failed[1] && !runtime.failed[2]);
                runtime.step(10, player);
                assert(runtime.failed[2] && runtime.result == EventRuntime::Result::Running);
                runtime.step(3.99, player);
                assert(!runtime.triggered[19]);
                runtime.step(.01, player);
                assert(runtime.failed[2] && runtime.result == EventRuntime::Result::BlueWin);
                assert(std::all_of(runtime.completed.begin(), runtime.completed.end(),
                                   [](bool done) { return done; }));
                assert(!runtime.implemented[1] && !runtime.implemented[2] &&
                       !runtime.implemented[3]);
                auto dependent = mission;
                dependent.events[19].triggers.push_back({1, 3, 0, 1, -1, -1, -1, 0});
                assert(!EventRuntime(dependent).implemented[19]);
                mission.events[1].actions.push_back({0, 15, 0, 1, -1, -1, -1, 0});
                assert(!EventRuntime(mission).implemented[19]);
            }
            std::cout << code << " fired " << runtime.fired << " unsupported "
                      << runtime.unsupported << '\n';
        }
    }
}
