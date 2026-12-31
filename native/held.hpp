#pragma once
#include "skinned.hpp"
#include "weapon.hpp"

namespace bhd {
struct Held {
    static constexpr size_t hand = 16; // BN17 R Hand

    Held(const std::filesystem::path &root, std::string primary) {
        for (char &c : primary)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        auto &profile = weapon::profile(primary);
        if (primary != profile.name)
            return;
        std::string file = profile.file();
        file.replace(file.find("_1st"), 4, "_3rd");
        weapon = modelMesh(root, file);
        // Third-person CAR15 and Barrett scopes use untextured translucent
        // lens triangles. Leave those open as in the first-person GPM loader.
        weapon.erase(std::remove_if(weapon.begin(), weapon.end(),
                                    [](const Triangle &t) { return !t.texture; }),
                     weapon.end());
        // The Delta02 M203 muzzle ring and butt plate define the barrel
        // axis and roll in the human bind pose. The separate GPM models
        // share a grip origin at the trigger, ahead of the wrist pivot.
        const BonePose grip{{.180176, -.080896, -.980302},
                            {.602415, .796916, .044959},
                            {.777582, -.598649, .192318},
                            {.060, -.062, .034}};
        for (auto &tri : weapon) {
            tri.a = grip.apply(tri.a, {});
            tri.b = grip.apply(tri.b, {});
            tri.c = grip.apply(tri.c, {});
            for (auto &n : tri.normals)
                n = grip.rotate(n);
        }
    }

    static bool equipped(const Rig &rig) {
        // A number of actors carry a weapon inside their GPP, sometimes
        // sharing a texture with the uniform. Check the reach of the
        // hand-weighted geometry in bind space, before any clip motion.
        if (rig.bones.size() <= hand)
            return false;
        auto wrist = rig.bones[hand].pivot;
        for (const auto &v : rig.vertices)
            if (v.position.x > wrist.x + .30 && v.bone[0] == hand)
                return true;
        return false;
    }

    void append(std::vector<Triangle> &mesh, const Rig &rig,
                const std::vector<BonePose> &pose) const {
        if (weapon.empty() || pose.size() <= hand || rig.bones.size() < 19 ||
            rig.bones[hand].parent != 9 || equipped(rig))
            return;
        auto pivot = rig.bones[hand].pivot;
        auto point = [&](Vertex v) {
            return pose[hand].apply({pivot.x + v.x, pivot.y + v.y, pivot.z + v.z}, pivot);
        };
        mesh.reserve(mesh.size() + weapon.size());
        for (auto t : weapon) {
            t.a = point(t.a);
            t.b = point(t.b);
            t.c = point(t.c);
            for (auto &n : t.normals)
                n = pose[hand].rotate(n);
            mesh.push_back(t);
        }
    }

  private:
    std::vector<Triangle> weapon;
};
} // namespace bhd
