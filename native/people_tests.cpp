#include "people.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

static double top(const Instance &actor) {
    double result = -100;
    for (auto &tri : *actor.mesh)
        result = std::max({result, tri.a.y, tri.b.y, tri.c.y});
    return result;
}

static void checkBenchCrew(const std::filesystem::path &root) {
    int little = 0, pave = 0, door = 0, swimmers = 0;
    for (auto code : {"BH11", "BH13", "BH15", "TS03", "TS05", "TS06"}) {
        if (code[0] == 'T' && !std::filesystem::exists(root / "EXP1.PFF"))
            continue;
        auto full = load(root, code);
        Mission m;
        m.code = code;
        std::map<int, size_t> carriers;
        for (auto &o : full.objects)
            if (o.type == 1236 || o.type == 6284) {
                carriers[o.id] = m.objects.size();
                m.objects.push_back(o);
            }
        m.actorStart = m.objects.size();
        for (auto &a : actors(full))
            if (carriers.count(a.carrier))
                m.objects.push_back(full.objects[a.object]);
        World world = loadWorld(root, m);
        People people;
        Combat combat(m);
        people.load(root, m, Terrain{}, world, combat);
        std::map<int, size_t> byObject;
        for (size_t i = 0; i < world.objects.size(); ++i)
            byObject[world.objects[i].object] = i;
        std::set<std::pair<int, std::string>> occupied;
        std::map<int, Vertex> before;
        auto roster = actors(m);
        for (auto &a : roster) {
            auto &v = world.objects.at(byObject.at(carriers.at(a.carrier)));
            auto &passenger = world.objects.at(byObject.at(a.object));
            auto local = v.local(passenger.position - v.position);
            before[a.ssn] = local;
            double facing = passenger.s * v.c - passenger.c * v.s;
            if (v.type == 6284 && local.z > 1.8) {
                ++door;
                assert(top(passenger) > 1.5 && local.y + top(passenger) < 3.61);
                continue;
            }
            bool outside = v.type == 1236;
            auto points = sockets(root, outside ? "fah6b.3di" : "mh53.3di");
            auto seat = std::find_if(points.begin(), points.end(), [&](auto &s) {
                return s.name.size() > 1 && s.name[0] == 's' && s.name[1] != 'i' &&
                       std::hypot(s.position.x - local.x, s.position.z - local.z) < .001;
            });
            assert(seat != points.end() && occupied.emplace(a.carrier, seat->name).second);
            assert(std::abs(facing) > .99 && (facing * local.x > 0) == outside);
            assert(top(passenger) < 1.1 && top(passenger) > .95);
            assert(std::abs(local.y - (outside ? -2.00245 : 1.7717)) < .005);
            if (outside)
                ++little;
            else
                ++pave;
        }
        // A turn and climb preserve the local placement, including the
        // two passengers competing for a right-hand socket in TS06.
        for (auto &[ssn, index] : carriers) {
            auto &v = world.objects.at(byObject.at(index));
            v.position.z += 10;
            v.c = 0;
            v.s = 1;
            m.objects[index].heading = 90;
        }
        Lifecycle life(m);
        people.step(world, m.objects, Player(m.start), 1., life, combat);
        for (auto &a : roster) {
            auto &v = world.objects.at(byObject.at(carriers.at(a.carrier)));
            auto &passenger = world.objects.at(byObject.at(a.object));
            auto delta = v.local(passenger.position - v.position) - before.at(a.ssn);
            assert(dot(delta, delta) < 1e-8);
        }
        if (m.code != "TS05" && m.code != "TS06")
            continue;
        Player player(m.start);
        constexpr double water = 17.5;
        for (auto &a : roster) {
            people.swimming(a.object, true); // ignored while still seated
            people.disembark(world, a.object, combat);
            m.objects[a.object].z = water - 1.37;
            ++swimmers;
        }
        auto step = [&](double time) { people.step(world, m.objects, player, time, life, combat); };
        step(1.1);
        for (auto &a : roster) {
            assert(top(world.objects.at(byObject.at(a.object))) > 1.7);
            people.swimming(a.object, true);
        }
        // Exercise the full two-second stationary and one-second moving loops.
        std::set<int> kicking;
        for (int frame = 0; frame < 90; ++frame) {
            bool moving = frame >= 60;
            if (moving)
                for (auto &a : roster)
                    m.objects[a.object].x += .05;
            step(2 + frame / 30.);
            for (auto &a : roster) {
                auto &p = world.objects.at(byObject.at(a.object));
                assert(p.position.z == water - 1.37);
                auto clearance = top(p) + p.position.z - water;
                assert(clearance > .13 && clearance < .38);
                // The forward stroke stretches the feet aft of the hips.
                double heel = 0;
                for (auto &t : *p.mesh)
                    heel = std::min({heel, t.a.z, t.b.z, t.c.z});
                if (moving && heel < -.65)
                    kicking.insert(a.ssn);
            }
        }
        assert(kicking.size() == roster.size());
        for (auto &a : roster)
            people.swimming(a.object, false);
        step(5.);
        for (auto &a : roster)
            assert(top(world.objects.at(byObject.at(a.object))) > 1.7);
    }
    assert(little == 17);
    if (std::filesystem::exists(root / "EXP1.PFF"))
        assert(pave == 12 && door == 2 && swimmers == 12); // includes TS06 door crew
    std::cout << little << " Little Bird seats, " << pave << " MH53 seats, " << door
              << " door crew\n";
}

static void checkRopes(const std::filesystem::path &root) {
    int total = 0;
    for (auto code : {"BH11", "BH14", "BH15", "BH16", "TS06"}) {
        if (code[0] == 'T' && !std::filesystem::exists(root / "EXP1.PFF"))
            continue;
        auto full = load(root, code);
        Mission m;
        m.code = code;
        m.events = full.events;
        for (auto &o : full.objects)
            if (ropeAircraft(o.type))
                m.objects.push_back(o);
        m.actorStart = m.objects.size();
        for (auto &a : actors(full))
            if (ropeCarrier(full, full.objects[a.object]) > 0)
                m.objects.push_back(full.objects[a.object]);
        World w = loadWorld(root, m);
        People people;
        Combat combat(m);
        Lifecycle life(m);
        Player player(m.start);
        people.load(root, m, Terrain{}, w, combat);
        auto step = [&](double t) { people.step(w, m.objects, player, t, life, combat); };
        step(.1);
        // Give the first passenger an isolated enemy contact. A seated
        // soldier must stay silent and regain combat on foot.
        auto &o = m.objects[m.actorStart];
        o.team = 2;
        o.attackDistance = 80;
        o.fov = 360;
        int shots = 0;
        auto attack = [&] {
            for (int tick = 0; tick < 2; ++tick)
                combat.step(
                    1., player, {o.x, o.y + 10, o.z + 1.5}, m.objects,
                    [&](size_t i) { return i == m.actorStart; },
                    [](int, int, Vertex, Vertex) { return true; },
                    [&](int, Vertex, Vertex, double, bool) {
                        ++shots;
                        return false;
                    });
        };
        attack();
        assert(!shots);
        std::map<size_t, size_t> index;
        for (size_t j = 0; j < w.objects.size(); ++j)
            index[w.objects[j].object] = j;
        for (size_t i = m.actorStart; i < m.objects.size(); ++i) {
            int seat = people.passenger(w, i);
            assert(seat >= 0);
            auto &cabin = w.objects[seat];
            auto &person = w.objects.at(index.at(i));
            auto at = cabin.local(person.position - cabin.position);
            assert(ropeAircraft(cabin.type) && std::abs(at.y + 2.5) < .25);
            assert(top(person) < 1.55);
            people.disembark(w, i, combat);
            assert(people.passenger(w, i) < 0);
            people.rappelling(i, true);
            m.objects[i].z -= 4;
            ++total;
        }
        step(.2);
        for (size_t i = m.actorStart; i < m.objects.size(); ++i) {
            auto &person = w.objects.at(index.at(i));
            assert(person.position.z == m.objects[i].z);
            // Both gloves are close to the same vertical rope.
            bool lower = false, upper = false;
            for (auto &tri : *person.mesh)
                for (auto v : {tri.a, tri.b, tri.c})
                    if (std::hypot(v.x, v.z) < .09) {
                        lower |= v.y > 1.40 && v.y < 1.54;
                        upper |= v.y > 1.55 && v.y < 1.75;
                    }
            assert(lower && upper);
        }
        auto &first = w.objects.at(index.at(m.actorStart));
        auto pose = *first.mesh;
        step(.65);
        double change = 0;
        for (size_t j = 0; j < pose.size(); ++j) {
            auto d = pose[j].a - first.mesh->at(j).a;
            change = std::max(change, dot(d, d));
        }
        assert(change > .001);
        for (size_t i = m.actorStart; i < m.objects.size(); ++i)
            people.rappelling(i, false);
        auto rope = first.mesh;
        step(.8);
        assert(first.mesh != rope && top(first) > 1.5);
        auto standing = first.mesh;
        player.x = o.x;
        player.y = o.y;
        o.x += .15;
        step(.9);
        assert(first.mesh != standing);
        attack();
        assert(shots == 1);
    }
    assert(total == (std::filesystem::exists(root / "EXP1.PFF") ? 38 : 28));
    std::cout << total << " rope passengers checked\n";
}

static void checkCivilianResponse(const std::filesystem::path &root) {
    Mission m;
    m.objects.resize(4);
    for (int i = 0; i < 4; ++i) {
        auto &o = m.objects[i];
        o.id = i + 1;
        o.group = i + 21;
        o.type = 1660;
        o.team = 0;
        o.attributes = i < 2;
        o.y = 9;
    }
    Record order{0, 3, 21, 21, 1, -1, -1, 0};
    m.events.push_back({{}, {order}});
    World w;
    People people;
    Combat combat(m);
    Lifecycle life(m);
    Player p(m.start);
    people.load(root, m, Terrain{}, w, combat);
    assert(people.size() == 4);
    assert(life.apply(order));
    order[3] = 23;
    assert(life.apply(order));
    auto step = [&](double now) { people.step(w, m.objects, p, now, life, combat); };
    step(0);
    auto idle = w.objects[2].mesh;
    auto blind = w.objects[0].mesh;
    auto control = w.objects[3].mesh;
    p.y = 100;
    people.gunshot(m.objects, life, p, 0);
    step(.1);
    assert(w.objects[2].mesh == idle);
    p.y = 0;
    people.gunshot(m.objects, life, p, .1);
    step(.5);
    assert(w.objects[2].mesh != idle && w.objects[0].mesh == blind && w.objects[3].mesh == control);
    step(3.2);
    assert(w.objects[2].mesh == idle);
    people.gunshot(m.objects, life, p, 3.2);
    order[4] = 0;
    assert(life.apply(order));
    step(3.3);
    assert(w.objects[2].mesh == idle);
}

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    checkCivilianResponse(root);
    checkBenchCrew(root);
    checkRopes(root);
    Mission m;
    m.objects.resize(4);
    for (size_t i = 0; i < m.objects.size(); ++i) {
        auto &o = m.objects[i];
        o.type = i == 2 ? 1658 : i == 3 ? 1550 : 1696;
        o.id = 1 + int(i) * 4;
        o.team = 2;
        o.attackDistance = 80;
    }
    m.start.y = 10;
    Player player(m.start);
    World w;
    People people;
    Terrain t;
    t.water = 3;
    Lifecycle life(m);
    Combat combat(m);
    people.load(root, m, t, w, combat);
    auto &a = w.objects.at(0);
    auto &b = w.objects.at(1);
    auto &croc = w.objects.at(3);
    assert(people.size() == 4 && a.mesh == b.mesh && top(a) > 1.5 && croc.position.z == 3);
    auto step = [&](double now) { people.step(w, m.objects, player, now, life, combat); };
    auto &state = m.objects[1];
    state.x = 4;
    state.y = 6;
    state.z = 1;
    state.heading = 90;
    step(0);
    assert(b.position.x == 4 && b.position.y == 6 && b.position.z == 1 && std::abs(b.s - 1) < 1e-6);
    auto idle = a.mesh;
    auto civilian = w.objects.at(2).mesh;
    auto move = [&](double distance, double now) {
        for (size_t i = 0; i < 3; ++i)
            m.objects[i].x += distance;
        step(now);
    };
    // Identical models at equal distance share a phase even when the
    // distance was covered at slightly different speeds.
    move(.15, .1);
    assert(a.mesh != idle && a.mesh == b.mesh && w.objects[2].mesh != civilian);
    auto walking = a.mesh;
    m.objects[0].x += .15;
    m.objects[1].x += .10;
    step(.2);
    assert(a.mesh != walking && a.mesh != b.mesh);
    m.objects[0].x += .10;
    m.objects[1].x += .15;
    step(.3);
    assert(a.mesh == b.mesh);
    auto walkingAgain = a.mesh;
    move(.35, .4);
    assert(a.mesh != walkingAgain && a.mesh == b.mesh);
    auto running = a.mesh;
    move(.001, .4003);
    assert(a.mesh == running);
    step(.5);
    assert(a.mesh == idle && b.mesh == idle && w.objects[2].mesh == civilian);
    // Teleports are neither footsteps nor a reason to animate a far unit.
    m.objects[1].x += 300.;
    step(.6);
    m.objects[1].x += .15;
    step(.7);
    assert(b.mesh == idle);
    m.objects[1].x -= 300.15;
    step(.8);
    int shots = 0;
    for (int i = 0; i < 2; ++i)
        combat.step(
            1., player, {0, 10, 1.7}, m.objects, [](size_t i) { return i != 1; },
            [](int, int, Vertex, Vertex) { return true; },
            [&](int i, Vertex, Vertex, double, bool) {
                assert(i == 0);
                ++shots;
                return false;
            });
    step(2.);
    assert(shots == 1 && combat.firing(0) && a.mesh != b.mesh);
    double movement = 0;
    for (size_t i = 0; i < a.mesh->size(); ++i) {
        auto v = (*a.mesh)[i].a - (*b.mesh)[i].a;
        movement = std::max(movement, std::sqrt(dot(v, v)));
    }
    assert(movement > .025 && movement < .15);
    assert(life.kill(m.objects[0].id));
    assert(life.kill(m.objects[3].id));
    assert(life.apply({0, 22, 0, m.objects[2].id, -1, -1, -1, 0}));
    step(2.01);
    assert(!w.objects[2].visible && a.visible && top(a) > 1.5);
    step(2.55);
    assert(top(a) < 1.55 && top(b) > 1.5);
    step(4.);
    auto body = a.mesh;
    assert(top(a) < .7 && top(b) > 1.5);
    step(10.);
    auto reptile = croc.mesh;
    step(25.);
    assert(a.mesh == body && croc.mesh == reptile && croc.position.z == 3);
    std::cout << "People tests passed\n";
}
