#pragma once
#include "../weapons/irons.hpp"
#include "../weapons/optics.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace bhd {
namespace weapon {
struct Profile {
    std::string_view name;
    const Iron *iron;
    const Ocular *optic;

    const char *file() const { return iron ? iron->file : optic->name; }
};

inline const Profile &profile(const std::string &primary) {
    static constexpr Profile profiles[] = {
        {"wpn_car15auto", nullptr, &oculars[0]}, {"wpn_car15m203auto", nullptr, &oculars[1]},
        {"wpn_m16burst", &irons[0], nullptr},    {"wpn_m16m203burst", &irons[1], nullptr},
        {"wpn_mp5", &irons[2], nullptr},         {"wpn_g3auto", &irons[3], nullptr},
        {"wpn_m249saw", &irons[4], nullptr},     {"wpn_m60", &irons[6], nullptr},
        {"wpn_g36auto", nullptr, &oculars[2]},   {"wpn_m21", nullptr, &oculars[4]},
        {"wpn_barret", nullptr, &oculars[5]},
    };
    for (auto &p : profiles) {
        if (std::equal(primary.begin(), primary.end(), p.name.begin(), p.name.end(),
                       [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a + 32 : a) == b; }))
            return p;
    }
    // Use the range's default carbine if an external map omits its loadout.
    return profiles[0];
}
} // namespace weapon

inline std::string weaponFile(const std::string &primary) {
    return weapon::profile(primary).file();
}

struct WeaponPose {
    double power = 0, radius = 0;
    Vertex center{};

    WeaponPose(const std::string &primary, double aim, double lower, double sway, double gait,
               double kick) {
        const auto &p = weapon::profile(primary);
        double relief;
        if (p.iron) {
            auto &i = *p.iron;
            // Iron sockets are measured in millimetres. GPM vertices use metres.
            pivot = {.001 * i.x, .001 * i.y, .001 * i.z};
            forward = {i.fx - i.x, i.fy - i.y, i.fz - i.z};
            relief = .001 * i.relief;
        } else {
            auto &o = *p.optic;
            pivot = {o.x, o.y, o.z};
            forward = {o.ax, o.ay, o.az};
            relief = o.relief;
            power = o.power;
        }
        // The gun's local -Z is up. Rotate the sight line onto camera +Z
        // without shearing the receiver or moving the front post separately.
        double length = std::hypot(forward.x, forward.y, forward.z);
        forward = {forward.x / length, forward.y / length, forward.z / length};
        double planar = std::hypot(forward.x, forward.y);
        // In the arms bind frame +Y is the support-hand side. A
        // positive camera X must point to the ejection port on the right.
        right = {forward.y / planar, -forward.x / planar, 0};
        down = {right.y * forward.z, -right.x * forward.z, planar};
        auto rotate = [](Vertex &a, Vertex &b, double angle) {
            auto c = std::cos(angle), s = std::sin(angle);
            Vertex v = a;
            a = {c * v.x - s * b.x, c * v.y - s * b.y, c * v.z - s * b.z};
            b = {s * v.x + c * b.x, s * v.y + c * b.y, s * v.z + c * b.z};
        };
        const bool mp5 = p.name == "wpn_mp5";
        double arc = 4 * aim * (1 - aim);
        rotate(right, forward, .26 * lower + .042 * (1 - aim));
        rotate(down, forward, .18 * kick - .13 * lower + (mp5 ? .006 : .033) * (1 - aim));
        rotate(right, down, .116 * arc + .24 * lower);
        // Neutral CAR15 captures place the ocular about 125 pixels
        // right and 140 below the centre at 1024 by 768. Move the
        // complete rig together and preserve the ADS eye relief.
        const bool carbine = p.optic && power == 1;
        // MP5 drum and hood centres in the retail ready pose at 1024 by 768.
        double hipRight = carbine ? .047 : power > 1 ? .133 : mp5 ? .108 : .095;
        double hipDown = carbine ? .053 : mp5 ? .101 : .098;
        center = {hipRight * (1 - aim) + .012 * arc + .005 * sway * std::sin(gait) - .055 * lower,
                  hipDown * (1 - aim) + .009 * arc + .004 * sway * std::cos(2 * gait) +
                      .055 * lower,
                  .242 * (1 - aim) + relief * aim + .025 * arc - .22 * kick};
        if (p.optic) {
            // Match the sight renderer's lens framing as the stock seats.
            double field = power == 1 ? .167 : power == 3 ? .255 : .31;
            double t = std::clamp((aim - .28) / .72, 0., 1.);
            scale += (field * relief / p.optic->radius - 1) * t * t * (3 - 2 * t);
            radius = p.optic->radius * scale / center.z;
            center.x *= scale;
            center.y *= scale;
        }
    }

    Vertex project(Vertex v) const {
        double x = v.x - pivot.x, y = v.y - pivot.y, z = v.z - pivot.z;
        auto along = [&](Vertex r) { return x * r.x + y * r.y + z * r.z; };
        return {center.x + scale * along(right), center.y + scale * along(down),
                center.z + along(forward)};
    }

  private:
    Vertex pivot{}, forward{}, right{}, down{};
    double scale = 1;
};
} // namespace bhd
