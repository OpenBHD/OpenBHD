#include "skinned.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

static void near(Vertex a, Vertex b) {
    assert(std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.z - b.z) < 1.e-5);
}

static void invalid(const Bytes &b) {
    try {
        gpp::decode({}, b);
        assert(false);
    } catch (const std::runtime_error &) {
    }
}

static void normals() {
    // Rotation around an off-centre joint must not translate a normal.
    Instance obj{};
    obj.position = {-40, 23, 11};
    obj.s = 1;
    obj.cp = std::cos(.33);
    obj.sp = std::sin(.33);
    obj.cr = std::cos(-.5);
    obj.sr = std::sin(-.5);
    obj.joints.push_back({Joint::wheel, {3, 4, 5}, true, 1, 0});
    obj.pose(0, 0, .7, -.2);
    Triangle t{};
    t.joint = 1;
    t.normals[0] = {0, 1, 0};
    auto a = obj.point({}, t), b = obj.point(t.normals[0], t);
    auto n = obj.normal(t.normals[0], t);
    near(n, {b.x - a.x, b.y - a.y, b.z - a.z});
    near(obj.normal({}, t), {});
    auto turned = obj.posed(t);
    assert(!turned.joint);
    near(obj.normal(turned.normals[0], turned), n);

    Rig blend;
    blend.bones = {{-1, {}}, {0, {2, 3, 4}}};
    blend.vertices = {{{}, {.25f, .75f}, {0, 1}, {1, 0, 0}}};
    blend.mesh.resize(1);
    blend.indices.push_back({0, 0, 0});
    BonePose rotate{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}, {4, 5, 6}};
    near(blend.pose({{}, rotate})[0].normals[0], {1 / std::sqrt(10.), 0, -3 / std::sqrt(10.)});
    blend.vertices[0].normal = {};
    near(blend.pose({{}, rotate})[0].normals[0], {});
}

int main(int argc, char **argv) {
    normals();
    invalid({});
    invalid(Bytes(236));
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    // Independent GPM vertex records 3063 through 3065 and the first
    // GPP vertex. Smooth corners must remain distinct within a face.
    auto airframe = modelMesh(root, "fah6b.3di");
    assert(!airframe.empty());
    near(airframe.front().normals[0], {-.0387857, .1713596, .9844448});
    near(airframe.front().normals[1], {.0234655, .5959212, .8027001});
    near(airframe.front().normals[2], {.00000494, .0669475, .9977565});
    auto rig = loadRig(root, "delta01.3di");
    near(rig.mesh.front().normals[0], {-.6689721, -.5940983, -.4466805});
    assert(rig.bones.size() == 21 && rig.vertices.size() == 1737 && rig.mesh.size() == 1815);
    assert(!rig.mesh.front().head);
    auto heads = std::count_if(rig.mesh.begin(), rig.mesh.end(), [](const Triangle &tri) { return tri.head; });
    assert(heads > 0 && size_t(heads) < rig.mesh.size() / 2);
    assert(rig.bones[0].parent == -1 && rig.bones[15].parent == 10);
    assert(rig.vertices[0].bone[0] == 7 && rig.vertices[1057].bone[0] == 4 &&
           rig.vertices[1495].bone[0] == 13);
    assert(*rig.mesh[0].texture == gpp::read(root, "adltatan.dds"));
    assert(*rig.mesh.back().texture == gpp::read(root, "idltf01a.dds"));
    auto raw = gpp::read(root, "delta01.3di");
    raw.resize(raw.size() / 3);
    invalid(raw);
    BonePose turn{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}, {.15, 1., .32}};
    auto posed = rig.pose({turn});
    for (size_t i = 0; i < posed.size(); ++i) {
        auto &t = rig.mesh[i];
        near(posed[i].a, turn.apply(t.a, rig.bones[0].pivot));
        near(posed[i].b, turn.apply(t.b, rig.bones[0].pivot));
        near(posed[i].c, turn.apply(t.c, rig.bones[0].pivot));
        assert(t.texture == posed[i].texture);
        for (int j = 0; j < 3; ++j) {
            auto n = t.normals[j];
            near(posed[i].normals[j], {n.z, n.y, -n.x});
        }
    }
    // Isolate one hip influence in a vertex shared by three bones.
    std::vector<BonePose> transforms(19);
    transforms[7].offset.x = 1.;
    auto shifted = rig.pose(transforms);
    bool found = false;
    for (size_t i = 0; i < shifted.size(); ++i)
        if (rig.indices[i][0] == 0) {
            auto v = rig.mesh[i].a;
            v.x += .7634;
            near(shifted[i].a, v);
            near(shifted[i].normals[0], rig.mesh[i].normals[0]);
            found = true;
        }
    assert(found);
    for (auto name : {"ranger01.3di", "esomal01.3di", "csomalf1.3di", "cplt.3di", "cdlt01.3di"}) {
        if (!std::filesystem::exists(root / "EXP1.PFF") && name[0] == 'c' && name[1] != 's')
            continue;
        auto body = loadRig(root, name);
        auto bind = body.pose(std::vector<BonePose>(19));
        for (size_t i = 0; i < bind.size(); ++i) {
            near(bind[i].a, body.mesh[i].a);
            near(bind[i].b, body.mesh[i].b);
            near(bind[i].c, body.mesh[i].c);
            assert(bind[i].texture && bind[i].texture->size() >= 128);
        }
    }
    for (int i = 2; i < argc; ++i) {
        try {
            auto body = loadRig(root, argv[i]);
            assert(body.pose({turn}).size() == body.mesh.size());
        } catch (...) {
            std::cerr << "Failed to load " << argv[i] << '\n';
            throw;
        }
    }
    std::cout << "Character rig tests passed\n";
}
