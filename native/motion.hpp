#pragma once
#include "skinned.hpp"
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace bhd {
// The BAD tracks contain absolute orientations, unlike the joint
// offsets in the GPP mesh. Remove the retail rest orientation before skinning.
class Motion {
    static constexpr size_t human = 19, crocodile = 23, arms = 38, maxBones = 53;
    size_t count = 0;
    struct Quaternion {
        double x, y, z, w;
        double dot(Quaternion q) const { return x * q.x + y * q.y + z * q.z + w * q.w; }
        Quaternion normalized() const {
            double n = std::sqrt(dot(*this));
            if (!(n >= .5 && n <= 1.5))
                throw std::runtime_error("Invalid BAD rotation");
            return {x / n, y / n, z / n, w / n};
        }
        Quaternion interpolate(Quaternion b, double t) const {
            double s = 1 - t;
            if (dot(b) < 0)
                t = -t;
            return Quaternion{s * x + t * b.x, s * y + t * b.y, s * z + t * b.z, s * w + t * b.w}
                .normalized();
        }
        BonePose relative(Quaternion rest) const {
            // q * inverse(rest), reflected across X from BAD to GPP.
            double a = x * rest.w - w * rest.x - y * rest.z + z * rest.y;
            double b = -y * rest.w + w * rest.y + z * rest.x - x * rest.z;
            double c = -z * rest.w + w * rest.z + x * rest.y - y * rest.x;
            double d = dot(rest);
            return {{1 - 2 * (b * b + c * c), 2 * (a * b + c * d), 2 * (a * c - b * d)},
                    {2 * (a * b - c * d), 1 - 2 * (a * a + c * c), 2 * (b * c + a * d)},
                    {2 * (a * c + b * d), 2 * (b * c - a * d), 1 - 2 * (a * a + b * b)},
                    {}};
        }
    };
    struct Key {
        unsigned frame;
        Quaternion rotation;
    };
    std::array<std::vector<Key>, maxBones> tracks;
    std::array<Quaternion, maxBones> bind{};
    std::vector<Vertex> roots;
    std::vector<Vertex> translations;
    unsigned rate = 0, length = 0;

    void decode(const Bytes &data, bool reference = false) {
        auto check = [](bool ok) {
            if (!ok)
                throw std::runtime_error("Unsupported or damaged BAD clip");
        };
        auto u16 = [&](size_t p) -> unsigned {
            check(p + 2 <= data.size());
            return data[p] | unsigned(data[p + 1]) << 8;
        };
        auto u32 = [&](size_t p) { return u16(p) | (u16(p + 2) << 16); };
        auto number = [&](size_t p) {
            auto v = u32(p);
            float f;
            std::memcpy(&f, &v, sizeof(f));
            check(std::isfinite(f) && std::abs(f) < 1024);
            return f;
        };
        rate = u32(8);
        length = u32(12);
        count = u32(20);
        bool firstPerson = count >= arms && count <= maxBones;
        check(count == human || count == crocodile || firstPerson);
        size_t bones = u32(24), root = u32(64);
        bool reset = reference && count == crocodile;
        check(u32(0) == 1 && u32(4) == 80 && rate && rate <= 240 && length && length <= 65535 &&
              (reset ? (u32(16) == 0 && length == 1) : (u32(16) >> 1) == unsigned(firstPerson)) &&
              u32(28) == 80 && u32(44) == 100 && u32(48) == 12 && u32(52) == 16 &&
              u32(60) == length + 1 && bones + 100 * count <= data.size() &&
              root + 24 * (length + 1) <= bones);
        if (count == crocodile)
            check(!std::memcmp(data.data() + bones, "BN01 CR ", 8));
        if (firstPerson)
            check(!std::memcmp(data.data() + bones, "BN01 Pelvis", 11));
        for (size_t i = 0; i < count; ++i) {
            size_t p = 80 + i * 12, n = u32(p), delta = u32(p + 4), values = u32(p + 8);
            check((data[bones + i * 100] | 32) == 'b' && (data[bones + i * 100 + 1] | 32) == 'n' &&
                  data[bones + i * 100 + 2] == '0' + (i + 1) / 10 &&
                  data[bones + i * 100 + 3] == '0' + (i + 1) % 10);
            check(n && n <= length + 1 && delta >= 80 + 12 * count && delta + 2 * n <= values &&
                  values + 16 * n <= root);
            auto &track = tracks[i];
            track.reserve(n);
            unsigned frame = 0;
            for (size_t k = 0; k < n; ++k) {
                size_t q = values + 16 * k;
                unsigned span = u16(delta + 2 * k);
                // Deltas advance to the current key, starting one frame before zero.
                check(span && (k || span == 1) && frame + span <= length + 1);
                frame += span;
                Quaternion rot{number(q), number(q + 4), number(q + 8), number(q + 12)};
                track.push_back({frame - 1, rot.normalized()});
            }
            // dt1rst omits the final repeated key.
            check(frame == length + 1 || frame == length);
        }
        // First-person clips carry a frame-major translation table immediately
        // after the names. This moves the shoulders, magazines and belt links
        // independently of rotation. Ignore trailing exporter padding.
        if (firstPerson) {
            const size_t first = bones + 100 * count;
            const size_t entries = count * (length + 1);
            check(first + 12 * entries <= data.size());
            translations.reserve(entries);
            for (size_t k = 0; k < entries; ++k) {
                auto p = first + 12 * k;
                translations.push_back({-number(p), number(p + 4), number(p + 8)});
            }
        }
        for (unsigned i = 0; i <= length; ++i) {
            size_t p = root + 24 * i;
            // Keep the lateral sway and hip height. Mission routes supply travel.
            roots.push_back({-number(p), number(p + 12), number(p + 4)});
        }
    }

  public:
    Motion() = default;
    Motion(const Bytes &clip, const Bytes &rest) {
        Motion reference;
        reference.decode(rest, true);
        decode(clip);
        if (count != reference.count)
            throw std::runtime_error("Mismatched BAD rest skeleton");
        for (size_t i = 0; i < count; ++i)
            bind[i] = reference.tracks[i].front().rotation;
    }
    double duration() const { return rate ? double(length) / rate : 0; }
    std::vector<BonePose> sample(const Rig &rig, double seconds) const {
        // The Team Sabre G3 and G36 carry an extra, unused BAD track.
        const size_t used = count == 40 && rig.bones.size() == 39 ? 39 : count;
        if (!rate || rig.bones.size() < used || !std::isfinite(seconds))
            return {};
        if ((rig.bones[5].parent == 3 && rig.bones[6].parent == 4 && rig.bones[2].parent == 0 &&
             rig.bones[7].parent == 5) != (count >= arms))
            return {};
        // BN09 and BN10 are the two thighs on the crocodile, but BN10
        // is a forearm on a person. Avoid skinning a mismatched skeleton.
        if ((rig.bones[8].parent == 0 && rig.bones[9].parent == 0) != (count == crocodile))
            return {};
        double frame = std::fmod(seconds, duration()) * rate;
        if (frame < 0)
            frame += length;
        size_t lo = std::min<size_t>(size_t(frame), length - 1);
        double t = frame - lo;
        std::vector<BonePose> result(used);
        for (size_t i = 0; i < used; ++i) {
            auto &track = tracks[i];
            auto next = std::upper_bound(track.begin(), track.end(), frame,
                                         [](double f, const Key &k) { return f < k.frame; });
            auto &a = *(next - 1);
            auto q = a.rotation;
            if (next != track.end())
                q = q.interpolate(next->rotation, (frame - a.frame) / (next->frame - a.frame));
            auto &pose = result[i];
            pose = q.relative(bind[i]);
            const auto &bone = rig.bones[i];
            Vertex p = bone.pivot;
            if (!i) {
                // Croc.3di stores its root at the model origin. The animation
                // root lies halfway between the two rear leg sockets.
                if (count == crocodile) {
                    auto a = rig.bones[8].pivot, b = rig.bones[9].pivot;
                    p = pose.apply({(a.x + b.x) * .5, (a.y + b.y) * .5, (a.z + b.z) * .5}, p);
                }
                auto u = roots[lo], v = roots[lo + 1];
                pose.offset = {u.x + t * (v.x - u.x) - p.x, u.y + t * (v.y - u.y) - p.y,
                               u.z + t * (v.z - u.z) - p.z};
            } else {
                if (bone.parent < 0 || size_t(bone.parent) >= i)
                    throw std::runtime_error("Incompatible BAD hierarchy");
                auto v = result[bone.parent].apply(p, rig.bones[bone.parent].pivot);
                pose.offset = {v.x - p.x, v.y - p.y, v.z - p.z};
            }
            if (!translations.empty()) {
                const auto &a = translations[count * lo + i],
                           &b = translations[count * (lo + 1) + i];
                pose.offset.x += a.x + t * (b.x - a.x);
                pose.offset.y += a.y + t * (b.y - a.y);
                pose.offset.z += a.z + t * (b.z - a.z);
            }
        }
        return result;
    }
};

inline Motion loadMotion(const std::filesystem::path &root, const std::string &file) {
    auto data = gpp::read(root, file);
    // crc_rest is itself an animated pose. The static crocrset export
    // supplies the bind rotations matching the GPP limbs and jaw.
    bool croc = data.size() >= 24 && data[20] == 23;
    return Motion(data, gpp::read(root, croc ? "crocrset.bad" : "dt1rst.bad"));
}
} // namespace bhd
