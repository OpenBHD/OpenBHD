#include "people.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

static void hands(const std::filesystem::path &root) {
    auto clip = loadMotion(root, "dt1mi2gu.bad");
    for (auto [model, removed] : {std::pair{"ranger01", 303u}, {"ranger02", 303u},
                                  {"tenthmt2", 206u}, {"delta03", 375u}}) {
        auto source = loadRig(root, std::string(model) + ".3di");
        auto rig = gunner::unarmed(source);
        assert(Held::equipped(source) && !Held::equipped(rig));
        assert(source.mesh.size() == rig.mesh.size() + removed);
        assert(rig.mesh.size() == rig.indices.size());
        for (double t = 0; t < clip.duration(); t += 1. / 30.) {
            auto pose = clip.sample(rig, t);
            auto point = [&](int i) { return rig.bones[i].pivot + pose[i].offset; };
            auto length = [&](int i, int j) {
                auto d = point(i) - point(j);
                return std::sqrt(dot(d, d));
            };
            double upper[2] = {length(5, 9), length(6, 10)};
            double lower[2] = {length(9, 16), length(10, 15)};
            gunner::align(rig, pose);
            for (int k : {0, 1}) {
                int hand = 16 - k;
                auto palm = point(hand) + pose[hand].rotate({k ? -.060 : .060, -.062, .034});
                auto error = palm - Vertex{k ? -.0775 : .081, 1.4513, .4283};
                assert(dot(error, error) < 1.e-8);
                assert(std::abs(length(5 + k, 9 + k) - upper[k]) < 1.e-6);
                assert(std::abs(length(9 + k, hand) - lower[k]) < 1.e-6);
                auto &joint = pose[9 + k];
                assert(std::abs(dot(cross(joint.x, joint.y), joint.z) - 1.) < .0001);
            }
        }
    }
}

static void crew(const std::filesystem::path &root) {
    Mission m;
    m.code = "BH19";
    m.actorStart = 0;
    for (int i = 0; i < 3; ++i) {
        Object o{};
        o.id = i + 1;
        o.type = 1667;
        o.team = 1;
        m.objects.push_back(o);
    }
    World world;
    Lifecycle life(m);
    Combat combat(m);
    People people;
    people.load(root, m, Terrain{}, world, combat);
    assert(world.objects.size() == 3);
    people.manGun(0, true);
    people.manGun(0, true);
    people.manGun(1);
    auto size = world.objects[2].mesh->size();
    for (int i = 1; i <= 8; ++i) {
        m.objects[0].x += .15;
        m.objects[0].heading += 7.;
        people.step(world, m.objects, Player(m.start), i * .1, life, combat);
        assert(world.objects[0].mesh->size() + 303 == size);
        assert(world.objects[1].mesh->size() == size);
        assert(world.objects[2].mesh->size() == size);
    }
    assert(life.kill(1));
    people.step(world, m.objects, Player(m.start), 1., life, combat);
    assert(world.objects[0].mesh->size() + 303 == size);
}

int main(int argc, char **argv) {
    if (argc > 1) {
        hands(argv[1]);
        crew(argv[1]);
        std::cout << "Humvee gunner checks passed\n";
    }
}
