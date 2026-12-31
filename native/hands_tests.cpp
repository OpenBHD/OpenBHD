#include "hands.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
static double distance(Vertex a, Vertex b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    Hands hands;
    for (auto name :
         {"cr15", "cr203", "m16", "m203", "g3", "g36", "m21", "m249", "mp5", "m60", "m82", "b50"}) {
        std::string stem = name;
        bool expansion = stem == "g3" || stem == "g36";
        if (expansion && !std::filesystem::exists(root / "EXP1.PFF"))
            continue;
        hands.load(root, stem + "_1st.3di", expansion, expansion);
        auto pose = hands.sample(0, 0, 10);
        assert(pose.bones.size() == pose.bind.size() && pose.bones.size() >= 39);
        assert(pose.mesh.size() == 1736 && pose.mesh.front().texture);
        assert(*pose.mesh.front().texture ==
               gpp::read(root, expansion ? "ahandcj.dds" : "ihand01.dds"));
        for (Vertex p : {Vertex{}, Vertex{1, .2, -.3}, Vertex{-.05, .6, 1.8}})
            assert(distance(pose.local(pose.project(p)), p) < 1.e-5);
        auto gun = modelMesh(root, stem + "_1st.3di");
        assert(!gun.empty());
        for (int wrist : {5, 6}) {
            auto point = pose.local(pose.project(pose.bind[wrist].pivot, wrist));
            double nearest = 10;
            for (const auto &tri : gun) {
                assert(tri.object >= 37 && size_t(tri.object) < pose.bind.size());
                for (auto p : {tri.a, tri.b, tri.c})
                    nearest = std::min(nearest, distance(point, p));
            }
            assert(nearest < .08);
        }
        auto fire = hands.sample(.02, 0, .02);
        assert(fire.mesh.size() == pose.mesh.size());
        if (stem == "b50") {
            assert(distance(pose.project({-.005, .5258, 1.8227}), {-.005, 1.5957, 1.8227}) < .001);
            continue;
        }
        double travel = 0, grip = 10;
        for (int i = 0; i <= 20; ++i) {
            auto frame = hands.sample(0, 1. - i * .05, 10);
            assert(frame.mesh.size() == pose.mesh.size());
            auto v = frame.bind[38].pivot;
            auto mag = frame.project(v, 38);
            double shift = distance(mag, frame.project(v));
            if (shift > travel) {
                travel = shift;
                grip = distance(mag, frame.project(frame.bind[6].pivot, 6));
            }
        }
        // Belt-fed guns lift their top cover rather than removing a box
        // magazine from group 38.
        if (stem != "m60" && stem != "m249") {
            assert(travel > .20);
            assert(grip < .22);
        }
    }
    auto data = gpp::read(root, "cr15_1r.bad");
    auto rest = gpp::read(root, "cr15_rst.bad");
    data.resize(data.size() - 1024);
    try {
        Motion bad(data, rest);
        assert(false);
    } catch (const std::runtime_error &) {
    }
    std::cout << "First-person animation tests passed\n";
}
