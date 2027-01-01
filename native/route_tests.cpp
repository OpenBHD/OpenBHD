#include "routes.hpp"
#include "patrol.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace bhd;
namespace {
void altitudeOrders() {
    Mission m;
    m.objects = {{1272, 100, 0, 285, 80, 0, "H_BHawk", 20},
                 {6005, 211, 0, 580, 80, 0, "", 0, 2, 0},
                 {6005, 212, 0, 880, 80, 0, "", 0, 2, 1}};
    m.actorStart = m.objects.size();
    EventRuntime events(m);
    Player player(m.start);
    auto distance = [&](int speed, bool before) {
        RouteRuntime routes(m);
        EventRuntime::Command order{0, 100, true};
        order.patrol = speed;
        if (before)
            routes.command(order);
        EventRuntime::Command flight{0, 100, true};
        flight.route = 2;
        flight.point = 0;
        flight.waypointZ = 1;
        routes.command(flight);
        if (!before)
            routes.command(order);
        routes.step(783. / 62, player, events);
        return routes.objects[0].y - 285;
    };
    // probe_aircraft.py --flight, third save at tick 783.
    assert(std::abs(distance(-1, false) - 341.36) < 3);
    assert(distance(0, false) == 0 && distance(0, true) == 0);
    assert(std::abs(distance(25, true) - 120.19) < 3);
    assert(std::abs(distance(110, false) - 524.69) < 16);
    m.profile = SimulationProfile::Squad;
    assert(distance(-1, false) == 0);
}

void testOrders() {
    Mission m;
    m.objects = {{1286, 19, 0, 0, 0, 0, "G_Jeep", 3},
                 {6005, 10, 0, 20, 0, 0, "", 0, 5, 1},
                 {6005, 20, 0, 10, 0, 0, "", 0, 5, 0},
                 {6005, 30, 0, 40, 0, 0, "", 0, 5, 3}};
    m.events.resize(2);
    m.events[0].actions = {{0, 1, 0, 3, 5, -1, -1, 0}, {0, 3, 30, 3, 36, -1, -1, 0}};
    m.events[0].delay = 4194304;
    m.events[1].triggers = {{0, 1, 7, 3, 5, 0, -1, 0}};
    m.events[1].actions = {{0, 21, 30, 19, 18, -1, -1, 0}};
    EventRuntime events(m);
    Player p(m.start);
    RouteRuntime r(m);
    r.step(.5, p, events);
    assert(!r.fired && r.objects[0].y == 0);
    r.step(1, p, events);
    assert(r.fired == 1 && std::abs(r.objects[0].y - 5) < .001);
    r.step(1, p, events);
    assert(r.fired == 2 && r.reached == 1 && r.speed(0) == 18);
    assert(std::abs(r.objects[0].y - 12.5) < .001);
    r.step(3, p, events);
    assert(r.reached == 2 && r.objects[0].y == 20 && r.moving == 0);
    assert(!events.fired && !events.triggered[0]);
    m.events[0].triggers.push_back({1, 99, 10, 1, 1, -1, -1, 0});
    RouteRuntime unsupported(m);
    unsupported.step(4, p, events);
    assert(unsupported.fired == 0 && unsupported.objects[0].y == 0);
    m.events[0].triggers.clear();
    m.objects[0].y = 18;
    RouteRuntime nearest(m);
    nearest.step(1.05, p, events);
    assert(nearest.objects[0].waypoint == 1 && nearest.objects[0].y > 18);
    assert(events.life.kill(19));
    auto y = nearest.objects[0].y;
    nearest.step(1, p, events);
    assert(nearest.objects[0].y == y);
    events = EventRuntime(m);
    m.objects[0].y = 0;
    m.events[0].actions[0][5] = 0;
    m.objects.push_back(m.objects[2]);
    RouteRuntime duplicate(m);
    duplicate.step(4, p, events);
    assert(!duplicate.moving && duplicate.objects[0].y == 0);
}

void vehicleLists() {
    // Same geometry and command, with the BMS table stored in reverse object order.
    for (int type : {1276, 1239}) {
        for (bool numbered : {false, true}) {
            Mission m;
            m.objects = {{type, 19, 0, 0, 0, 0, "G_Jeep", 3},
                         {6005, 10, 32, 15, 0, 0, "", 0, 5},
                         {6005, 11, 15, 70, 0, 0, "", 0, 5},
                         {6005, 12, 0, 40, 0, 0, "", 0, 5}};
            for (int j = 0; j < 3; ++j) {
                auto &point = m.objects[3 - j];
                if (numbered)
                    point.waypoint = j;
                else
                    point.vehiclePoint = j;
            }
            m.events = {{{}, {{0, 1, 0, 3, 5, 0, -1, 0}}}};
            EventRuntime events(m);
            assert(events.implemented[0]);
            events.manageOrders();
            RouteRuntime routes(m);
            Patrol patrol(m);
            Player player(m.start);
            EventRuntime::Movement motion{routes.objects, [](size_t, int, int) { return false; }};
            motion.issue = [&](const auto &batch) { return patrol.issue(routes, batch); };
            events.step(0, player, &motion);
            assert(events.triggered[0] && routes.objects[0].route == 5);
            routes.step(256. / 62, player, events);
            auto &jeep = routes.objects[0];
            assert(jeep.x == 0 && jeep.y > 26 && jeep.y < 31);
            routes.step((712. - 256) / 62, player, events);
            assert(jeep.waypoint == 2 && jeep.y > 56 && jeep.x > 24);
            routes.step(8, player, events);
            assert(routes.reached == 3 && std::hypot(jeep.x - 32, jeep.y - 11) < 2);
            auto end = jeep.y;
            routes.step(1, player, events);
            assert(end == jeep.y);
            RouteRuntime stopped(m);
            assert(patrol.issue(stopped, {{0, 19, true, 5, 0, 0, 0}}));
            stopped.step(6, player, events);
            assert(!stopped.moving && stopped.objects[0].y == 0);
            if (!numbered) {
                assert(!patrol.issue(stopped, {{0, 19, true, 5, 1}}));
                m.legacyVehiclePaths = true;
                assert(!EventRuntime(m).implemented[0]);
                assert(!RouteRuntime(m).unnumberedStart(5));
            }
        }
    }
}

void emptyDispatch() {
    Mission m;
    m.objects = {{1239, 19, 0, 0, 0, 0, "G_Jeep", 57},
                 {1274, 20, 56, 0, 0, 0, "G_Jeep", 57},
                 {6005, 21, 0, 40, 0, 0, "", 0, 65}};
    m.events = {{{}, {{0, 1, 0, 57, 65, 0, -1, 0}}},
                {{}, {{0, 1, 0, 57, 57, 0, -1, 0}, {0, 5, 1, 1, 2, -1, -1, 0}}},
                {{{0, 3, 0, 1, -1, -1, -1, 0}, {0, 4, 1, 1, 2, -1, -1, 0}},
                 {{0, 35, 0, 1, 1, -1, -1, 0}}}};
    m.events[1].delay = 3 * 64 * 65536;
    assert(!EventRuntime(m).implemented[1]);
    m.emptyOneWay[57] = true;
    for (int hz : {32, 62, 64, 125}) {
        EventRuntime events(m);
        events.manageOrders();
        RouteRuntime routes(m);
        Patrol patrol(m);
        Player p(m.start);
        EventRuntime::Movement motion{routes.objects, [](size_t, int, int) { return false; }};
        motion.issue = [&](const auto &batch) { return patrol.issue(routes, batch); };
        auto advance = [&](int seconds) {
            for (int i = 0; i < hz * seconds; ++i) {
                events.step(1. / hz, p, &motion);
                routes.step(1. / hz, p, events);
            }
        };
        advance(2);
        assert(events.triggered[0] && !events.triggered[1] && !events.triggered[2]);
        advance(2);
        assert(events.triggered[1] && events.triggered[2]);
        assert(routes.objects[0].route == 57 && routes.objects[1].route == 57);
        const auto y = routes.objects[0].y;
        advance(4);
        auto &a = routes.objects[0], &b = routes.objects[1];
        assert(a.y > y && std::hypot(a.x, a.y - 31.94) < 3);
        assert(std::hypot(b.x - 32.55, b.y - 21.18) < 4);
        auto first = a.y, second = b.y;
        advance(3);
        assert(a.y == first && b.y == second && !routes.reached);
    }
    m.objects[1].type = 1216;
    assert(!EventRuntime(m).implemented[1]);
    m.objects[1].type = 1274;
    m.legacyVehiclePaths = true;
    assert(!EventRuntime(m).implemented[1]);
}

void circuit() {
    Mission m;
    m.objects = {{1286, 19, 0, 0, 0, 0, "G_Jeep", 3},
                 {6005, 10, 0, 10, 0, 0, "", 0, 5, 3},
                 {6005, 20, 0, 0, 0, 0, "", 0, 5, 0}};
    m.objects[1].nextMarker = 0;
    m.objects[2].nextMarker = 3;
    m.events = {{{}, {{0, 1, 0, 3, 5, 0, -1, 0}, {0, 3, 30, 3, 36, -1, -1, 0}}}};
    EventRuntime events(m);
    Player p(m.start);
    RouteRuntime r(m);
    r.step(1.5, p, events);
    assert(std::abs(r.objects[0].y - 5) < .01 && r.objects[0].waypoint == 0);
    assert(!r.visited(0, 5, 1) && r.visited(0, 5, 3));
    r.step(2, p, events);
    assert(r.reached >= 4 && r.moving);
    m.objects[1].y = 0;
    RouteRuntime coincident(m);
    coincident.step(1, p, events);
    assert(coincident.reached <= 120);
}

void highRateCarrier() {
    Mission m;
    m.objects = {{1286, 19, 0, 0, 0, 0, "G_Jeep", 3},
                 {6005, 20, 0, 40, 0, 0, "", 0, 5, 0}};
    m.events = {{{}, {{0, 1, 0, 3, 5, 0, -1, 0}, {0, 3, 30, 3, 36, -1, -1, 0}}}};
    EventRuntime events(m);
    Player p(m.start);
    for (int hz : {32, 40, 64, 125}) {
        RouteRuntime r(m);
        int repeats = 0;
        assert(r.step(1., p, events));
        double previous = r.objects[0].y + r.presentationOffset(0)[1];
        for (int frame = 0; frame < hz; ++frame) {
            const double before = r.objects[0].y;
            bool sampled = r.step(1. / hz, p, events);
            const double actual = r.objects[0].y;
            assert(sampled == (actual > before));
            if (!sampled) ++repeats;
            const double visible = actual + r.presentationOffset(0)[1];
            assert(std::abs(visible - previous - 10. / hz) < 1.e-8);
            previous = visible;
        }
        assert(repeats == std::max(0, hz - 60));
        assert(std::abs(r.objects[0].y - 20.) < 1.e-8);
    }
}

void verticalLeg() {
    Mission m;
    m.objects = {{1289, 7, 0, 0, 10, 0, "h_bhawk", 1, 5, 0},
                 {6005, 8, 0, 0, 20, 0, "", 0, 5, 0}};
    RouteRuntime r(m);
    EventRuntime events(m);
    Player p(m.start);
    r.command({0, 7, true, 5, 0, 50, -1});
    r.step(1, p, events);
    assert(!r.reached && std::abs(r.objects.front().z - 14) < .001);
    r.step(2, p, events);
    assert(r.reached == 1 && std::abs(r.objects.front().z - 19.9) < .001);
}

void formation(const Mission &mission) {
    RouteRuntime r(mission);
    EventRuntime events(mission);
    Player p(mission.start);
    const auto &lead = r.objects.at(r.carrier);
    auto escort = std::find_if(r.objects.begin(), r.objects.end(),
                               [](const Object &o) { return o.id == 72; });
    assert(lead.id == 69 && escort != r.objects.end());
    // Neutral TS01 retail saves. Both aircraft are on the second leg,
    // level at its destination height, despite arriving from opposite slopes.
    int previous = 0;
    auto check = [&](int tick, double x, double y, double ex, double ey) {
        r.step((tick - previous) / 62., p, events);
        previous = tick;
        assert(lead.waypoint == 1 && escort->waypoint == 1);
        assert(std::hypot(lead.x - x, lead.y - y, lead.z - 74.90) < .75);
        assert(std::hypot(escort->x - ex, escort->y - ey, escort->z - 56.35) < .75);
        assert(std::abs(lead.heading - 2.99) < .2 && std::abs(escort->heading - 4.7) < .2);
    };
    check(981, -1517.76, -1330.97, -1491.09, -1298.83);
    check(1015, -1517.14, -1319.17, -1490.13, -1287.14);
    check(1328, -1511.46, -1210.97, -1481.30, -1179.51);
}

void embassyApproach(const Mission &mission) {
    RouteRuntime routes(mission);
    EventRuntime events(mission);
    Player p(mission.start);
    events.step(0, p);
    const auto &lead = routes.objects.at(routes.carrier);
    auto escort = std::find_if(routes.objects.begin(), routes.objects.end(),
                               [](const Object &o) { return o.id == 2337; });
    assert(lead.id == 761 && escort != routes.objects.end());
    int previous = 0;
    auto check = [&](int tick, double x, double y, double ex, double ey, double tolerance) {
        routes.step((tick - previous) / 62., p, events);
        previous = tick;
        assert(std::hypot(lead.x - x, lead.y - y) < tolerance);
        assert(std::hypot(escort->x - ex, escort->y - ey) < tolerance);
    };
    // Retail saves measure the run-up, first turn and circuit separately.
    check(215, 2423.56, 1480.59, 2417.60, 1493.75, .6);
    check(351, 2365.77, 1508.82, 2360.16, 1522.94, .6);
    check(713, 2211.33, 1584.28, 2206.73, 1600.92, .6);
    check(1218, 1995.83, 1689.60, 1992.76, 1709.73, .6);
    assert(std::abs(lead.z - 54.81) < .1 && std::abs(escort->z - 54.81) < .1);
    check(1344, 1942.06, 1715.90, 1940.36, 1736.36, .6);
    check(1463, 1896.27, 1741.99, 1911.85, 1774.55, 5.);
    assert(std::abs(std::remainder(lead.heading - 321.75, 360.)) < 3.);
    assert(std::abs(std::remainder(escort->heading - 337.58, 360.)) < 5.);
    check(1596, 1879.13, 1800.02, 1893.76, 1826.52, 4.);
    check(1607, 1878.29, 1803.76, 1892.21, 1831.51, 4.);
    assert(!routes.visited(routes.carrier, 19, 1));
    check(1892, 1858.06, 1934.36, 1855.47, 1958.08, 4.);
    check(2035, 1854.88, 1993.27, 1857.18, 2015.17, 11.);
    check(2203, 1879.09, 2059.80, 1910.53, 2056.15, 7.);
    assert(routes.visited(routes.carrier, 19, 4));
    assert(std::abs(std::remainder(lead.heading - 41.73, 360.)) < 4.);
    check(2538, 1970.81, 2008.49, 1978.78, 1964.99, 8.);
}

void markaDeparture(const Mission &mission) {
    Player p(mission.start);
    EventRuntime events(mission);
    RouteRuntime routes(mission);
    events.step(0, p);
    int previous = 0;
    auto check = [&](int tick, int id, double x, double y, double tolerance) {
        routes.step((tick - previous) / 62., p, events);
        previous = tick;
        auto it = std::find_if(routes.objects.begin(), routes.objects.end(),
                               [&](const auto &o) { return o.id == id; });
        assert(it != routes.objects.end() && std::hypot(it->x - x, it->y - y) < tolerance);
    };
    check(238, 4, 1576.18, -223.81, .5);
    check(366, 4, 1571.51, -219.45, 1.);
    check(484, 4, 1568.32, -213.98, 1.5);
    check(527, 4, 1568.03, -211.64, 1.5);
    assert(!routes.dispatched(8));
    check(763, 4, 1579.03, -196.53, 1.5);
    assert(routes.dispatched(8));
    check(1139, 9, 1587.05, -191.81, 3.);
    check(1139, 3, 1570.23, -209.43, 1.);
    check(1139, 4, 1613.91, -184.88, 1.5);
    check(1139, 5, 1567.71, -225.53, 1.5);
    check(1563, 486, 1570.27, -210.43, .5);
    assert(routes.dispatched(12));
    check(1563, 4, 1655.87, -191.32, 1.);
    check(2189, 4, 1714.02, -184.78, .75);
    check(2189, 5, 1640.60, -186.15, .75);
    check(2189, 486, 1616.89, -184.34, 3.2);
    check(2811, 486, 1678., -195.90, 1.8);
    check(3751, 4, 1839.28, -126.98, .75);
    check(3751, 5, 1779.13, -156.29, 1.2);
    check(3751, 486, 1754.26, -155.78, 3.);
    assert(!routes.dispatched(13));
    routes.step(1., p, events);
    previous += 62;
    assert(routes.dispatched(13));
    check(4203, 5, 1831.23, -140.91, 1.);
    check(4203, 4, 1832.15, -85.49, 1.);
    check(4203, 9, 1838.95, -88.48, 3.);
    assert(!routes.visited(routes.carrier, 2, 27));
    check(5027, 5, 1793.21, -68.95, 1.);
    check(5027, 4, 1721.35, -48.80, 1.6);
    check(5027, 9, 1727.27, -51.26, 2.);
    assert(routes.visited(routes.carrier, 2, 27));
    check(5279, 4, 1698.66, -31.98, 2.);
    check(5279, 9, 1703.37, -35.81, 1.);
    assert(routes.dispatched(16) && routes.dispatched(17));
    assert(!routes.dispatched(18) && !routes.dispatched(19));
    check(5608, 4, 1683.22, 9.54, 2.);
    check(5608, 9, 1683.79, 3.09, 2.);
    check(5608, 5, 1713.13, -44.30, .5);
    assert(routes.dispatched(18) && routes.dispatched(19));
    check(5641, 4, 1683.16, 14.42, 2.);
    check(5641, 9, 1683.52, 8.06, 2.);
    check(5641, 5, 1709.54, -41.81, .4);
    assert(!routes.dispatched(20));
}

void jungleBoat(const Mission &m) {
    EventRuntime events(m);
    assert(events.implemented[0] && events.implemented[40]);
    Player player(m.start);
    RouteRuntime boat(m);
    boat.water = m.waterLevel * .5;
    assert(boat.carrier >= 0);
    auto &o = boat.objects.at(boat.carrier);
    assert(o.id == 258 && o.type == 6214);
    EventRuntime::Movement move{boat.objects, {}};
    move.issue = [&](const auto &commands) {
        // The route and speed apply to the player boat. The absent
        // escort must neither suppress this batch nor duplicate it.
        assert(commands.size() == 2);
        for (auto &cmd : commands) {
            assert(cmd.id == 258);
            boat.command(cmd);
        }
        return true;
    };
    events.step(0, player, &move);
    assert(events.triggered[0] && events.latched(40) && !events.triggered[40]);
    int previous = 0;
    auto sample = [&](int tick, double x, double y) {
        boat.step((tick - previous) / 62., player, events);
        previous = tick;
        assert(std::hypot(o.x - x, o.y - y) < 11.);
        assert(o.z == boat.water && boat.speed(boat.carrier) == 30);
    };
    sample(233, 85.820, -1588.418);
    sample(495, 61.816, -1546.238);
    sample(1088, 53.675, -1412.222);
    sample(1636, 75.221, -1301.125);
    sample(1877, 100.733, -1246.606);

    // Compare the same thirty seconds in one-second steps and at server rates.
    auto track = [&](int hz) {
        RouteRuntime r(m);
        r.water = boat.water;
        EventRuntime state(m);
        for (int i = 0; i < 30 * hz; ++i)
            r.step(1. / hz, player, state);
        return r.objects.at(r.carrier);
    };
    const auto reference = track(1);
    for (int hz : {32, 64, 125}) {
        const auto other = track(hz);
        assert(other.waypoint == reference.waypoint && other.route == reference.route);
        assert(std::hypot(other.x - reference.x, other.y - reference.y) < 1.e-6);
    }
}

void riverLanding(const Mission &mission) {
    RouteRuntime r(mission);
    r.water = mission.waterLevel * .5;
    EventRuntime events(mission);
    Player p(mission.start);
    assert(r.carrier >= 0);
    const auto &boat = r.objects.at(r.carrier);
    assert(boat.id == 746);
    int previous = 0;
    auto sample = [&](int tick, double x, double y, int speed) {
        r.step((tick - previous) / 62., p, events);
        previous = tick;
        assert(std::hypot(boat.x - x, boat.y - y) < 1.);
        assert(boat.z == 27.5 && r.speed(r.carrier) == speed);
        assert(r.visited(r.carrier, 2, 5) == (speed == 0));
    };
    sample(383, 482.286, -320.357, 10);
    sample(1098, 507.192, -307.247, 10);
    sample(1501, 522.655, -305.996, 10);
    sample(1843, 534.419, -306.823, 5);
    sample(1900, 535.659, -306.893, 5);
    sample(2126, 540.123, -307.086, 5);
    sample(3117, 540.754, -307.095, 0);
    sample(5592, 540.754, -307.095, 0);
}

void reliefFlight(Mission m) {
    RouteRuntime routes(m);
    EventRuntime events(m);
    Player p(m.start);
    int dispatched = 0;
    for (size_t i = 0; i < m.objects.size(); ++i) {
        const auto &o = m.objects[i];
        if (o.id != 775 && o.id != 852)
            continue;
        assert(o.type == 1289 && !o.route);
        routes.step(.1, p, events);
        const auto &aircraft = routes.objects[i];
        assert(aircraft.x == o.x && aircraft.y == o.y);
        EventRuntime::Command dispatch{i, o.id, true, o.id == 775 ? 18 : 22, 0};
        routes.command(dispatch);
        routes.step(2, p, events);
        assert(std::hypot(aircraft.x - o.x, aircraft.y - o.y) > 1);
        routes.command({i, o.id, true, 0, -1, 0});
        routes.command(dispatch);
        const auto stopped = aircraft;
        routes.step(1, p, events);
        assert(routes.speed(i) == 0 && aircraft.x == stopped.x && aircraft.y == stopped.y);
        m.profile = SimulationProfile::Patrol;
        RouteRuntime legacy(m);
        legacy.command(dispatch);
        assert(legacy.speed(i) == 0);
        ++dispatched;
    }
    assert(dispatched == 2);
}

void patrolBoats(Mission m) {
    EventRuntime events(m);
    RouteRuntime routes(m);
    Player p(m.start);
    routes.water = m.waterLevel * .5;
    assert(routes.water > 0);
    auto index = [&](int id) {
        for (size_t i = 0; i < routes.objects.size(); ++i)
            if (routes.objects[i].id == id)
                return i;
        return routes.objects.size();
    };
    auto lead = index(314);
    assert(routes.controls(lead));
    auto variant = routes.objects.at(lead);
    variant.model = "WMG_VF";
    assert(RouteRuntime::vehicle(variant, true));
    variant.type = 6214;
    assert(!RouteRuntime::vehicle(variant, true));
    EventRuntime::Movement movement{routes.objects, {}};
    movement.issue = [&](const auto &commands) {
        for (const auto &cmd : commands)
            if (cmd.vehicle)
                routes.command(cmd);
        return true;
    };
    auto enter = [&](int id) {
        for (const auto &a : m.areas)
            if (a[0] == id) {
                p.x = (double(a[1]) + a[2]) / 131072;
                p.y = (double(a[3]) + a[4]) / 131072;
                events.step(0, p, &movement);
                return;
            }
        assert(false);
    };
    auto check = [&](int id, int list, int point, int speed) {
        auto i = index(id);
        const auto &o = routes.objects.at(i);
        assert(o.route == list && o.waypoint == point && routes.speed(i) == speed);
    };
    enter(40);
    assert(events.triggered[14]);
    check(314, 4, 0, 75);
    check(326, 5, 0, 75);
    check(612, 6, 5, 75);
    routes.step(.5, p, events);
    const auto stopped = routes.objects.at(lead);
    assert(stopped.z == routes.water && !events.triggered[21]);
    assert(std::hypot(stopped.x - m.objects[lead].x, stopped.y - m.objects[lead].y) > 1);
    assert(events.life.kill(314));
    events.step(0, p, &movement);
    assert(events.triggered[21]);
    check(1808, 4, 4, 75);
    enter(20);
    assert(events.triggered[23]);
    check(1695, 6, 3, 75);
    check(1813, 6, 4, 45);
    check(1818, 6, 3, 75);
    routes.step(1, p, events);
    assert(routes.objects[lead].x == stopped.x && routes.objects[lead].y == stopped.y);
    m.legacyPatrolBoats = true;
    assert(!RouteRuntime(m).controls(lead) && !EventRuntime(m).implemented[14]);
}

void retail(const std::filesystem::path &root) {
    size_t carriers = 0, departed = 0;
    bool sabre = false;
    for (const auto &code : catalog(root)) {
        sabre |= code.substr(0, 2) == "TS";
        auto mission = load(root, code);
        Player p(mission.start);
        EventRuntime events(mission);
        RouteRuntime r(mission);
        events.step(0, p);
        r.step(0, p, events);
        if (code == "BH01") {
            markaDeparture(mission);
            assert(r.carrier >= 0 && r.objects[r.carrier].id == 5);
            auto &o = r.objects[r.carrier];
            assert(o.group == 7 && !o.route);
            r.step(1.99, p, events);
            assert(!r.moving);
            r.step(.02, p, events);
            assert(r.moving == 1);
            r.step(8, p, events);
            assert(o.route == 0);
            r.step(2, p, events);
            assert(o.route == 7 && o.waypoint == 0);
            r.step(9, p, events);
            assert(o.route == 2 && r.speed(r.carrier) == 25);
            assert(r.reached >= 15);
        } else if (code == "BH02") {
            riverLanding(mission);
        } else if (code == "TS06") {
            patrolBoats(mission);
            reliefFlight(mission);
        } else if (code == "TS01" || code == "TS02" || code == "TS03") {
            assert(r.carrier >= 0);
            auto &o = r.objects[r.carrier];
            assert(o.route == (code == "TS03" ? 2 : 1));
            if (code == "TS03") {
                jungleBoat(mission);
                for (int route : {52, 55, 65})
                    assert(r.unnumberedStart(route));
                for (int index : {13, 17, 21, 22})
                    assert(events.implemented.at(index));
            }
            if (code == "TS02") {
                auto next = [&](int route, int point) {
                    for (const auto &v : mission.objects)
                        if (v.type == 6005 && v.route == route && v.waypoint == point)
                            return v.nextMarker;
                    return -2;
                };
                assert(next(1, 9) == -1 && next(7, 14) == -1);
                assert(next(4, 7) == 8 && next(4, 8) == 0);
            }
            double speed = code == "TS01" ? 50 : code == "TS02" ? 73 : 30;
            assert(r.speed(r.carrier) == speed);
            const auto &origin = mission.objects[r.carrier];
            r.step(1, p, events);
            if (code == "TS01") {
                assert(std::abs(std::hypot(o.x - origin.x, o.y - origin.y) - 4.5) < .001);
                formation(mission);
            } else
                assert(std::abs(std::hypot(o.x - origin.x, o.y - origin.y, o.z - origin.z) -
                                speed * (code == "TS02" ? 1.52 : 1.) / 3.6) < .001);
        } else if (code == "BH16" || code == "TS04") {
            const double delay = code == "BH16" ? 7 : 44;
            assert(r.carrier >= 0);
            r.step(delay - .01, p, events);
            assert(r.speed(r.carrier) == 0);
            r.step(.01, p, events);
            assert(r.speed(r.carrier) == 25);
        }
        std::cout << code;
        if (r.carrier >= 0) {
            ++carriers;
            r.step(46, p, events);
            auto &o = r.objects[r.carrier];
            const auto &original = mission.objects[r.carrier];
            double distance = std::hypot(o.x - original.x, o.y - original.y, o.z - original.z);
            assert(distance > 1);
            ++departed;
            if (code == "BH04") {
                // List 2 continues from point 1 to 3 in the retail file.
                assert(r.visited(r.carrier, 2, 1) && !r.visited(r.carrier, 2, 2));
                r.step(10, p, events);
                assert(r.visited(r.carrier, 2, 4));
            }
            if (code == "BH10")
                assert(r.visited(r.carrier, 3, 5));
            if (code == "BH13") {
                embassyApproach(mission);
                assert(r.visited(r.carrier, 19, 0));
            }
            if (code == "BH03")
                assert(o.route == 40 && o.waypoint == 3 && r.speed(r.carrier) == 0);
            if (code == "TS05")
                assert(o.route == 4 && r.speed(r.carrier) == 50);
            std::cout << " SSN " << o.id << " route " << o.route << " displacement " << distance;
        }
        std::cout << " fired " << r.fired << " moving " << r.moving << " reached " << r.reached
                  << std::endl;
    }
    assert(carriers == (sabre ? 20 : 11) && departed == carriers);
}
} // namespace
int main(int argc, char **argv) {
    altitudeOrders();
    testOrders();
    vehicleLists();
    emptyDispatch();
    highRateCarrier();
    circuit();
    verticalLeg();
    if (argc == 2)
        retail(argv[1]);
}
