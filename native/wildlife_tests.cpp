#include "people.hpp"
#include "wildlife.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
static void attack(const std::filesystem::path &root, double level) {
    Mission m;
    m.objects.resize(1);
    auto &o = m.objects.front();
    o.type = 1550;
    o.id = 75;
    o.team = 2;
    o.attackDistance = 4;
    Terrain terrain;
    terrain.water = level;
    Player p(m.start);
    p.z = level > 0 ? level - 1.37 : level;
    p.y = 1.6;
    World world;
    EventRuntime events(m);
    Combat combat(m);
    People people;
    people.load(root, m, terrain, world, combat);
    Wildlife wildlife;
    wildlife.load(root, m, world);
    assert(wildlife.size() == 1);
    Current field;
    field.advance(terrain, 0, 0, 0);
    auto run = [&](double dt) { wildlife.step(dt, terrain, world, m.objects, p, events, &field); };
    p.carrier = 13;
    run(3);
    assert(p.health == 100);
    p.carrier = 0;
    run(.1);
    assert(p.health == 100);
    run(.55);
    assert(p.health == 75 && p.hurt > 0);
    if (level > 0)
        assert(field.sample(0, 1).foam > 0);
    run(.4);
    assert(p.health == 75);
    assert(events.life.kill(o.id));
    run(5);
    assert(p.health == 75);
}
int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    attack(root, 0);
    attack(root, 3);
    size_t total = 0;
    for (auto &code : catalog(root)) {
        auto m = load(root, code);
        size_t count = std::count_if(m.objects.begin(), m.objects.end(),
                                     [](auto &o) { return o.type == 1550; });
        if (!count)
            continue;
        auto terrain = loadTerrain(root, m);
        World world;
        Player player(m.start);
        Combat combat(m);
        People people;
        people.load(root, m, terrain, world, combat);
        Wildlife wildlife;
        wildlife.load(root, m, world);
        EventRuntime events(m);
        assert(wildlife.size() == count);
        total += count;
        auto objects = m.objects;
        auto step = [&](double dt) { wildlife.step(dt, terrain, world, objects, player, events); };
        step(.1);
        for (auto &i : world.objects)
            if (i.type == 1550) {
                auto &o = objects.at(i.object);
                assert(i.mesh && !i.mesh->empty() && i.position.z == o.z);
                assert(i.position.x == o.x && i.position.y == o.y);
                double floor = terrain.height(o.x, o.y);
                assert(o.z >= floor && o.z >= terrain.water);
                double top = -INFINITY;
                for (auto &tri : *i.mesh) {
                    assert(tri.texture && !tri.texture->empty());
                    for (auto v : {tri.a, tri.b, tri.c}) {
                        auto pos = i.point(v);
                        assert(pos.z >= floor - .00001);
                        top = std::max(top, pos.z);
                    }
                }
                assert(top > terrain.water);
            }
        if (code == "BH03") {
            for (auto &a : m.areas)
                if (a[0] == 5) {
                    player.x = (double(a[1]) + a[2]) / 131072.;
                    player.y = (double(a[3]) + a[4]) / 131072.;
                }
            events.step(0, player);
            assert(events.triggered[77]);
            step(4.99);
            for (auto &o : objects)
                if (o.type == 1550)
                    assert(!o.route);
            step(.02);
            size_t assigned = 0;
            for (auto &o : objects)
                if (o.type == 1550 && o.route)
                    ++assigned;
            assert(assigned == 5);
            step(4.);
            int moved = 0;
            for (size_t i = 0; i < objects.size(); ++i) {
                auto &o = objects[i];
                if (o.type == 1550 && std::hypot(o.x - m.objects[i].x, o.y - m.objects[i].y) > .05)
                    ++moved;
            }
            assert(moved == 5);
        }
        std::cout << code << " " << count << " crocodiles\n";
    }
    assert(total == (std::filesystem::exists(root / "EXP1.PFF") ? 21 : 17));
}
