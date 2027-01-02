#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace bhd {
struct RifleProfile {
    std::string_view primary;
    const char *label, *icon, *sound;
    int capacity, total;
    int burst; // 0 continuous, otherwise rounds per press
    const char *archive = "localres.pff";
    const char *loop = nullptr, *tail = nullptr;
    double interval = .09, recoil = 1.12;
    // Direct personnel hits only. The mounted and peer rules are separate.
    int actorDamage() const {
        if (primary == "WPN_M21")
            return 105;
        if (primary == "WPN_MP5")
            return 40;
        if (primary == "WPN_Barret")
            return 451;
        if (primary == "WPN_M60" || primary == "WPN_G3AUTO")
            return 115;
        return 51;
    }
    bool mounted() const { return capacity == 0; }
};

inline RifleProfile rifleProfile(std::string_view primary) {
    // Quantities are the displayed Rounds Per Clip and Rounds Carried in the
    // retail loadout selector. A loaded magazine is part of the total.
    static constexpr RifleProfile profiles[] = {
        {"WPN_CAR15AUTO", "CAR15 - Auto", "h_cr15a.tga", "c15n4.wav", 30, 300, 0},
        {"WPN_CAR15M203AUTO", "CAR15/203 - Auto", "h_cr203a.tga", "c15n4.wav", 30, 300, 0},
        {"WPN_M16BURST", "M16 - Burst", "h_16a.tga", "gsm16nr7.wav", 30, 300, 3},
        {"WPN_M16M203BURST", "M16/203 - Burst", "h_16203a.tga", "gsm16nr7.wav", 30, 300, 3},
        {"WPN_MP5", "MP5", "h_mp5.tga", "mp5sup5.wav", 30, 300, 0},
        {"WPN_M21", "M21", "h_m21.tga", "gsm21n1.wav", 20, 200, 1},
        {"WPN_Barret", "Barrett", "h_barret.tga", "baretx5.wav", 10, 100, 1},
        {"WPN_M60", "M60", "h_m60.tga", "m60n6.wav", 200, 600, 0},
        {"WPN_M249SAW", "SAW", "h_saw.tga", "gssawnr.wav", 200, 600, 0},
        {"WPN_G3AUTO", "G3 - Auto", "h_g3a.tga", "gs_hk3ac.wav", 20, 300, 0, "EXP1.PFF"},
        {"WPN_G36AUTO", "G36 - Auto", "h_g36a.tga", "gs_hk36c.wav", 30, 300, 0, "EXP1.PFF"},
        // Mounted guns have no magazine. The firing cadence and kick are
        // native runtime tuning. Audio and HUD art come from localres.pff.
        {"h50cal", ".50 Cal", "h_50cal.tga", "gs50cal1.wav", 0, 0, 0, "localres.pff", "lp50cal.wav",
         "50caltail.wav", .10, .32},
        {"ug50cal", ".50 Cal", "h_50cal.tga", "gs50cal1.wav", 0, 0, 0, "localres.pff",
         "lp50cal.wav", "50caltail.wav", .10, .32},
        {"minigun", "Minigun", "h_minign.tga", "mghead7.wav", 0, 0, 0, "localres.pff", "lpmgn7.wav",
         "mgtail7.wav", .02, .045},
    };
    for (const auto &p : profiles)
        if (std::equal(primary.begin(), primary.end(), p.primary.begin(), p.primary.end(),
                       [](char a, char b) {
                           auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; };
                           return lower(a) == lower(b);
                       }))
            return p;
    return profiles[0]; // Same carbine fallback as weapon::profile for external maps.
}

// Rifle timers use seconds. The recoil angle affects both rendering and the
// next shot, leaving the player's mouse input independent of recoil recovery.
struct Rifle {
    RifleProfile profile;
    int capacity, magazine, reserve;
    int pending = 0;
    Rifle() : Rifle("WPN_CAR15AUTO") {
        reserve = 120;
        profile.total = capacity + reserve;
    }
    explicit Rifle(std::string_view primary)
        : profile(rifleProfile(primary)), capacity(profile.capacity), magazine(capacity),
          reserve(profile.total - capacity) {}
    bool mounted() const { return profile.mounted(); }
    std::string ammoText() const {
        return mounted() ? "Unlimited" : std::to_string(magazine) + "/" + std::to_string(reserve);
    }
    static constexpr double reloadTime = 2.15;
    double cooldown = 0, reload = 0, kick = 0, hit = 0, aim = 0;
    bool held = false, pressed = false, sight = false;

    void release() {
        held = pressed = sight = false;
        pending = 0;
        aim = 0;
    }
    void startReload() {
        if (!mounted() && magazine < capacity && reserve && !reload) {
            reload = reloadTime;
            pending = 0;
            pressed = false;
        }
    }
    double zoom() const { return 1. + .6 * aim; }
    double angle(double pitch) const { return std::clamp(pitch + kick, -45., 45.); }
    template <typename Shot> void tick(double dt, double pitch, Shot shot) {
        if (!std::isfinite(dt) || dt < 0)
            return;
        double blend = std::min(1., dt * 7.);
        aim += std::clamp((sight && !reload ? 1. : 0.) - aim, -blend, blend);
        hit = std::max(0., hit - dt);
        kick *= std::exp(-8. * dt);
        if (reload) {
            reload = std::max(0., reload - dt);
            if (!reload) {
                int rounds = std::min(capacity - magazine, reserve);
                magazine += rounds;
                reserve -= rounds;
            }
            cooldown = 0;
            pressed = false;
            return;
        }
        // A tap between two ticks must still fire. Never bank unused time
        // while idle or transfer a pending click across a reload.
        if (profile.burst && pressed && !pending && magazine)
            pending = std::min(magazine, profile.burst);
        bool fire = profile.burst ? pending > 0 : held || pressed;
        pressed = false;
        cooldown = cooldown > 0 ? cooldown - dt : 0;
        while (fire && (mounted() || magazine > 0) && cooldown <= 0) {
            if (shot(angle(pitch)))
                hit = .17;
            if (!mounted())
                --magazine;
            kick += profile.recoil - (mounted() ? 0. : .54 * aim);
            cooldown += profile.interval;
            if (pending)
                --pending;
            fire = profile.burst ? pending > 0 : held;
        }
        cooldown = std::max(0., cooldown);
    }
};
} // namespace bhd
