#include "patrol.hpp"
#include <cassert>

using namespace bhd;
namespace {
// Use the same mutable positions for mission predicates, patrols and drivers.
struct Simulation {
    Player player;
    EventRuntime events;
    RouteRuntime routes;
    Patrol patrol;
    size_t attempts = 0;

    explicit Simulation(const Mission &m) : player(m.start), events(m), routes(m), patrol(m) {
        events.manageOrders();
    }
    void tick(double dt = 0) {
        EventRuntime::Movement movement{routes.objects,
                                        [&](size_t i, int route, int n) {
                                            return patrol.visited(i, route, n) ||
                                                   routes.visited(i, route, n);
                                        },
                                        [&](size_t i) { return routes.dispatched(i); },
                                        [&](const auto &batch) {
                                            ++attempts;
                                            return patrol.issue(routes, batch);
                                        }};
        events.step(dt, player, &movement);
    }
    void move(double dt) {
        routes.step(dt, player, events);
        patrol.step(
            dt, routes.objects, player, events, [](size_t) { return false; },
            [](size_t, Vertex &) { return true; });
    }
};

Object object(int type, int id, double x, int route = 0, int point = 0) {
    Object o;
    o.type = type;
    o.id = id;
    o.x = x;
    o.route = route;
    o.waypoint = point;
    return o;
}

constexpr Record complete{0, 14, 0, 1, -1, -1, -1, 0};
constexpr Record afterFirst{0, 3, 0, 0, -1, -1, -1, 0};

Mission convoy() {
    Mission m;
    m.actorStart = 3;
    m.objects = {object(6005, 1, -10, 7), object(6005, 2, 10, 7, 1), object(1286, 21, -5),
                 object(1696, 22, 0)};
    m.objects[2].model = "gu_s";
    m.objects[2].group = m.objects[3].group = 9;
    m.events = {
        {{},
         {{0, 5, 1, 10, 3, -1, -1, 0}, {0, 3, 30, 9, 9, -1, -1, 0}, {0, 1, 0, 9, 7, -1, -1, 0}}},
        {{afterFirst}, {complete}}};
    return m;
}

void aircraftOrders() {
    auto m = convoy();
    m.events = {{{}, {{0, 3, 28, 9, 4, -1, -1, 0}, complete}}};
    // A truck and an infantryman cannot receive a helicopter landing.
    assert(EventRuntime(m).unsupported == 1);
    auto &h = m.objects[2];
    h.type = 1269;
    h.model = "h_bhawk";
    h.z = 20;
    assert(EventRuntime(m).unsupported == 1);
    m.objects[3].group = 0;
    EventRuntime events(m);
    RouteRuntime routes(m);
    Player p(m.start);
    events.step(1, p);
    assert(!events.completed[0]);
    EventRuntime::Movement movement{routes.objects, {}};
    movement.issue = [&](const auto &batch) {
        assert(batch.size() == 1 && batch[0].flight == EventRuntime::Command::Land);
        routes.landing[batch[0].index] = 4;
        return true;
    };
    events.step(0, p, &movement);
    assert(events.completed[0]);
    EventRuntime::Command depart{2, 21, true};
    depart.patrol = 36;
    depart.route = 7;
    depart.point = 0;
    routes.command(depart);
    routes.step(1, p, events);
    auto &rider = routes.objects[2];
    assert(rider.z < 20 && rider.z > 4 && rider.x == -5);
    routes.step(10, p, events);
    assert(rider.z == 4 && rider.x == -5 && !routes.moving && routes.speed(2) == 36);
    depart.flight = EventRuntime::Command::Takeoff;
    depart.patrol = -1;
    routes.command(depart);
    routes.step(.1, p, events);
    assert(routes.landing.empty() && rider.x < -5);
}

void mixed() {
    Simulation s(convoy());
    assert(s.events.directs(0) && !s.events.directs(1));
    auto &truck = s.routes.objects[2];
    auto &walker = s.routes.objects[3];
    // The truck has a unique nearest point, the walker is exactly between them.
    // Neither the driver nor the side effects can run ahead of the full batch.
    s.tick();
    s.move(.25);
    assert(s.attempts == 1 && !s.events.fired && !s.events.completed[0]);
    assert(!truck.route && !walker.route && !s.routes.speed(2));
    assert(!s.routes.fired && !s.patrol.fired && s.events.variables.empty());
    walker.x = 3;
    walker.id = 99; // replaced SSN at the original object index
    s.tick();
    assert(s.attempts == 2 && !truck.route && !s.events.fired && s.events.groups.empty());
    walker.id = 22;
    s.tick();
    assert(s.attempts == 3 && s.events.fired == 2 && s.events.completed[0]);
    assert(s.events.variables.at(10) == 3 && s.events.groups.at(9).patrol == 9);
    assert(truck.route == 7 && truck.waypoint == 0 && s.routes.speed(2) == 9);
    assert(walker.route == 7 && walker.waypoint == 1);
    s.move(.4);
    assert(truck.x < -5 && std::abs(walker.x - 4) < 1.e-6);
    s.tick();
    assert(s.attempts == 3 && s.events.fired == 2);
}

void clearRoute() {
    auto m = convoy();
    m.objects[3].x = 3;
    m.events[1].actions = {{0, 1, 0, 9, 0, -1, -1, 0}};
    m.events[1].delay = 4194304;
    Simulation s(m);
    s.tick();
    s.move(1);
    auto &truck = s.routes.objects[2];
    auto &walker = s.routes.objects[3];
    assert(truck.route == 7 && walker.route == 7);
    s.tick(1);
    assert(s.events.triggered[1] && !truck.route && !walker.route);
    assert(s.routes.speed(2) == 9);
    double x = truck.x, y = walker.x;
    s.move(1);
    assert(truck.x == x && walker.x == y);
    m.events[1].actions = {{0, 19, 0, 22, 0, 0, -1, 0}};
    Simulation single(m);
    single.tick();
    single.tick(1);
    assert(single.routes.objects[2].route == 7 && !single.routes.objects[3].route);
    m.events[1].actions[0][5] = 2;
    assert(!EventRuntime(m).implemented[1]);
}

void follow() {
    Mission m;
    m.objects = {object(1696, 41, 0), object(1697, 42, 6)};
    m.events = {{{}, {{0, 19, 0, 41, 125, 42, -1, 0}}},
                {{{0, 4, 1, 1, 1, -1, -1, 0}}, {{0, 19, 0, 41, 127, 0, -1, 0}}}};
    Simulation s(m);
    auto &walker = s.routes.objects[0];
    auto &target = s.routes.objects[1];
    target.id = 43;
    s.tick();
    assert(!s.events.fired && !walker.route);
    target.id = 42;
    s.tick();
    target.x = 4;
    s.move(4);
    assert(walker.route == 125 && walker.waypoint == 42 && std::abs(walker.x - 3.25) < 1.e-6);
    s.events.variables[1] = 1;
    s.player.x = -2;
    s.tick();
    s.move(4);
    assert(walker.route == 127 && std::abs(walker.x + .5) < 1.e-6 && s.events.fired == 2);
}

void relocation() {
    auto m = convoy();
    m.objects[2] = object(6088, 812, 8, 0, 52);
    m.objects[2].y = 2;
    m.objects[2].z = 9;
    m.objects[2].heading = 27;
    m.objects[3].x = -8;
    m.events[0].actions = {{0, 26, 0, 22, 52, -1, -1, 0}, {0, 19, 0, 22, 7, -1, -1, 0}};
    Simulation s(m);
    s.tick();
    auto &o = s.routes.objects[3];
    assert(s.events.completed[0] && o.x == 8 && o.y == 2 && o.z == 9 && o.heading == 27);
    assert(o.route == 7 && o.waypoint == 1); // nearest after the teleport
    m.objects.insert(m.objects.begin(), object(6088, 813, -8, 0, 52));
    ++m.actorStart;
    Simulation ambiguous(m);
    ambiguous.tick();
    assert(!ambiguous.attempts && !ambiguous.events.implemented[0]);
    assert(!ambiguous.events.implemented[1] && !ambiguous.events.completed[0]);
}

void arithmetic() {
    Mission m;
    m.events = {{{},
                 {{0, 5, 1, 1, 12, -1, -1, 0},
                  {0, 5, 2, 1, 7, -1, -1, 0},
                  {0, 5, 3, 1, 3, -1, -1, 0},
                  {0, 5, 4, 2, -1, -1, -1, 0},
                  {0, 5, 5, 3, -1, -1, -1, 0},
                  {0, 5, 4, 4, -1, -1, -1, 0}}},
                {{}, {complete, {0, 5, 4, 1, 8, -1, -1, 0}}}};
    Simulation s(m);
    auto &v = s.events.variables;
    v[4] = INT32_MAX;
    s.tick();
    assert(v.at(1) == 16 && v.at(2) == 1 && v.at(3) == -1 && v.at(4) == INT32_MIN);
    assert(!s.events.completed[0] && !s.events.implemented[1]);
}

void retail(const std::filesystem::path &root) {
    auto m = load(root, "TS08");
    Simulation s(m);
    s.tick();
    for (int i : {5, 6}) {
        assert(s.events.directs(i) && s.events.triggered.at(i));
        auto &objects = s.routes.objects;
        int ssn = i == 5 ? 2523 : 2525;
        auto it =
            std::find_if(objects.begin(), objects.end(), [&](auto &o) { return o.id == ssn; });
        assert(it != objects.end() && it->route == i + 2 && it->waypoint == 0);
    }
}
} // namespace

int main(int argc, char **argv) {
    aircraftOrders();
    mixed();
    clearRoute();
    follow();
    relocation();
    arithmetic();
    if (argc == 2)
        retail(argv[1]);
}
