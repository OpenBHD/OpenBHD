#include "held.hpp"
#include "motion.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

static double distance(Vertex a, Vertex b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    auto rig = loadRig(root, "delta01.3di");
    assert(!Held::equipped(rig));
    Held gun(root, "WPN_CAR15AUTO");
    std::vector<Triangle> bind;
    std::vector<BonePose> rest(19);
    gun.append(bind, rig, rest);
    assert(!bind.empty());
    for (auto name : {"delta02.3di", "ranger01.3di", "esomal01.3di", "esomal03.3di"}) {
        auto armed = loadRig(root, name);
        assert(Held::equipped(armed));
        auto mesh = armed.mesh;
        gun.append(mesh, armed, rest);
        assert(mesh.size() == armed.mesh.size());
    }
    std::vector<Triangle> mesh;
    Held(root, "unknown").append(mesh, rig, rest);
    gun.append(mesh, rig, {});
    assert(mesh.empty());
    for (auto primary :
         {"wpn_car15auto", "WPN_CAR15M203AUTO", "WPN_M16BURST", "WPN_M16M203BURST", "WPN_MP5",
          "WPN_M21", "WPN_Barret", "WPN_M60", "WPN_M249SAW", "WPN_G3AUTO", "WPN_G36AUTO"}) {
        if (primary[4] == 'G' && !std::filesystem::exists(root / "EXP1.PFF"))
            continue;
        mesh.clear();
        Held(root, primary).append(mesh, rig, rest);
        assert(!mesh.empty());
        for (auto &t : mesh)
            assert(t.texture && t.texture->size() >= 128);
    }
    // A rigid attachment must maintain its distance to the wrist even as
    // the torso turns. Check the off hand independently against the barrel.
    for (auto name :
         {"dt1idlea.bad", "dt1sita.bad", "dt1runf.bad", "dt1kneel.bad", "dt1prone.bad"}) {
        auto clip = loadMotion(root, name);
        for (double time : {0., .25, .5}) {
            auto pose = clip.sample(rig, time);
            mesh.clear();
            gun.append(mesh, rig, pose);
            assert(mesh.size() == bind.size());
            auto wrist = rig.bones[Held::hand].pivot;
            auto support = rig.bones[15].pivot;
            auto left = pose[15].apply(support, support);
            double closest = 10.;
            for (size_t i = 0; i < mesh.size(); ++i) {
                auto &p = pose[Held::hand];
                assert(distance(p.apply(bind[i].a, wrist), mesh[i].a) < 1e-6);
                assert(distance(p.apply(bind[i].b, wrist), mesh[i].b) < 1e-6);
                assert(distance(p.apply(bind[i].c, wrist), mesh[i].c) < 1e-6);
                for (int j = 0; j < 3; ++j)
                    assert(distance(p.rotate(bind[i].normals[j]), mesh[i].normals[j]) < 1e-6);
                closest = std::min({closest, distance(left, mesh[i].a), distance(left, mesh[i].b),
                                    distance(left, mesh[i].c)});
            }
            assert(closest < .16);
        }
    }
    std::cout << "Third-person weapon tests passed\n";
}
