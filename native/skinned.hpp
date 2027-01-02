#pragma once
#include "curvature.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace bhd {
struct RigBone {
    int parent;
    Vertex pivot;
};

// Absolute model-space rotation columns and displacement of the bind pivot.
struct BonePose {
    Vertex x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, offset{};
    Vertex rotate(Vertex v) const {
        return {x.x * v.x + y.x * v.y + z.x * v.z, x.y * v.x + y.y * v.y + z.y * v.z,
                x.z * v.x + y.z * v.y + z.z * v.z};
    }
    Vertex apply(Vertex v, Vertex pivot) const {
        double a = v.x - pivot.x, b = v.y - pivot.y, c = v.z - pivot.z;
        return {pivot.x + offset.x + x.x * a + y.x * b + z.x * c,
                pivot.y + offset.y + x.y * a + y.y * b + z.y * c,
                pivot.z + offset.z + x.z * a + y.z * b + z.z * c};
    }
};

struct Rig {
    struct Skin {
        Vertex position;
        std::array<float, 4> weight;
        std::array<uint8_t, 4> bone;
        Vertex normal{};
    };
    std::vector<RigBone> bones;
    std::vector<Triangle> mesh;
    std::vector<Skin> vertices;
    std::vector<std::array<uint32_t, 3>> indices;

    std::shared_ptr<const Curvature> curvature{};

    std::vector<Triangle> pose(const std::vector<BonePose> &transforms, bool refine = false) const {
        if (transforms.empty())
            return mesh;
        // Clips can omit accessory bones. Inherit the nearest animated
        // ancestor's entire transform, including its center of rotation.
        std::vector<size_t> driver(bones.size());
        for (size_t i = 0; i < bones.size(); ++i)
            driver[i] = i < transforms.size() ? i : driver[bones[i].parent];
        struct Posed {
            Vertex position, normal;
        };
        std::vector<Posed> posed;
        posed.reserve(vertices.size());
        for (const auto &v : vertices) {
            Vertex point{}, normal{};
            for (size_t k = 0; k < 4; ++k) {
                if (!v.weight[k])
                    continue;
                auto i = driver[v.bone[k]];
                auto q = transforms[i].apply(v.position, bones[i].pivot);
                point.x += v.weight[k] * q.x;
                point.y += v.weight[k] * q.y;
                point.z += v.weight[k] * q.z;
                // Bone transforms are rigid rotations plus translation.
                // Blend directions without pivot or translation, once per vertex.
                auto n = transforms[i].rotate(v.normal);
                normal.x += v.weight[k] * n.x;
                normal.y += v.weight[k] * n.y;
                normal.z += v.weight[k] * n.z;
            }
            posed.push_back({point, unitNormal(normal)});
        }
        auto result = mesh;
        for (size_t i = 0; i < result.size(); ++i) {
            auto [a, b, c] = indices[i];
            result[i].a = posed[a].position;
            result[i].b = posed[b].position;
            result[i].c = posed[c].position;
            result[i].normals = {posed[a].normal, posed[b].normal, posed[c].normal};
        }
        if (refine && curvature) {
            std::vector<Triangle> smooth;
            curvature->refine(result, smooth);
            return smooth;
        }
        return result;
    }
};

namespace gpp {
inline Bytes read(const std::filesystem::path &root, const std::string &name) {
    for (auto archive : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
        try {
            return member(root / archive, name);
        } catch (const std::runtime_error &) {
        }
    }
    return {};
}

inline Rig decode(const std::filesystem::path &root, const Bytes &b) {
    auto check = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Invalid GPP character data");
    };
    check(b.size() >= 236 && !std::memcmp(b.data(), "GPP\2", 4));
    auto readAt = [&](size_t p, auto value) {
        check(p <= b.size() - sizeof value);
        std::memcpy(&value, b.data() + p, sizeof value);
        return value;
    };
    auto u = [&](size_t p) -> size_t { return readAt(p, uint32_t{}); };
    auto f = [&](size_t p) {
        auto v = readAt(p, float{});
        check(std::abs(v) < 10000);
        return v;
    };
    auto xyz = [&](size_t p) { return Vertex{f(p), f(p + 4), f(p + 8)}; };
    size_t p = 236 + 48 * u(176);
    p += 4 + 60 * u(p);
    p += 136 + u(p + 4);
    size_t count = u(136), lod = p + 60 * count, end = lod + 136 + u(lod);
    check(count && count <= 65535 && u(28) && end <= b.size());
    size_t table = lod + 136 + 12 * u(lod + 24), nb = u(lod + 16);
    size_t group = table + 72 * nb;
    check(nb && nb <= 256 && group + 28 <= end);
    Rig rig;
    for (size_t i = 0; i < nb; ++i) {
        auto row = table + 72 * i;
        auto parent = u(row + 12);
        check(!i || parent < i);
        rig.bones.push_back({i ? int(parent) : -1, xyz(row + 28)});
    }

    // Skinned LODs have one additional 28-byte draw group. Each draw
    // references a local bone palette, even when materials are shared.
    size_t strips = 0, s = group + 28;
    check(s + 32 * u(group + 4) <= end);
    for (size_t i = 0; i < u(group + 4); ++i, s += 32)
        strips += u(s + 4) + u(s + 12);
    size_t materials = s, nm = u(lod + 8);
    for (size_t i = 0; i < strips; ++i) {
        check(materials + 48 <= end);
        materials += 48 + 2 * u(materials + 8);
    }
    check(materials + 152 * nm <= end && nm <= 4096);
    std::vector<std::shared_ptr<const Bytes>> textures(nm);
    std::vector<std::shared_ptr<const Surface>> surfaces(nm);
    std::vector<Vertex> uv;
    for (size_t i = 0; i < strips; ++i) {
        size_t id = u(s), n = u(s + 8), first = u(s + 16), length = u(s + 20);
        size_t palette = b[s + 47];
        check(id < nm && !u(s + 12) && n % 3 == 0 && first + length <= count && palette &&
              palette <= 23 && rig.vertices.size() + length <= count &&
              rig.mesh.size() + n / 3 <= 200000);
        size_t material = materials + id * 152;
        if (!textures[id]) {
            std::string name;
            for (size_t k = 0; k < 16 && b[material + k]; ++k)
                name += char(b[material + k]);
            name = name.substr(0, name.rfind('.')) + ".dds";
            textures[id] = std::make_shared<Bytes>(read(root, name));
            surfaces[id] = MaterialLoad::get(textures[id], surfaceType(name, "", true), name);
        }
        uint32_t base = uint32_t(rig.vertices.size());
        for (size_t k = 0; k < length; ++k) {
            auto v = p + 60 * (first + k);
            Rig::Skin skin{};
            skin.position = xyz(v);
            skin.normal = unitNormal(xyz(v + 28));
            float sum = 0;
            for (size_t j = 0; j < 4; ++j) {
                auto slot = b[v + 24 + j];
                check(slot < palette);
                skin.bone[j] = b[s + 24 + slot];
                check(skin.bone[j] < nb);
                auto weight = j < 3 ? f(v + 12 + 4 * j) : std::max(0.f, 1.f - sum);
                check(weight >= 0 && weight <= 1);
                skin.weight[j] = weight;
                sum += weight;
            }
            // Retail weights are rounded to four decimal places.
            check(sum <= 1.001f);
            for (auto &weight : skin.weight)
                weight /= sum;
            rig.vertices.push_back(skin);
            uv.push_back({f(v + 44), f(v + 48), 0});
        }
        s += 48;
        for (size_t k = 0; k < n; k += 3, s += 6) {
            std::array<uint32_t, 3> idx;
            for (size_t j = 0; j < 3; ++j) {
                auto local = readAt(s + 2 * j, uint16_t{});
                check(local < length);
                idx[j] = base + local;
            }
            auto [a, d, e] = idx;
            if (a == d || a == e || d == e)
                continue;
            Triangle tri{rig.vertices[a].position, rig.vertices[d].position,
                         rig.vertices[e].position, 0x998c75, -1};
            tri.uv = {uv[a], uv[d], uv[e]};
            tri.normals = {rig.vertices[a].normal, rig.vertices[d].normal, rig.vertices[e].normal};
            tri.cutout = b[material + 57] == 2;
            if (!textures[id]->empty())
                tri.texture = textures[id];
            tri.surface = surfaces[id];
            rig.mesh.push_back(tri);
            rig.indices.push_back(idx);
        }
    }
    check(!rig.mesh.empty());
    // Tag the human head in bind space so the hit region follows every
    // pose, including crouching. Exclude arm, animal and vehicle rigs.
    if ((nb == 20 || nb == 21) && rig.bones[14].parent == 13 && rig.bones[13].parent == 2) {
        for (size_t i = 0; i < rig.mesh.size(); ++i) {
            float total = 0;
            for (auto index : rig.indices[i]) {
                const auto &v = rig.vertices[index];
                for (size_t k = 0; k < 4; ++k)
                    if (v.bone[k] == 14) total += v.weight[k];
            }
            rig.mesh[i].head = total > 1.5f;
        }
    }
    if (MaterialLoad::current && (nb == 38 || nb == 24 || nb == 20 || nb == 21)) {
        // First-person arms, crocodiles and human bodies have 38, 24
        // and 20 to 21 bones respectively. Cap shifts in metres.
        double limit = nb == 38 ? .002 : nb == 24 ? .009 : .006;
        rig.curvature = std::make_shared<Curvature>(rig.mesh, rig.indices, limit);
    }
    return rig;
}
} // namespace gpp

inline Rig loadRig(const std::filesystem::path &root, const std::string &file) {
    return gpp::decode(root, gpp::read(root, file));
}
} // namespace bhd
