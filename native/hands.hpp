#pragma once
#include "motion.hpp"
namespace bhd {
struct HandPose {
    std::vector<Triangle> mesh;
    std::vector<BonePose> bones;
    std::vector<RigBone> bind;
    BonePose idle;
    Vertex project(Vertex v, size_t bone = 37) const {
        return bones.at(bone).apply(v, bind.at(bone).pivot);
    }
    // Express both the animated arms and gun in the idle receiver frame,
    // retaining the weapon's translation and rotation during the reload.
    Vertex local(Vertex v) const {
        auto p = bind.at(37).pivot;
        Vertex d{v.x - p.x - idle.offset.x, v.y - p.y - idle.offset.y, v.z - p.z - idle.offset.z};
        auto along = [&](Vertex axis) { return d.x * axis.x + d.y * axis.y + d.z * axis.z; };
        return {p.x + along(idle.x), p.y + along(idle.y), p.z + along(idle.z)};
    }
};

class Hands {
    Rig rig;
    Motion reloadClip, fireClip;
    std::vector<BonePose> ready;

    // GPP arms and the corresponding GPM gun contain the same first 37
    // bones. Replace the GPP ground marker with the gun's receiver and
    // accessory hierarchy, all in the common first-person bind space.
    void attach(const Bytes &data) {
        auto check = [](bool ok) {
            if (!ok)
                throw std::runtime_error("Invalid first-person weapon skeleton");
        };
        check(data.size() >= 236 && !std::memcmp(data.data(), "GPM\2", 4));
        auto u = [&](size_t p) -> size_t {
            check(p <= data.size() - 4);
            uint32_t v;
            std::memcpy(&v, data.data() + p, 4);
            return v;
        };
        size_t p = 236 + 48 * u(176);
        p += 4 + 60 * u(p);
        p += 136 + u(p + 4);
        size_t lod = p + 44 * u(136);
        size_t table = lod + 136 + 12 * u(lod + 24), count = u(lod + 16);
        check(rig.bones.size() == 38 && count >= 38 && count <= 53 &&
              table + 72 * count <= data.size());
        rig.bones.resize(count);
        for (size_t i = 0; i < count; ++i) {
            auto row = table + 72 * i;
            auto parent = u(row + 12);
            check(!i || parent < i);
            if (i && i < 37)
                check(parent == size_t(rig.bones[i].parent));
            float xyz[3];
            std::memcpy(xyz, data.data() + row + 28, 12);
            check(std::abs(xyz[0]) + std::abs(xyz[1]) + std::abs(xyz[2]) < 10.);
            if (i >= 37)
                rig.bones[i] = {int(parent), {xyz[0], xyz[1], xyz[2]}};
        }
    }

  public:
    void load(const std::filesystem::path &root, const std::string &file, bool teamSabre = false,
              bool woodland = false) {
        rig = loadRig(root, teamSabre ? "armsc.3di" : "arms.3di");
        if (woodland) {
            auto skin = std::make_shared<Bytes>(
                gpp::read(root, teamSabre ? "ahandcj.dds" : "ahandg01.dds"));
            if (!skin->empty())
                for (auto &tri : rig.mesh) {
                    tri.texture = skin;
                    tri.surface = MaterialLoad::get(skin, Finish::Fabric);
                }
        }
        attach(gpp::read(root, file));
        auto stem = file.substr(0, file.find("_1st"));
        if (stem == "cr203")
            stem = "m203";
        if (stem == "m60" || stem == "m58")
            stem = "m249";
        bool expansion = stem == "g3" || stem == "g36" || stem == "psg1";
        auto rest = gpp::read(root, stem + (expansion ? "_1rst.bad" : "_rst.bad"));
        auto idle = Motion(gpp::read(root, stem + (expansion ? "_1i.bad" : "_1d.bad")), rest);
        auto clip = [&](const char *suffix) {
            auto data = gpp::read(root, stem + suffix);
            return data.empty() ? Motion{} : Motion(data, rest);
        };
        reloadClip = clip("_1r.bad");
        fireClip = clip("_1f.bad");
        ready = idle.sample(rig, 0);
        if (ready.size() != rig.bones.size())
            throw std::runtime_error("Incompatible first-person skeleton");
    }
    HandPose sample(double, double reload, double shotAge) const {
        if (ready.empty())
            return {};
        HandPose out;
        if (reload > 0 && reloadClip.duration() > 0) {
            double end = reloadClip.duration();
            out.bones =
                reloadClip.sample(rig, std::clamp((1 - reload) * end, 0., std::nextafter(end, 0.)));
        } else if (shotAge >= 0 && shotAge < fireClip.duration()) {
            out.bones = fireClip.sample(rig, shotAge);
        } else
            out.bones = ready;
        if (out.bones.size() != ready.size())
            throw std::runtime_error("Incompatible first-person animation");
        out.mesh = rig.pose(out.bones, true);
        out.bind = rig.bones;
        out.idle = ready[37];
        return out;
    }
};
} // namespace bhd
