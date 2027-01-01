#include "emplacements.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    auto mission = load(argv[1], "TS06");
    auto get = [&](int id) {
        for (auto &o : mission.objects)
            if (o.id == id)
                return o;
        throw std::runtime_error("Missing TS06 object");
    };
    Mission vehicles;
    for (int id : {1700, 717, 752, 754})
        vehicles.objects.push_back(get(id));
    auto w = loadWorld(argv[1], vehicles);
    assert(w.objects.size() == 4);
    Emplacements guns;
    guns.load(argv[1], w);
    for (auto pair : {std::pair{718, 717}, {753, 752}, {755, 754}, {2253, 1700}}) {
        auto o = get(pair.first);
        Vertex at{o.x, o.y, o.z};
        int idx = guns.nearest(w, at);
        auto &v = w.objects.at(idx);
        auto &vehicle = vehicles.objects.at(v.object);
        assert(vehicle.id == pair.second);
        bool jeep = v.type == 6207;
        double neutral = vehicle.heading + (jeep ? 0 : 90);
        auto standing = guns.feet(v);
        auto d = standing - guns.feet(v, neutral);
        assert(dot(d, d) < 1.e-10);
        auto local = v.local(standing - v.position);
        auto muzzle = v.local(guns.muzzle(v, neutral) - v.position);
        auto near = [](Vertex a, Vertex b) { return dot(a - b, a - b) < .000004; };
        assert(near(local, jeep ? Vertex{.326, .865, -.871} : Vertex{.868, 1.271, 2.448}));
        assert(near(muzzle, jeep ? Vertex{.331, 2.422, 1.208} : Vertex{2.766, 2.707, 2.448}));
        assert(guns.nearest(w, standing + Vertex{0, 0, 2}) < 0);
        v.visible = false;
        assert(guns.nearest(w, at) < 0);
        v.visible = true;

        constexpr int side = 192;
        std::vector<float> depth(side * side);
        std::vector<uint32_t> pixels(side * side);
        Raster r{side,
                 side,
                 150,
                 side / 2.,
                 pixels.data(),
                 depth.data(),
                 standing + Vertex{0, -4, 1.4},
                 {1, 0, 0},
                 {0, 1, 0}};
        guns.draw(r, v, 90);
        auto first = pixels;
        assert(std::count_if(first.begin(), first.end(), [](auto c) { return c; }) > 80);
        std::fill(depth.begin(), depth.end(), 0);
        std::fill(pixels.begin(), pixels.end(), 0);
        guns.draw(r, v, 270);
        assert(first != pixels);
        auto occluded = pixels;
        std::fill(depth.begin(), depth.end(), 1);
        guns.draw(r, v, 90);
        assert(occluded == pixels);
    }
    auto spot = guns.feet(w.objects.front());
    auto copy = w.objects.front();
    w.objects.push_back(copy);
    assert(guns.nearest(w, spot) == -1);
    auto jeep = guns.feet(w.objects.at(1));
    guns.load(argv[1], {});
    assert(guns.nearest(w, jeep) == -1);
    auto convoy = load(argv[1], "TS10");
    Mission trucks;
    for (const auto &o : convoy.objects)
        if (o.id == 5 || o.id == 6 || o.id == 11)
            trucks.objects.push_back(o);
    auto formation = loadWorld(argv[1], trucks);
    assert(formation.objects.size() == 3);
    guns.load(argv[1], formation);
    for (const auto &hull : formation.objects) {
        assert(armedHumvee(hull.type));
        auto marker = hull.point({0, 1, -.6});
        assert(guns.onTurret(hull, marker, true));
        assert(!guns.onTurret(hull, marker, false));
        assert(!guns.onTurret(hull, hull.point({.3, 1, -.6}), true));
        assert(guns.nearest(formation, marker) == -1);
    }
    auto bh = load(argv[1], "BH17");
    Mission pickup;
    Vertex arrival{};
    for (const auto &o : bh.objects) {
        if (o.id == 3616)
            pickup.objects.push_back(o);
        if (o.route == 33 && o.type == 6005 && o.waypoint == 1)
            arrival = {o.x, o.y, o.z};
    }
    auto street = loadWorld(argv[1], pickup);
    assert(street.objects.size() == 1);
    auto &truck = street.objects.front();
    guns.load(argv[1], street);
    double heading = pickup.objects.at(0).heading;
    auto pivot = [&](Vertex point) { return truck.local(point - truck.position); };
    auto close = [](Vertex a, Vertex b) { return dot(a - b, a - b) < .000004; };
    assert(close(pivot(guns.feet(truck)), {.004, .615, -1.783}));
    assert(close(pivot(guns.muzzle(truck, heading)), {.004, 2.065, .913}));
    assert(close(pivot(guns.muzzle(truck, heading + 180)), {.010, 2.065, -2.419}));
    assert(guns.nearest(street, arrival, 0) == 0);
    assert(guns.nearest(street, arrival, 1) == -1);
    assert(guns.nearest(street, arrival) == -1);
    assert(guns.nearest(street, arrival + Vertex{0, 0, 3}, 0) == -1);
    truck.visible = false;
    assert(guns.nearest(street, arrival, 0) == -1);
    std::cout << "BH17, TS06 and TS10 emplacement checks passed\n";
}
