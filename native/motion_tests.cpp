#include "motion.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace bhd;

static void reject(const Bytes &bad, const Bytes &rest) {
    try {
        Motion m(bad, rest);
    } catch (const std::runtime_error &) {
        return;
    }
    assert(false);
}

static double distance(Vertex p, Vertex q) { return std::hypot(p.x - q.x, p.y - q.y, p.z - q.z); }

static void retail(const std::filesystem::path &root, bool croc) {
    auto rig = loadRig(root, croc ? "croc.3di" : "delta01.3di");
    auto rest = gpp::read(root, croc ? "crocrset.bad" : "dt1rst.bad");
    std::vector<std::string> clips = {"dt1rst.bad", "dt1idlea.bad", "dt1sita.bad", "dvwlk_f.bad",
                                      "c4idl03f.bad"};
    if (croc) {
        clips = {"crc_idle.bad", "crc_walk.bad", "crc_swim.bad"};
        auto idle = gpp::read(root, "crc_idle.bad");
        reject(idle, gpp::read(root, "crc_rest.bad"));
        reject(idle, gpp::read(root, "dt1rst.bad"));
        assert(loadMotion(root, "dt1idlea.bad").sample(rig, 0).empty());
    }
    for (const auto &name : clips) {
        auto m = loadMotion(root, name);
        auto data = gpp::read(root, name);
        auto word = [&](size_t p) {
            uint32_t x;
            std::memcpy(&x, &data.at(p), 4);
            return x;
        };
        auto position = [&](const std::vector<BonePose> &poses, size_t i) {
            auto v = rig.bones[i].pivot;
            return poses[i].apply(v, v);
        };
        auto start = m.sample(rig, 0);
        assert(start.size() == (croc ? 23 : 19));
        assert(rig.pose(start).size() == rig.mesh.size());
        assert(m.sample(rig, std::numeric_limits<double>::infinity()).empty());
        assert(distance(position(start, 14), position(m.sample(rig, -m.duration()), 14)) < 1e-6);
        assert(m.duration() == word(12) / 30.);
        double error = 0;
        for (unsigned i = 0; i < word(12); ++i) {
            auto poses = m.sample(rig, i / 30.);
            // Independent height for BN15 (head on humans, left calf on Croc).
            float height;
            std::memcpy(&height, &data.at(word(64) + 24 * i + 16), sizeof(height));
            // The retail walk and swim root tables repeat the first record
            // twice at the end. The rotations still have a unique penultimate key.
            if ((name == "crc_walk.bad" || name == "crc_swim.bad") && i + 1 == word(12)) {
                auto first = data.data() + word(64);
                assert(!std::memcmp(first, first + 24 * i, 24));
                assert(!std::memcmp(first, first + 24 * (i + 1), 24));
                assert(std::abs(position(start, 14).y - height) < .001);
            } else
                error = std::max(error, std::abs(position(poses, 14).y - height));
            for (size_t j = 1; j < poses.size(); ++j) {
                auto &b = rig.bones[j];
                double length = distance(b.pivot, rig.bones[b.parent].pivot);
                assert(std::abs(distance(position(poses, j), position(poses, b.parent)) - length) < 1e-6);
            }
        }
        assert(error < (name == "c4idl03f.bad" ? .005 : .001));
        std::cout << name << " peak BN15 error " << error << " m" << std::endl;
        if (name == "crc_idle.bad") {
            auto middle = m.sample(rig, m.duration() * .5);
            auto end = m.sample(rig, m.duration() - .00001);
            assert(distance(position(start, 20), position(middle, 20)) > .15);
            assert(distance(position(start, 20), position(end, 20)) < .001);
            auto a = rig.pose(start), b = rig.pose(middle);
            double displacement = 0;
            for (size_t i = 0; i < a.size(); ++i)
                displacement = std::max(displacement, distance(a[i].a, b[i].a));
            assert(displacement > .15 && displacement < 1);
        }
        if (name == "dt1sita.bad") {
            assert(position(start, 17).y < -.3 && position(start, 11).z > .35);
        }
        if (name == "dvwlk_f.bad") {
            auto later = m.sample(rig, m.duration() * .5);
            assert(position(start, 17).z < -.3 && position(later, 17).z > .3);
            assert(distance(position(start, 17), position(m.sample(rig, m.duration() - .00001), 17)) < .005);
        }
        auto damaged = data;
        damaged.pop_back();
        reject(damaged, rest);
        damaged = data;
        damaged[word(84)] = 2;
        reject(damaged, rest);
        damaged = data;
        std::fill_n(damaged.begin() + 88, 4, 255);
        reject(damaged, rest);
        damaged = data;
        std::fill_n(damaged.begin() + word(88), 16, 0);
        reject(damaged, rest);
    }
}
int main(int argc, char **argv) {
    reject({}, {});
    reject(Bytes(1024), Bytes(1024));
    assert(Motion{}.sample(Rig{}, 0).empty());
    if (argc > 1) {
        retail(argv[1], false);
        retail(argv[1], true);
    }
    std::cout << "Motion checks passed\n";
}
