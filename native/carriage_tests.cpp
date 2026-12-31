#include "carriage.hpp"
#include "routes.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

static void occupancy() {
    Carriage ride;
    ride.index = 0;
    ride.ssn = 50;
    ride.passengerYaw = 33;
    ride.doors = {{{"R", {1, 0, 2}, {1, 0, 0}}, {1, .8, 2}, {}},
                  {{"L", {-1, 0, 2}, {-1, 0, 0}}, {-1, .8, 2}, {}}};
    auto &right = ride.doors[0];
    auto &left = ride.doors[1];
    right.passenger(1, {1, 0, 2}, 88);
    right.passenger(3, {1, 0, 2}, 0);   // looking forward
    right.passenger(4, {1, -1, 2}, 90); // below deck
    right.passenger(5, {1, 0, .5}, 90); // aft
    left.passenger(2, {-1, 0, 2}, 268);
    assert(right.occupants == std::vector<int>{1} && left.occupants == std::vector<int>{2});
    Player p(Object{});
    p.heading = 74;
    p.carrier = 50;
    ride.selectDoor();
    ride.passengerExit(3);
    assert(!ride.toggleMinigun(p, 41));
    ride.passengerExit(2);
    assert(ride.yaw == -90 && ride.toggleMinigun(p, 41));
    ride.passengerExit(1);
    assert(ride.yaw == -90 && p.usingGun);
    assert(ride.toggleMinigun(p, 51) && !p.usingGun && p.heading == 84);
    ride.passengerExit(1);
    assert(ride.yaw == 90 && ride.canUseMinigun(p));
    ride.feet.z = -1;
    ride.selectDoor();
    assert(!ride.canUseMinigun(p));
}

static void retail(const std::filesystem::path &root, const std::string &code) {
    auto m = load(root, code);
    RouteRuntime routes(m);
    const auto &vehicle = m.objects.at(routes.carrier);
    Mission single = m;
    single.objects = {vehicle};
    auto world = loadWorld(root, single);
    world.objects.at(0).object = routes.carrier;
    Carriage ride;
    ride.board(root, m, world, routes.carrier);
    Player p(m.start);
    p.carrier = vehicle.id;
    const auto &hull = world.objects.at(0);
    if (code == "BH01") {
        assert(ride.weapon == "h50cal");
        Carriage front, rear;
        front.passenger(hull, {.82, 3.04, -.80}, false);
        rear.passenger(hull, {.02, 3.04, -1.50}, false);
        assert(front.feet.z - rear.feet.z > 1.);
        for (auto marker : {Vertex{-.69, 3.04, .38}, Vertex{.69, 3.04, .38},
                            Vertex{0, 3.04, -1.52}}) {
            Carriage passenger;
            passenger.passenger(hull, marker, false);
            assert(std::abs(passenger.feet.y - .44) < .03);
            assert(passenger.feet.y + passenger.hipHeight + 1.06 < 2.05);
            assert(passenger.eye(hull, p).z < ride.eye(hull, p).z - .65);
            if (marker.z > 0) {
                auto eye = passenger.feet + Vertex{0, passenger.eyeHeight, 0};
                bool glass = false;
                for (const auto &tri : *hull.mesh)
                    if (intersect(eye, {0, 0, 1}, tri) < 2) {
                        assert(tri.vehicleGlass);
                        glass = true;
                    }
                assert(glass);
            }
        }
        return;
    }
    if (code == "BH03") {
        assert(!ride.armed() && ride.active());
        auto deck = world.objects.at(0).point(ride.feet);
        auto camera = ride.eye(world.objects.at(0), p);
        assert(std::abs(camera.z - deck.z - 1.68) < .02);
        return;
    }
    assert(ride.hasMinigun());
    if (code == "TS05" || code == "TS11") {
        assert(ride.armed() && ride.weapon == "minigun");
        return;
    }
    assert(!ride.armed());
    if (code == "TS01") {
        assert(!ride.toggleMinigun(p, vehicle.heading));
        Carriage passenger;
        passenger.passenger(hull, {.55, -2.46, -1.15}, false);
        assert(std::abs(passenger.feet.y - ride.feet.y) < .02);
        assert(std::abs(passenger.eye(hull, p).z - hull.point(ride.feet).z - 1.5) < .02);
        return;
    }
    if (code == "BH10") {
        assert(!ride.canUseMinigun(p));
        ride.passengerExit(3);
        assert(!ride.canUseMinigun(p));
        ride.passengerExit(1);
        assert(ride.canUseMinigun(p) && ride.yaw == 90);
        ride.passengerExit(2);
    }
    assert(ride.yaw == 90 && ride.toggleMinigun(p, vehicle.heading));
    assert(p.usingGun && ride.weapon == "minigun");
    assert(ride.toggleMinigun(p, vehicle.heading));
    assert(std::abs(std::remainder(p.heading - m.start.heading, 360.)) < 1.e-6);
}

int main(int argc, char **argv) {
    occupancy();
    if (argc > 1)
        for (auto code : {"BH01", "BH03", "BH10", "TS01", "TS02", "TS05", "TS09", "TS11"})
            retail(argv[1], code);
    std::cout << "Door gun occupancy passed\n";
}
