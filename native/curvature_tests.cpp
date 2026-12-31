#include "hands.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

static bool near(Vertex a, Vertex b) { return dot(a - b, a - b) < 1.e-18; }
static void seams() {
    Triangle t{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 0, 1};
    Triangle u{{1, 0, 0}, {0, 0, 0}, {1, -1, 0}, 0, 2};
    Vertex left{-.6, 0, .8}, right{.6, 0, .8};
    t.normals = {left, right, left};
    u.normals = {right, left, right};
    t.uv[1].x = u.uv[0].x = 1;
    std::vector<std::array<uint32_t, 3>> ids{{0, 1, 2}, {1, 0, 3}};
    Curvature curve({t, u}, ids, 1.);
    assert(curve.size() == 1);
    std::vector<Triangle> out;
    curve.refine({t, u}, out);
    assert(out.size() == 4);
    auto p = out[0].b;
    assert(p.z > 0 && p.z < .08 && p.x == .5 && p.y == 0);
    assert(near(p, out[1].a) && near(p, out[2].b) && near(p, out[3].a));
    assert(near(out[0].normals[1], {0, 0, 1}) && out[0].uv[1].x == .5);
    for (auto &s : out)
        assert(cross(s.b - s.a, s.c - s.a).z > 0);
    // Independent texture islands and unshared indices never borrow a
    // tangent, even if both bind positions happen to coincide.
    assert(Curvature({t, u}, {{0, 1, 2}, {4, 5, 3}}, 1.).size() == 0);
    u.texture = std::make_shared<Bytes>();
    assert(Curvature({t, u}, ids, 1.).size() == 0);
}

static void checkPose(const Rig &rig, const std::vector<BonePose> &bones) {
    auto bind = rig.pose(bones);
    for (size_t i = 0; i < bind.size(); i++)
        bind[i].object = int(i);
    std::vector<Triangle> mesh;
    rig.curvature->refine(bind, mesh);
    assert(mesh.size() == bind.size() + 2 * rig.curvature->size());
    for (auto &t : mesh) {
        const auto &src = bind.at(t.object);
        auto original = cross(src.b - src.a, src.c - src.a);
        if (dot(original, original) > 1.e-20)
            assert(dot(original, cross(t.b - t.a, t.c - t.a)) > 0);
        assert(t.surface == src.surface && t.texture == src.texture);
    }
}
int main(int argc, char **argv) {
    seams();
    if (argc < 2)
        return 0;
    auto root = std::filesystem::path(argv[1]);
    assert(!loadRig(root, "delta01.3di").curvature);
    MaterialLoad enabled(true);
    for (auto name : {"delta01.3di", "croc.3di"}) {
        bool croc = name[0] == 'c';
        if (croc && !std::filesystem::exists(root / "EXP1.PFF"))
            continue;
        auto rig = loadRig(root, name);
        assert(rig.curvature && rig.curvature->size() > 500);
        auto clip = loadMotion(root, croc ? "crc_swim.bad" : "dvwlk_f.bad");
        for (int i = 0; i < 12; ++i)
            checkPose(rig, clip.sample(rig, i * clip.duration() / 12.));
        World w;
        auto source = std::make_shared<std::vector<Triangle>>(rig.mesh);
        for (int i = 0; i < 8; i++) {
            Instance obj{};
            obj.mesh = source;
            obj.curvature = rig.curvature;
            obj.object = i;
            obj.position.x = 8 - i;
            w.objects.push_back(obj);
        }
        SmoothActors actors;
        actors.prepare(w, {});
        assert(&actors.mesh(w.objects.front()) == source.get());
        assert(actors.mesh(w.objects.back()).size() > rig.mesh.size());
        assert(w.objects.back().mesh->size() == rig.mesh.size());
        actors.prepare(w, {40, 0, 0});
        assert(&actors.mesh(w.objects.back()) == source.get());
        std::cout << name << " " << rig.curvature->size() << " curved edges\n";
    }
    Hands hands;
    hands.load(root, "cr15_1st.3di");
    for (double reload : {0., .5, 1.}) {
        auto p = hands.sample(0, reload, 10);
        assert(p.mesh.size() > 1736 && p.mesh.front().texture && p.mesh.front().surface);
    }
}
