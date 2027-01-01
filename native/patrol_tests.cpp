#include "patrol.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
namespace {
bool freeToMove(size_t) { return false; }
bool level(size_t, Vertex &v) {
    v.z = 2;
    return true;
}
Object object(int type, int ssn, double x, int route = 0, int point = 0) {
    Object o;
    o.type = type;
    o.id = ssn;
    o.x = x;
    o.route = route;
    o.waypoint = point;
    return o;
}
void initial() {
    Mission m;
    m.actorStart = 2;
    m.objects = {object(6005, 90, 1, 8), object(6005, 91, 8, 8, 1), object(1696, 12, 0, 8),
                 object(1550, 13, 0, 8)};
    m.events.resize(2);
    m.objects[2].advancement = 0;
    m.objects[0].advancement = 1;
    EventRuntime events(m);
    Player p(m.start);
    Patrol patrol(m);
    auto &o = m.objects[2];
    auto tick = [&](double dt) { patrol.step(dt, m.objects, p, events, freeToMove, level); };
    tick(1);
    assert(o.x == 0);
    events.triggered[0] = true;
    patrol.step(.1, m.objects, p, events, [](size_t) { return true; }, level);
    patrol.step(.1, m.objects, p, events, freeToMove, [](size_t, Vertex &) { return false; });
    assert(o.x == 0);
    tick(1);
    assert(o.x == 1 && o.z == 2 && patrol.visited(2, 8, 0));
    tick(1);
    assert(patrol.reached == 1 && !patrol.moving);
    events.triggered[1] = true;
    tick(1);
    assert(std::abs(o.x - 2.5) < .001 && o.heading == 90);
    assert(events.life.kill(12));
    tick(1);
    assert(!patrol.moving && m.objects[3].x == 0);
}
void circuit() {
    Mission m;
    m.actorStart = 2;
    m.objects = {object(6005, 90, 0, 8), object(6005, 91, 3, 8, 3), object(1696, 12, 0, 8)};
    m.objects[0].nextMarker = 3;
    m.objects[1].nextMarker = 0;
    EventRuntime events(m);
    Player p(m.start);
    Patrol patrol(m);
    auto tick = [&] { patrol.step(1, m.objects, p, events, freeToMove, level); };
    tick();
    tick();
    tick();
    assert(m.objects[2].x < 2 && m.objects[2].heading == -90);
    m.objects[2].waypoint = 3;
    assert(!patrol.lastPoint(m.objects, 2));
    assert(patrol.visited(2, 8, 3) && !patrol.visited(2, 8, 1));
    // Two overlapping arrival radii must yield back to the clock.
    m.objects[0].waypointDistance = m.objects[1].waypointDistance = 5;
    tick();
    assert(patrol.reached == 2);
}
// Group 47 walks the same triangle several times before the convoy
// reaches the ridge. Sample the turns as well as the straight sections.
void markaCircuit(const Mission &m) {
    Patrol patrol(m);
    EventRuntime events(m);
    Player player(m.start);
    auto objects = m.objects;
    auto guard = std::find_if(objects.begin(), objects.end(), [](const Object &o) {
        return o.id == 2560;
    });
    assert(guard != objects.end() && guard->route == 60);
    int tick = 0;
    auto check = [&](int t, double x, double y, double heading) {
        for (; tick < t; ++tick)
            patrol.step(1. / 62, objects, player, events, freeToMove, level);
        assert(std::hypot(guard->x - x, guard->y - y) < 1.);
        assert(std::abs(std::remainder(guard->heading - heading, 360.)) < 12);
    };
    check(238, 1624.39, 69.56, 336.95);
    check(366, 1623.44, 71.81, 157.72);
    check(763, 1630.39, 61.00, 147.49);
    check(1563, 1630.82, 54.51, 336.91);
    check(2811, 1634.91, 53.93, 147.42);
    check(4203, 1627.66, 65.10, 147.22);
    check(5027, 1631.23, 53.45, 337.05);
    check(5279, 1629.06, 58.54, 337.06);
    check(5608, 1624.82, 68.57, 337.05);
    check(5641, 1624.46, 69.59, 347.60);
}

void redirects() {
    Mission m;
    m.actorStart = 3;
    m.objects = {object(6005, 1, -5, 4), object(6005, 2, 20, 4, 1), object(6005, 3, 2, 5),
                 object(1696, 21, 0), object(1697, 22, 17)};
    m.objects[3].group = m.objects[4].group = 9;
    Record nearest{0, 1, 0, 9, 4, -1, -1, 0};
    Record redirect{0, 19, 0, 21, 5, 0, -1, 0};
    Record speed{0, 3, 30, 9, 9, -1, -1, 0};
    Record variable{0, 4, 1, 9, 2, -1, -1, 0};
    m.events = {{{}, {nearest, speed}, 0, 0, 4194304}, {{variable}, {redirect}}};
    Patrol patrol(m);
    EventRuntime events(m);
    Player p(m.start);
    auto tick = [&](double dt) { patrol.step(dt, m.objects, p, events, freeToMove, level); };
    tick(1);
    assert(patrol.fired == 1 && !patrol.moving);
    tick(.4);
    assert(std::abs(m.objects[3].x + 1) < .001 && std::abs(m.objects[4].x - 18) < .001);
    events.variables[9] = 2;
    tick(.5);
    assert(m.objects[3].route == 5 && m.objects[3].x > 0 && patrol.fired == 2);
    m.objects.push_back(object(6005, 4, 3, 5));
    Patrol duplicate(m);
    m.objects[3].x = 0;
    duplicate.step(.5, m.objects, p, events, freeToMove, level);
    assert(m.objects[3].x == 0);
}
void crossing(Mission m) {
    EventRuntime events(m);
    assert(events.implemented[1]);
    RouteRuntime routes(m);
    Patrol patrol(m);
    Player player(m.start);
    EventRuntime::Movement motion{routes.objects, [](size_t, int, int) { return false; }};
    motion.issue = [&](const auto &batch) { return patrol.issue(routes, batch); };
    const double departure = 144. / 62;
    events.step(departure - .01, player, &motion);
    assert(events.latched(1) && !events.triggered[1]);
    events.step(.01, player, &motion);
    assert(events.triggered[1] && events.visible[0]);
    size_t members = 0;
    for (size_t i = 0; i < routes.objects.size(); ++i) {
        auto &o = routes.objects[i];
        if (o.id != 1429 && o.id != 1431)
            continue;
        ++members;
        assert(o.route == 67 && o.waypoint < 7);
        for (int point : {7, 8}) {
            EventRuntime::Command c{i, o.id, false};
            c.route = 67;
            c.point = point;
            assert(!patrol.issue(routes, {c}));
        }
    }
    assert(members == 2);
    // Isolate path following from terrain, combat and subsequent orders.
    patrol.step(1900. / 62 - departure, routes.objects, player, events, freeToMove, level);
    for (const auto &o : routes.objects)
        if (o.id == 1429)
            assert(std::hypot(o.x - 486.7, o.y + 372.1) < 1.);
    patrol.step((3117. - 1900.) / 62, routes.objects, player, events, freeToMove, level);
    for (size_t i = 0; i < routes.objects.size(); ++i)
        if (routes.objects[i].id == 1429 || routes.objects[i].id == 1431)
            assert(patrol.visited(i, 67, 6));
    patrol.step(40, routes.objects, player, events, freeToMove, level);
    for (size_t i = 0; i < routes.objects.size(); ++i) {
        auto &o = routes.objects[i];
        if (o.id == 1429 || o.id == 1431) {
            assert(o.waypoint == 9 && patrol.visited(i, 67, 6));
            assert(!patrol.visited(i, 67, 7) && !patrol.visited(i, 67, 8));
        }
    }
    auto &order = m.events[1].actions.front();
    order[5] = 7;
    assert(!EventRuntime(m).implemented[1]);
    order[5] = -1;
    for (auto &o : m.objects)
        o.repeatedTail = false;
    assert(!EventRuntime(m).implemented[1]);
}
void following() {
    Mission m;
    m.actorStart = 1;
    m.objects = {object(6005, 1, -10, 8), object(1696, 11, 0), object(1697, 12, 6)};
    m.objects[1].group = 8;
    m.events = {{{}, {{0, 1, 0, 8, 125, 12, -1, 0}}}};
    Patrol patrol(m);
    EventRuntime events(m);
    RouteRuntime routes(m);
    Player p(m.start);
    auto &o = routes.objects[1];
    auto tick = [&](double dt) { patrol.step(dt, routes.objects, p, events, freeToMove, level); };
    tick(6);
    assert(patrol.fired == 1 && o.route == 125 && o.waypoint == 12);
    assert(std::abs(o.x - 5.25) < 1.e-7 && patrol.reached == 0);
    routes.objects[2].x = 3;
    tick(2);
    assert(std::abs(o.x - 3.75) < 1.e-7 && o.heading == -90);
    assert(events.life.kill(12));
    routes.objects[2].x = 12;
    tick(1);
    assert(!patrol.moving);
    EventRuntime::Command cmd{1, 11, false, 127, -1};
    assert(patrol.issue(routes, {cmd}));
    p.x = 10;
    tick(5);
    assert(std::abs(o.x - 8.5) < 1.e-7 && o.route == 127 && o.waypoint == -1);
    p.x = 20;
    p.alive = false;
    tick(1);
    assert(!patrol.moving);
    p.alive = true;
    tick(1);
    assert(std::abs(o.x - 10) < 1.e-7);
    cmd.point = 2;
    assert(!patrol.issue(routes, {cmd}));
    cmd.route = 126;
    assert(!patrol.issue(routes, {cmd}));
    cmd.point = -1;
    assert(patrol.issue(routes, {cmd}));
    tick(1);
    assert(!patrol.moving); // Group 8 has no other member.
    cmd.route = 125;
    cmd.point = 11;
    cmd.destination = 2;
    assert(!patrol.issue(routes, {cmd}));
    cmd.destination = 1;
    assert(patrol.issue(routes, {cmd}));
    tick(1);
    assert(!patrol.moving && o.route == 125 && o.waypoint == 11);
    cmd.route = 8;
    cmd.point = 0;
    cmd.destination = SIZE_MAX;
    assert(patrol.issue(routes, {cmd}));
    tick(1);
    // A numbered path uses the measured walking pace after leaving follow mode.
    assert(std::abs(o.x - 7.96) < 1.e-7);
    m.events = {{{}, {{0, 19, 0, 11, 127, 0, -1, 0}}}};
    Patrol preview(m);
    preview.step(1, m.objects, p, events, freeToMove, level);
    assert(m.objects[1].x > 1 && m.objects[1].route == 127);
}
void rescuedPilot() {
    Mission m;
    m.objects = {object(6368, 1101, 0, 127)};
    auto &pilot = m.objects.front();
    pilot.group = 21;
    pilot.team = 1;
    EventRuntime events(m);
    Patrol patrol(m);
    Player p(m.start);
    // Follow a right angle onto a narrow walkway. Cutting the corner
    // would take the pilot off the walkway and leave him behind.
    auto walkway = [](size_t, Vertex &v) {
        return std::abs(v.y) < 1 || std::abs(v.x - 20) < 1;
    };
    for (int n = 0; n < 100; ++n) {
        p.x = std::min(20., n * .5);
        p.y = std::clamp(n * .5 - 20, 0., 20.);
        patrol.step(.1, m.objects, p, events, freeToMove, walkway);
    }
    assert(std::abs(pilot.x - 20) < .1 && pilot.y > 14 && pilot.y < 19);
}
void playerSquad() {
    Mission m;
    m.objects = {object(1744, 132, 0, 126), object(1744, 133, 0, 126), object(1745, 134, 0, 126),
                 object(1696, 135, 0, 126)};
    for (auto &o : m.objects) {
        o.group = 1;
        o.team = o.id == 135 ? 2 : 1;
    }
    EventRuntime e(m);
    Patrol patrol(m);
    Player p(m.start);
    auto tick = [&] { patrol.step(.1, m.objects, p, e, freeToMove, level); };
    for (int n = 0; n < 40; ++n) {
        p.x += .5;
        tick();
    }
    for (int n = 0; n < 32; ++n) {
        p.y += .5;
        tick();
    }
    for (int n = 0; n < 24; ++n)
        tick();
    for (int i = 0; i < 3; ++i) {
        auto &o = m.objects[i];
        auto range = std::hypot(o.x - p.x, o.y - p.y);
        assert(range >= 2 && range <= 7 && !patrol.visited(i, 126, 0));
        for (int j = 0; j < i; ++j)
            assert(std::hypot(o.x - m.objects[j].x, o.y - m.objects[j].y) > 1);
    }
    assert(m.objects.back().x == 0 && m.objects.back().y == 0);
    p.carrier = 15;
    for (int i = 0; i < 20; ++i) {
        p.y += 1;
        tick();
        assert(!patrol.moving);
    }
    p.carrier = 0;
    for (int i = 0; i < 8; ++i) {
        tick();
        assert(!patrol.moving);
    }
    p.alive = false;
    for (int i = 0; i < 20; ++i) {
        p.x -= 1;
        tick();
        assert(!patrol.moving);
    }
}
void groupFollow() {
    Mission m;
    m.actorStart = 2;
    m.objects = {object(6005, 10, 30, 7), object(6005, 11, -30, 8), object(1696, 21, 0, 126),
                 object(1696, 22, 6, 7),  object(1696, 23, -6),     object(1696, 24, -12, 8)};
    for (size_t i = 2; i < 5; i++)
        m.objects[i].group = 9;
    m.objects[5].group = 10;
    Patrol patrol(m);
    EventRuntime events(m);
    RouteRuntime routes(m);
    Player p(m.start);
    auto tick = [&]() { patrol.step(1, routes.objects, p, events, freeToMove, level); };
    auto &follower = routes.objects[2];
    tick();
    assert(std::abs(follower.x - 1.5) < 1.e-6);
    // A second leader would make this ambiguous. Killing the first
    // leader should redirect the follower without another command.
    assert(patrol.issue(routes, {{4, 23, false, 8, 0}}));
    tick();
    assert(std::abs(follower.x - 1.5) < 1.e-6);
    assert(events.life.kill(22));
    tick();
    assert(std::abs(follower.x) < 1.e-6);
    assert(patrol.issue(routes, {{4, 23, false, 126, -1}}));
    tick();
    assert(std::abs(follower.x) < 1.e-6);
    assert(!patrol.visited(2, 7, 0) && !patrol.visited(2, 8, 0));

    // Standalone preview: member 22 has already reached the group's
    // first point while 21 has not. This is sufficient to dispatch.
    m.objects[2].route = 0;
    m.objects[3].x = 30;
    m.events = {{{{0, 1, 7, 9, 7, 0, -1, 0}}, {{0, 19, 0, 21, 126, -1, -1, 0}}}};
    Patrol preview(m);
    EventRuntime dispatch(m);
    preview.step(.5, m.objects, p, dispatch, freeToMove, level);
    assert(preview.visited(3, 7, 0) && !preview.visited(2, 7, 0));
    assert(preview.fired == 1 && m.objects[2].route == 126 && m.objects[2].x > 0);
}
void coordinated() {
    Mission m;
    m.actorStart = 2;
    m.objects = {object(6088, 1, 14, 0, 7), object(1476, 2, -10), object(1696, 3, 0),
                 object(1697, 4, 5)};
    m.events = {{{},
                 {{0, 26, 0, 2, 7, -1, -1, 0},
                  {0, 19, 0, 3, 125, 2, -1, 0},
                  {0, 19, 0, 4, 127, -1, -1, 0}}}};
    RouteRuntime routes(m);
    Patrol patrol(m);
    EventRuntime events(m);
    events.manageOrders();
    Player p(m.start);
    EventRuntime::Movement movement{routes.objects, {}};
    movement.issue = [&](const auto &requests) { return patrol.issue(routes, requests); };
    events.step(.01, p, &movement);
    assert(events.triggered[0] && routes.objects[1].x == 14);
    patrol.step(.5, routes.objects, p, events, freeToMove, level);
    assert(!patrol.fired && patrol.moving == 2);
    assert(routes.objects[2].x > 0 && routes.objects[3].x < 5);
}
void beyondLastPoint() {
    Mission m;
    m.start = object(6001, 90, 15);
    m.actorStart = 3;
    m.objects = {object(6005, 10, -20, 23), object(6005, 11, -40, 23, 1),
                 object(6088, 12, 3, 0, 1), object(1765, 4235, 0)};
    m.events = {{{}, {{0, 26, 0, 4235, 1, -1, -1, 0}, {0, 19, 0, 4235, 23, 2, -1, 0},
                      {0, 5, 1, 1, 2, -1, -1, 0}}}};
    RouteRuntime routes(m);
    Patrol patrol(m);
    EventRuntime events(m);
    events.manageOrders();
    Player p(m.start);
    p.x = -50;
    EventRuntime::Movement movement{routes.objects, {}};
    movement.issue = [&](const auto &orders) { return patrol.issue(routes, orders); };
    events.step(.1, p, &movement);
    auto &soldier = routes.objects.back();
    assert(events.triggered[0] && events.variables.at(1) == 2 && soldier.x == 3);
    patrol.step(10, routes.objects, p, events, freeToMove, level);
    assert(std::abs(soldier.x - m.start.x) < .3 && !patrol.visited(3, 23, 2));
    assert(patrol.issue(routes, {{3, 4235, false, 23, 0}}));
    patrol.step(1, routes.objects, p, events, freeToMove, level);
    assert(soldier.x < 14);
    auto bad = m;
    bad.profile = SimulationProfile::Squad;
    assert(!EventRuntime(bad).implemented[0]);
    bad = m;
    bad.objects[1].waypoint = 0;
    assert(!EventRuntime(bad).implemented[0]);
    bad.objects[1].waypoint = 3;
    assert(!EventRuntime(bad).implemented[0]);
    bad = m;
    bad.events[0].actions[1][5] = 3;
    assert(!EventRuntime(bad).implemented[0]);
    bad = m;
    bad.objects.back().type = 1276;
    bad.objects.back().model = "G_Jeep";
    assert(!EventRuntime(bad).implemented[0]);
}
void teleportBatch() {
    Mission m;
    m.actorStart = 4;
    m.objects = {object(6005, 10, -15, 5), object(6005, 11, 20, 5, 1), object(6088, 12, 18),
                 object(1476, 13, -4), object(1696, 14, -10)};
    m.objects[2].y = 2;
    m.objects[2].z = 11;
    m.objects[2].heading = 91;
    Patrol patrol(m);
    RouteRuntime routes(m);
    EventRuntime::Command move{4, 14, false}, scenery{3, 13, false}, redirect{4, 14, false, 5, -1};
    move.teleport = scenery.teleport = 2;
    auto &o = routes.objects[4];
    auto &prop = routes.objects[3];
    EventRuntime::Command invalid = move;
    invalid.teleport = 0;
    assert(!patrol.issue(routes, {move, scenery, invalid}));
    assert(o.x == -10 && prop.x == -4);
    invalid.teleport = 5;
    assert(!patrol.issue(routes, {move, scenery, invalid}));
    invalid.teleport = 2;
    invalid.id = 13;
    assert(!patrol.issue(routes, {move, scenery, invalid}));
    assert(o.x == -10 && prop.x == -4);
    assert(patrol.issue(routes, {move, scenery, redirect}));
    assert(o.x == 18 && o.y == 2 && o.z == 11 && o.heading == 91);
    assert(prop.x == 18 && prop.y == 2 && prop.z == 11 && prop.heading == 91);
    assert(o.route == 5 && o.waypoint == 1);
    RouteRuntime previous(m);
    assert(patrol.issue(previous, {redirect, move}));
    assert(previous.objects[4].x == 18 && previous.objects[4].waypoint == 0);
}
} // namespace
int main(int argc, char **argv) {
    initial();
    circuit();
    redirects();
    following();
    teleportBatch();
    beyondLastPoint();
    coordinated();
    groupFollow();
    playerSquad();
    rescuedPilot();
    if (argc < 2)
        return 0;
    size_t total = 0;
    for (auto &code : catalog(argv[1])) {
        auto m = load(argv[1], code);
        if (code == "BH01")
            markaCircuit(m);
        if (code == "BH02")
            crossing(m);
        auto objects = m.objects;
        Patrol patrol(m);
        EventRuntime events(m);
        Player player(m.start);
        patrol.step(.25, objects, player, events, freeToMove, level);
        total += patrol.moving;
        for (auto &actor : actors(m)) {
            auto &before = m.objects[actor.object];
            auto &after = objects[actor.object];
            double delta = std::hypot(before.x - after.x, before.y - after.y);
            if (actor.carrier >= 0 || actor.model == "croc")
                assert(delta == 0);
            if (code == "BH01" && actor.ssn == 2560)
                assert(delta > .1 && after.x < before.x && after.y > before.y);
            if (code == "TS01" && actor.ssn == 25)
                assert(before.advancement == 29 && delta == 0);
        }
    }
    std::cout << total << " infantry moving in first quarter second\n";
}
