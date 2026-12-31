#include "rigid.hpp"
#include <cassert>
#include <iostream>
#include <set>

using namespace bhd;
using Mesh = std::vector<Triangle>;

static std::array<double, 3> key(Vertex p) { return {p.x, p.y, p.z}; }

static Mesh drum(double radius) {
    Mesh m;
    std::array<Vertex, 8> ring;
    for (int i = 0; i < 8; ++i) {
        double a = i * 3.141592653589793 / 4;
        ring[i] = {std::cos(a), 0, std::sin(a)};
    }
    const Vertex axis{0, 1, 0};
    for (int i = 0; i < 8; ++i) {
        Vertex x = ring[i], y = ring[(i + 1) % 8];
        Vertex a = x * radius, b = y * radius, c = a + axis, d = b + axis;
        double u = i / 8., v = (i + 1) / 8.;
        m.push_back({a, c, b, 0, 5, {{{u, 0, 0}, {u, 1, 0}, {v, 0, 0}}}, {}, false, 1,
                     {x, x, y}});
        m.push_back({c, d, b, 0, 5, {{{u, 1, 0}, {v, 1, 0}, {v, 0, 0}}}, {}, false, 1,
                     {x, y, y}});
        m.push_back({axis, d, c, 1, 5, {}, {}, false, 1, {axis, axis, axis}});
        Vertex down{0, -1, 0};
        m.push_back({{}, a, b, 2, 5, {}, {}, false, 1, {down, down, down}});
    }
    return m;
}

static Mesh prepare(World &world, Rigid &detail, Mesh mesh) {
    world.objects.clear();
    auto ptr = std::make_shared<Mesh>(std::move(mesh));
    world.objects.push_back({0, 1, {}, 1, 0, 1, ptr});
    world.objects.push_back({1, 1, {}, 1, 0, 1, ptr});
    detail.prepare(world);
    auto &near = detail.mesh(world.objects[0], 1.);
    assert(&near == &detail.mesh(world.objects[1], 1.));
    assert(&detail.mesh(world.objects.front(), 100.) == ptr.get());
    return near;
}

static void testTopology() {
    World world;
    Rigid detail;
    auto near = prepare(world, detail, drum(.3));
    assert(world.objects.front().mesh->size() == 32 && near.size() == 80);
    std::map<std::pair<std::array<double, 3>, std::array<double, 3>>, int> edges;
    std::set<double> u;
    for (auto &t : near) {
        assert(t.joint == 1 && t.object == 5);
        auto normal = unitNormal(cross(t.b - t.a, t.c - t.a));
        Vertex p[] = {t.a, t.b, t.c};
        for (int k = 0; k < 3; ++k) {
            auto a = p[k], b = p[(k + 1) % 3];
            assert(dot(normal, t.normals[k]) > .9);
            auto r = std::hypot(a.x, a.z);
            assert(r == 0 || std::abs(r - .3) < 1e-9);
            if (t.color == 0) {
                u.insert(t.uv[k].x);
                assert(std::abs(t.uv[k].y - a.y) < 1e-9);
            } else
                assert(a.y == (t.color == 1 ? 1 : 0));
            ++edges[std::minmax(key(a), key(b))];
        }
    }
    for (auto &entry : edges)
        assert(entry.second == 2);
    assert(u.size() == 17 && *u.begin() == 0 && *u.rbegin() == 1);
    auto hard = drum(.3);
    for (auto &t : hard)
        t.normals.fill(unitNormal(cross(t.b - t.a, t.c - t.a)));
    assert(prepare(world, detail, hard).size() == hard.size());
    auto cutout = drum(.3);
    for (auto &t : cutout)
        t.cutout = true;
    assert(prepare(world, detail, cutout).size() == cutout.size());
    auto isolated = drum(.3);
    for (auto &t : isolated)
        if (t.color)
            t.joint = 2;
    assert(prepare(world, detail, isolated).size() == isolated.size());
    auto sight = drum(.006);
    auto &o = oculars[0];
    Vertex offset{o.x, o.y - .5, o.z};
    for (auto &t : sight)
        for (auto *p : {&t.a, &t.b, &t.c})
            *p = *p + offset;
    Rigid::refine(sight, o.name);
    assert(sight.size() == 32);
    for (auto &t : sight)
        for (auto *p : {&t.a, &t.b, &t.c})
            p->z += .1;
    Rigid::refine(sight, o.name);
    assert(sight.size() == 80);
}

static void testWheels(const std::filesystem::path &root) {
    Mission mission;
    mission.objects.resize(1);
    mission.objects.front().type = 1276;
    auto world = loadWorld(root, mission);
    assert(world.objects.size() == 1);
    auto &truck = world.objects.front();
    auto collision = truck.mesh;
    assert(truck.animated());
    Rigid detail;
    detail.prepare(world);
    assert(collision == truck.mesh);
    auto &near = detail.mesh(truck, 4);
    std::map<unsigned, int> wheelFaces;
    for (auto &t : *collision)
        if (t.joint)
            --wheelFaces[t.joint];
    truck.pose(0, 0, .75, .22);
    for (auto &t : near) {
        assert(t.joint <= truck.joints.size());
        if (!t.joint)
            continue;
        ++wheelFaces.at(t.joint);
        auto a = t.a - truck.joints[t.joint - 1].pivot;
        auto b = truck.posed(t).a - truck.joints[t.joint - 1].pivot;
        assert(std::abs(dot(a, a) - dot(b, b)) < 1.e-6);
    }
    // FHum50 has independent steering joints in front and one rear axle.
    assert(wheelFaces.size() == 3);
    for (auto &entry : wheelFaces)
        assert(entry.second > 0);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        testTopology();
        return 0;
    }
    testTopology();
    if (argc < 2 || !std::filesystem::exists(std::filesystem::path(argv[1]) / "EXP1.PFF"))
        return 0;
    testWheels(argv[1]);
    Rigid detail;
    World w;
    int changed = 0;
    for (std::string name : {"rhib", "fblkhawk", "fhum50", "mbarrel1", "pwalk01", "lpost02",
                             "mh53", "fah6b", "eboat01", "cr15_1st", "mp5_1st", "m249_1st",
                             "m82_1st", "b50_1st", "m16_1st"}) {
        auto raw = modelMesh(argv[1], name + ".3di");
        assert(!raw.empty());
        Mesh near;
        if (name.find("_1st") != std::string::npos) {
            near = raw;
            Rigid::refine(near, name + ".3di");
        } else {
            near = prepare(w, detail, raw);
        }
        std::cout << name << ' ' << raw.size() << " -> " << near.size() << std::endl;
        if (name == "pwalk01")
            assert(near.size() == raw.size());
        if (name == "mbarrel1" || name == "fhum50" || name == "rhib" || name == "m249_1st")
            assert(near.size() > raw.size());
        for (auto &t : near)
            for (auto v : t.uv)
                assert(std::isfinite(v.x) && std::isfinite(v.y));
        changed += near.size() > raw.size();
    }
    assert(changed >= 8);
}
