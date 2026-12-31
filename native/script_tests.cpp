#include "areas.hpp"
#include "patrol.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace bhd;
namespace {
constexpr int meter = 65536;
constexpr int second = 64 * meter;
constexpr Record complete{0, 14, 0, 1, -1, -1, -1, 0};
Record equals(int id, int value) { return {0, 4, 1, id, value, -1, -1, 0}; }

void variables() {
    // MED property dialogs identify these as =, <, >, <=, >=.
    // The sixth index is Null even when the summary repeats >=.
    Mission m;
    for (int op = 1; op <= 6; ++op)
        for (int invert : {0, 1})
            m.events.push_back({{{invert, 4, op, 19, 3, -1, -1, 0}}, {complete}});
    Player p(m.start);
    for (int x : {2, 3, 4}) {
        EventRuntime events(m);
        events.variables[19] = x;
        events.step(0, p);
        bool expected[]{x == 3, x < 3, x > 3, x <= 3, x >= 3};
        for (size_t i = 0; i < 5; ++i) {
            assert(events.triggered[i * 2] == expected[i]);
            assert(events.triggered[i * 2 + 1] != expected[i]);
        }
        assert(!events.implemented[10] && !events.implemented[11]);
    }
}

void resets() {
    Mission m;
    Record reset{0, 34, 0, 0, -1, -1, -1, 0}, increment{0, 5, 4, 3, -1, -1, -1, 0};
    m.events = {{{equals(1, 1)}, {increment}, 0, 0, second},
                {{equals(2, 1)}, {reset}},
                {{equals(2, 2)}, {reset}}};
    EventRuntime events(m);
    Player p(m.start);
    events.variables[1] = 1;
    events.step(.5, p);
    assert(!events.triggered[0]);
    // Cancel the pending delay, then wait beyond the original deadline.
    events.variables[1] = 0;
    events.variables[2] = 1;
    events.step(0, p);
    assert(events.triggered[1]);
    events.step(2, p);
    assert(!events.triggered[0] && !events.variables.count(3));
    events.variables[1] = 1;
    events.step(1, p);
    assert(events.triggered[0] && events.variables.at(3) == 1);
    events.step(2, p);
    assert(events.variables.at(3) == 1);
    // Reset a completed event. Clear its trigger and start a fresh delay.
    events.variables[2] = 2;
    events.step(0, p);
    assert(events.triggered[2] && !events.triggered[0]);
    events.step(.75, p);
    assert(!events.triggered[0]);
    events.step(.25, p);
    assert(events.triggered[0] && events.variables.at(3) == 2);
}

void volumes() {
    Mission m;
    Record volume{21, -meter, meter, -2 * meter, 2 * meter, 35 * meter, 40 * meter, 2};
    m.areas = {volume};
    m.events = {{{{0, 1, 10, 1, 21, -1, -1, 0}}, {complete}},
                {{{1, 2, 10, 10000, 21, -1, -1, 0}}, {complete}}};
    Player p(m.start);
    auto check = [&](double x, double y, double z, bool inside) {
        p.x = x;
        p.y = y;
        p.z = z;
        EventRuntime e(m);
        e.step(0, p);
        assert(e.triggered[0] == inside && e.triggered[1] != inside);
    };
    constexpr double unit = 1. / meter;
    check(-1, -2, 35, true);
    check(1, 2, 40, true);
    check(0, 0, 35 - unit, false);
    check(0, 0, 40 + unit, false);
    check(-1 - unit, 0, 38, false);
    check(0, 2 + unit, 38, false);
    m.areas[0][7] = 0;
    check(0, 0, -100, true);
    // Unknown and malformed volumes must not trigger a negated condition.
    for (int kind = 0; kind < 6; kind++) {
        m.areas = {volume};
        auto &a = m.areas.front();
        if (kind == 0)
            a[5] = a[6];
        if (kind == 1)
            std::swap(a[5], a[6]);
        if (kind == 2)
            a[7] = 3;
        if (kind == 3)
            a[1] = a[2];
        if (kind == 4)
            std::swap(a[3], a[4]);
        if (kind == 5)
            m.areas.push_back(volume);
        EventRuntime e(m);
        e.step(0, p);
        assert(!e.implemented[0] && !e.implemented[1] && e.fired == 0);
    }
}

void teamsAndTeleport() {
    Mission m;
    m.actorStart = 1;
    m.objects = {{6088, 40, 11, 42, 8, 90, "", 0, 0, 7},
                 {1696, 10, 1, 2, 3, 0, "", 9},
                 {1697, 11, 4, 5, 6, 0, "", 9},
                 {1697, 12, 7, 8, 9, 0, "", 8}};
    m.events = {{{}, {{0, 18, 0, 9, 7, -1, -1, 0}, {0, 16, 0, 9, 2, -1, -1, 0}}},
                {{equals(1, 1)}, {{0, 24, 0, 11, 1, -1, -1, 0}}},
                {{}, {{0, 16, 0, 9, 3, -1, -1, 0}}}};
    EventRuntime events(m);
    Patrol patrol(m);
    RouteRuntime routes(m);
    Player p(m.start);
    events.manageOrders();
    EventRuntime::Movement sim{routes.objects, {}};
    sim.issue = [&](const auto &commands) {
        assert(commands.size() == 2 && commands[0].teleport == 0 && commands[1].teleport == 0);
        return patrol.issue(routes, commands);
    };
    // No partial teleport or team change after a member has been replaced.
    routes.objects[2].id = 100;
    events.step(0, p, &sim);
    assert(!events.triggered[0] && routes.objects[1].x == 1 && events.life.find(10)->team == 0);
    routes.objects[2].id = 11;
    events.step(0, p, &sim);
    assert(events.triggered[0] && !events.implemented[2]);
    for (int i : {1, 2}) {
        auto &o = routes.objects[i];
        assert(o.x == 11 && o.y == 42 && o.z == 8 && o.heading == 90);
        assert(events.life.find(o.id)->team == 2);
    }
    assert(routes.objects[3].x == 7 && events.life.find(12)->team == 0);
    events.variables[1] = 1;
    events.step(0, p, &sim);
    assert(events.triggered[1] && events.life.find(10)->team == 2 &&
           events.life.find(11)->team == 1);
}

void retail(const std::filesystem::path &root) {
    auto m = load(root, "BH08");
    auto it =
        std::find_if(m.areas.begin(), m.areas.end(), [](const Record &a) { return a[0] == 21; });
    assert(it != m.areas.end() && (*it)[7] == 2);
    auto &a = *it;
    assert(a[5] == 35 * meter && a[6] == 40 * meter);
    Player p(m.start);
    p.x = (double(a[1]) + a[2]) / (2 * meter);
    p.y = (double(a[3]) + a[4]) / (2 * meter);
    p.z = 34.;
    EventRuntime e(m);
    e.step(0, p);
    assert(e.implemented.at(97) && !e.triggered.at(97));
    p.z = 35.;
    e.step(0, p);
    assert(e.triggered[97] && e.completed[0] && e.visible[1]);
    assert(e.variables.at(5) == 1);
    assert(std::find(e.dialogueRequests.begin(), e.dialogueRequests.end(), 34) !=
           e.dialogueRequests.end());
    assert(!e.life.find(940)->blind);
}
} // namespace
int main(int argc, char **argv) {
    variables();
    resets();
    volumes();
    teamsAndTeleport();
    if (argc > 1)
        retail(argv[1]);
    std::cout << "Mission script tests passed\n";
}
