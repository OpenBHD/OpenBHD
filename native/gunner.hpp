#pragma once
#include "skinned.hpp"
#include <set>

namespace bhd::gunner {
// Ranger01, Ranger02, Delta03 and Tenthmt2 have rigid BN17 rifle parts.
// Delta03 also puts its sight on the uniform texture ahead of the knuckles.
// Keep the shared infantry rig intact, including its curvature indices.
inline Rig unarmed(const Rig &source) {
    constexpr int wrist = 16;
    const auto hand = source.bones.at(wrist).pivot;
    std::set<const Bytes *> weapons;
    for (size_t i = 0; i < source.indices.size(); ++i)
        for (auto j : source.indices[i]) {
            const auto &v = source.vertices[j];
            if (v.bone[0] == wrist && v.position.x > hand.x + .40)
                weapons.insert(source.mesh[i].texture.get());
        }
    Rig result;
    result.bones = source.bones;
    std::vector<uint32_t> remap(source.vertices.size(), UINT32_MAX);
    for (size_t i = 0; i < source.indices.size(); ++i) {
        bool rigid = true, forward = true;
        for (auto j : source.indices[i]) {
            const auto &v = source.vertices[j];
            rigid &= v.bone[0] == wrist && v.weight[0] > .999f;
            forward &= v.position.x > hand.x + .16;
        }
        if (rigid && (forward || weapons.count(source.mesh[i].texture.get())))
            continue;
        auto indices = source.indices[i];
        for (auto &j : indices) {
            if (remap[j] == UINT32_MAX) {
                remap[j] = uint32_t(result.vertices.size());
                result.vertices.push_back(source.vertices[j]);
            }
            j = remap[j];
        }
        result.indices.push_back(indices);
        result.mesh.push_back(source.mesh[i]);
    }
    if (source.curvature)
        result.curvature = std::make_shared<Curvature>(result.mesh, result.indices, .006);
    return result;
}

// Swing a posed limb onto a new axis without adding twist.
inline void swing(BonePose &bone, Vertex from, Vertex to) {
    auto a = unitNormal(from), b = unitNormal(to), axis = cross(a, b);
    const double k = 1. + dot(a, b);
    if (k < 1.e-6)
        return;
    auto rotate = [&](Vertex v) {
        auto d = cross(axis, v);
        return v + d + cross(axis, d) * (1. / k);
    };
    bone.x = rotate(bone.x);
    bone.y = rotate(bone.y);
    bone.z = rotate(bone.z);
}

inline void align(const Rig &rig, std::vector<BonePose> &pose) {
    if (pose.size() < 19 || rig.bones.size() < 19)
        return;
    auto point = [&](int i) { return rig.bones[i].pivot + pose[i].offset; };
    // h50cal.3di rear vertical grip cylinders, relative to the stance
    // defined by usegun.z = -.2333 and camera.y = 1.4032 in Emplacements.
    for (int side : {-1, 1}) {
        const int upper = side == 1 ? 5 : 6, lower = upper + 4, hand = side == 1 ? 16 : 15;
        const Vertex grip{side == 1 ? .081 : -.0775, 1.4513, .4283};
        const auto shoulder = point(upper), elbow = point(lower), wrist = point(hand);
        const auto goal = grip - pose[hand].rotate({side * .060, -.062, .034});
        // Preserve the retail dt1mi2gu elbow bend plane and both segment lengths.
        auto arm = elbow - shoulder, forearm = wrist - elbow, line = goal - shoulder;
        double span = std::sqrt(dot(line, line));
        if (span < 1.e-5)
            continue;
        auto axis = line * (1. / span);
        auto pole = unitNormal(arm - axis * dot(arm, axis));
        double along = (dot(arm, arm) + span * span - dot(forearm, forearm)) / (2 * span);
        double height = std::sqrt(std::max(0., dot(arm, arm) - along * along));
        auto bend = shoulder + axis * along + pole * height;
        swing(pose[upper], arm, bend - shoulder);
        swing(pose[lower], forearm, goal - bend);
        pose[lower].offset = bend - rig.bones[lower].pivot;
        pose[hand].offset = goal - rig.bones[hand].pivot;
    }
}
} // namespace bhd::gunner
