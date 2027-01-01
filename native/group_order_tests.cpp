#include "patrol.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

static void retailProbe(bool sameBatch) {
    Mission m;
    Event transfer, kill;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 3; ++j) {
            Object o;
            o.id = 301 + 3*i + j;
            o.type = 1698;
            o.team = 1;
            o.group = 20 + 2*i + (j == 2);
            m.objects.push_back(o);
        }
        transfer.actions.push_back({0, i < 2 ? 25 : 17, 0, i < 2 ? 301 + 3*i : 20 + 2*i,
                                    21 + 2*i, -1, -1, 0});
    }
    for (int g : {20, 23, 24, 27})
        kill.actions.push_back({0, 2, 0, g, -1, -1, -1, 0});
    if (sameBatch) {
        transfer.actions.insert(transfer.actions.end(), kill.actions.begin(), kill.actions.end());
        m.events.push_back(transfer);
    } else {
        kill.triggers.push_back({0, 3, 0, 0, -1, -1, -1, 0});
        kill.delay = 4194304;
        m.events = {transfer, kill};
    }
    const Record mark{0, 35, 0, 1, 1, -1, -1, 0};
    for (int id = 301; id <= 312; ++id)
        m.events.push_back({{{0, 2, 4, id, -1, -1, -1, 0}}, {mark}});
    if (sameBatch)
        for (int group : {24, 26})
            for (int kind : {4, 5})
                for (int negate : {0, 1})
                    m.events.push_back({{{negate, 1, kind, group, -1, -1, -1, 0}}, {mark}});

    EventRuntime e(m);
    Player player(m.start);
    e.step(.99, player);
    if (!sameBatch)
        assert(e.fired == 1 && e.life.alive(302));
    e.step(.01, player);
    // Saved event flags in retail BH00 at ticks 372 and 375.
    std::string flags;
    for (bool b : e.triggered)
        flags += b ? '1' : '0';
    assert(flags == (sameBatch ? "101010100011110011001" : "11010101000111"));
    assert(!e.unsupported && e.rosterRevision == 6);
    assert(e.life.find(301)->team == 1 && e.life.find(301)->group == 21);
    assert(e.life.find(307)->group == 25 && e.life.find(308)->group == 25);
    m.profile = SimulationProfile::Approach;
    assert(!EventRuntime(m).implemented.front());
}

static void movement() {
    Mission m;
    m.objects = {{1698, 51, 0, 0, 0, 0, "", 7}, {1698, 52, 0, 0, 0, 0, "", 7},
                 {1698, 53, 0, 0, 0, 0, "", 8}};
    const Record split{0, 25, 0, 51, 8, -1, -1, 0};
    const Record merge{0, 17, 0, 8, 1, -1, -1, 0};
    const Record follow{0, 1, 0, 1, 126, -1, -1, 0};
    const Record hold{0, 1, 0, 7, 0, -1, -1, 0};
    m.events = {{{}, {hold, split, hold, merge, follow}},
                {{{0, 3, 0, 0, -1, -1, -1, 0}}, {{0, 3, 15, 1, 1, -1, -1, 0}}}};
    EventRuntime e(m);
    Player p(m.start);
    Patrol patrol(m);
    RouteRuntime routes(m);
    e.manageOrders();
    EventRuntime::Movement motion{routes.objects, {}};
    bool ready = false;
    motion.issue = [&](const auto &commands) {
        std::vector<int> ids;
        for (auto &c : commands)
            ids.push_back(c.id);
        assert(ids == std::vector<int>({51, 52, 52, 51, 53}));
        return ready && patrol.issue(routes, commands);
    };
    e.step(0, p, &motion);
    assert(!e.rosterRevision && !e.fired && e.life.find(51)->group == 7);
    ready = true;
    e.step(.1, p, &motion);
    patrol.regroup(routes.objects, e);
    assert(e.fired == 2 && e.life.find(51)->blind && !e.life.find(52)->blind);
    assert(routes.objects[0].group == 1 && routes.objects[0].route == 126);
    assert(routes.objects[1].group == 7 && routes.objects[1].route == 0);
    assert(routes.objects[2].group == 1 && routes.objects[2].route == 126);
    for (int id : {0, 128, -1}) {
        m.events[0].actions[1][4] = id;
        assert(!EventRuntime(m).implemented[0]);
    }
    m.events[0].actions[1] = split;
    m.objects.push_back(m.objects[0]);
    assert(!EventRuntime(m).implemented[0]);
}

// Controlled zone visits with the original Valiant Soldiers event table.
// No combat or walking between areas. Exercise the actual order dispatcher.
static void rescue(const std::filesystem::path &root) {
    auto m = load(root, "BH17");
    EventRuntime events(m);
    Patrol patrol(m);
    RouteRuntime routes(m);
    Player player(m.start);
    events.manageOrders();
    EventRuntime::Movement movement{routes.objects, {}};
    movement.issue = [&](const auto &commands) { return patrol.issue(routes, commands); };
    auto visit = [&](int id, int seconds) {
        auto it = std::find_if(m.areas.begin(), m.areas.end(),
                               [=](const Record &a) { return a[0] == id; });
        assert(it != m.areas.end());
        const auto &a = *it;
        player.x = (double(a[1]) + a[2]) / 131072;
        player.y = (double(a[3]) + a[4]) / 131072;
        player.z = (double(a[5]) + a[6]) / 131072;
        for (int i = 0; i < seconds * 10; ++i) {
            events.step(.1, player, &movement);
            patrol.regroup(routes.objects, events);
        }
    };
    auto joined = [&](int id, int route) {
        auto it = std::find_if(routes.objects.begin(), routes.objects.end(),
                               [=](const Object &o) { return o.id == id; });
        assert(it != routes.objects.end() && it->group == 1 && it->route == route);
        assert(events.life.find(id)->team == 1);
    };
    visit(9, 1);
    assert(events.triggered[6]);
    visit(6, 16);
    assert(events.triggered[18] && events.completed[0] && events.triggered[22]);
    joined(125, 126);
    visit(5, 3);
    assert(events.latched(54) && !events.triggered[54] && events.life.find(123)->group == 27);
    visit(5, 12);
    assert(events.triggered[54] && events.completed[1] && events.triggered[55]);
    joined(123, 126);
    joined(124, 126);
    visit(7, 4);
    assert(events.triggered[86] && events.completed[2]);
    joined(122, 126);
    visit(11, 1);
    visit(8, 4);
    assert(events.triggered[105] && events.completed[3] && events.variables.at(99) == 4);
    joined(119, 126);
    visit(3, 2);
    assert(events.triggered[114]);
    for (int id : {119, 120, 122, 123, 124, 125})
        joined(id, 32);
    std::cout << "BH17 four controlled pickups and six extraction orders passed\n";
}

static void squadOrders() {
    for (int mode : {1, 5}) {
        Mission m;
        const int list = mode == 1 ? 19 : 18;
        m.objects = {{6005, 600, 0, 30, 0, 0, "", 0, list, 0}};
        m.actorStart = 1;
        Event transfer, dispatch;
        dispatch.triggers = {{0, 3, 0, 0, -1, -1, -1, 0}};
        dispatch.actions = {{0, 3, 28, 1, mode, -1, -1, 0}};
        int id = 32;
        for (int type : {6200, 6218, 6217}) {
            m.objects.push_back({type, id, 0, 0, 0, 0, "", 6});
            m.objects.back().team = 1;
            transfer.actions.push_back({0, 25, 0, id, 1, -1, -1, 0});
            dispatch.actions.push_back({0, 19, 0, id, list, 0, -1, 0});
            ++id;
        }
        m.events = {transfer, dispatch};
        RouteRuntime routes(m);
        Patrol patrol(m);
        EventRuntime events(m);
        events.manageOrders();
        Player p(m.start);
        EventRuntime::Movement motion{routes.objects, {}};
        motion.issue = [&](const auto &commands) { return patrol.issue(routes, commands); };
        events.step(.1, p, &motion);
        assert(events.fired == 2);
        patrol.step(1., routes.objects, p, events, [](size_t) { return false; },
                    [](size_t, Vertex &) { return true; });
        for (size_t i = 1; i <= 3; ++i) {
            auto &o = routes.objects[i];
            assert(o.group == 1 && o.route == list && std::abs(o.y - 5.45) < .001);
        }
        m.profile = SimulationProfile::Groups;
        assert(!EventRuntime(m).implemented[1]);
        m.profile = SimulationProfile::Current;
        m.objects.back().team = 2;
        assert(!EventRuntime(m).implemented[1]);
        m.objects.back().team = 1;
        m.events.back().actions.pop_back();
        assert(!EventRuntime(m).implemented[1]);
    }
}

int main(int argc, char **argv) {
    squadOrders();
    if (argc == 2)
        rescue(argv[1]);
    retailProbe(false);
    retailProbe(true);
    movement();
    std::cout << "Retail group transfers and atomic movement passed\n";
}
