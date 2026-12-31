#pragma once
#include "impact.hpp"
#include "parallel.hpp"

namespace bhd {
// MED action 27 and WAC targetfx name a target number, not an object SSN.
// Match the saved name rather than the effect ordinal, which changes across maps.
class MissionFx {
    enum Kind { None, Dirt, Water, Steam, Haze, Smoke, Red, Plume, Fire, Flash, Fuel };
    struct Target {
        Vertex at{};
        Kind kind = None;
        double scale = 1;
    };
    struct Emitter {
        Target source;
        double start = 0;
        unsigned seed = 0;
    };
    struct Puff {
        const Impact::Sprite *sprite;
        Vertex camera;
        double size, angle, alpha;
        unsigned color;
        bool additive;
    };
    std::array<Target, 256> targets{};
    std::vector<Emitter> active;
    unsigned sequence = 0;
    Impact::Sprite dirt, splash, smoke, flame, glow;

    static Target identify(const Object &o) {
        std::string name = o.effectName;
        for (char &c : name)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        const Vertex p{o.x, o.y, o.z};
        if (name == "effect_fraggrnddirt" || name == "effect_stoneexp" ||
            name.find("effect_exp_dirt_sm_") == 0)
            return {p, Dirt};
        if (name == "effect_waterexp")
            return {p, Water};
        if (name == "effect_boat01steam2")
            return {p, Steam};
        if (name == "effect_hazewhitexxlflat")
            return {p, Haze, 2.5};
        if (name == "effect_hazewhitelg")
            return {p, Haze};
        if (name == "effect_smokegrndrd")
            return {p, Red};
        if (name == "effect_smokegrnd" || name == "effect_fxgsmokm")
            return {p, Smoke};
        if (name == "effect_fxgsmokl")
            return {p, Smoke, 1.5};
        if (name == "effect_smolderplume1")
            return {p, Plume};
        if (name == "effect_fxfire2mf" || name == "effect_fire2x2")
            return {p, Fire};
        if (name == "effect_fxfire4m" || name == "effect_fire4x4")
            return {p, Fire, 2};
        if (name == "effect_fxfire6m")
            return {p, Fire, 3};
        if (name == "effect_flashbang")
            return {p, Flash};
        if (name == "effect_fuelxp1" || name == "effect_fuelxp2")
            return {p, Fuel};
        return {};
    }

    // Timing and trajectories are estimates. Sample from the simulation clock
    // so frame rate, camera changes and the scope pass cannot advance the effect.
    static double lifetime(Kind k) {
        switch (k) {
        case Dirt:
            return 1.45;
        case Water:
            return 2.1;
        case Flash:
            return .22;
        case Haze:
            return 14;
        case Fire:
            return 45;
        default:
            return 22;
        }
    }
    void sample(const Emitter &e, const Raster &r, double t, std::vector<Puff> &out) const {
        auto k = e.source.kind;
        double s = e.source.scale;
        double fade = std::min(1., (lifetime(k) - t) * .35);
        auto add = [&](const Impact::Sprite &tex, Vertex offset, double size, double angle,
                       double opacity, unsigned color, bool bright = false) {
            auto p = r.camera(e.source.at + offset * s);
            if (p.z <= .15 || size <= 0 || opacity <= 0)
                return;
            size *= s;
            if (std::abs(p.x) > p.z * .5 * r.w / r.focal + size ||
                std::abs(p.y + p.z * (r.horizon - r.h * .5) / r.focal) >
                    p.z * .5 * r.h / r.focal + size)
                return;
            if (r.lighting)
                opacity *= std::clamp(1. - p.z * r.lighting->density, 0., 1.);
            if (opacity > .005)
                out.push_back({&tex, p, size, angle, opacity, color, bright});
        };
        if (k == Flash) {
            add(glow, {}, 6., 0., 3. * (1. - t / lifetime(k)), 0xffffee, true);
            return;
        }
        for (int i = 0; i < 9; ++i) {
            double a = e.seed * .713 + i * 2.39996323;
            double f = .5 + .5 * std::sin(3.77 * a);
            Vertex radial{std::cos(a), std::sin(a), 0};
            if (k == Water || k == Dirt) {
                double h = t * ((k == Water ? 8. : 5.) * (.5 + .8 * f) - 4.905 * t);
                if (h > 0)
                    add(k == Water ? splash : dirt, radial * (t * (3. - 2.5 * f)) + Vertex{0, 0, h},
                        (k == Water ? 1.65 : .8) + t * (1. + f), a + t, 1. - t / lifetime(k),
                        k == Water ? 0xe3f6ff : 0xc49d76);
                if (k == Dirt && i < 4)
                    add(dirt, radial * (1.45 * t) + Vertex{0, 0, .12 + .4 * t}, .6 + 2.4 * t,
                        a - .4 * t, .9 * (1. - t / lifetime(k)), 0xc2a380);
                continue;
            }
            if (k == Haze) {
                double radius = (1. + 3. * f) * std::min(1., t * .4);
                add(smoke, radial * radius + Vertex{t * .14, 0, .36 + .42 * f},
                    3. + std::min(3., t), a + .06 * t, .37 * std::min(1., t) * fade, 0xffffff);
                continue;
            }
            bool hot = k == Fire || k == Fuel;
            if (hot && i < 5) {
                double u = std::fmod(t * (1.3 + .4 * f) + i * .2, 1.);
                add(flame, radial * (.25 + .4 * u) + Vertex{0, 0, .4 + 1.14 * u}, 2.25 - .6 * u,
                    .18 * std::sin(a + t * 5), 1.6 * std::sin(3.14159265 * u) * fade, 0xffffff,
                    true);
            }
            double period = hot || k == Plume ? 5. : 3.2;
            double age = std::fmod(t + period * i / 9., period);
            if (age > t)
                continue;
            double u = age / period;
            double height = hot || k == Plume ? 1. + 8. * u : k == Steam ? 4. * u : .3 + 2.7 * u;
            auto color = k == Red ? 0xe83321u : hot || k == Plume ? 0x464344u : 0xeeeeeeu;
            add(smoke, radial * (.25 + u * f) + Vertex{age * .58, 0, height}, 1.4 + 3.5 * u,
                a + .33 * age, .81 * std::sin(u * 3.14159265) * fade, color);
        }
    }

    void emit(double now, Target target) {
        if (active.size() == 64)
            active.erase(active.begin());
        active.push_back({target, now, ++sequence});
    }

  public:
    void flashbang(double now, Vertex point) { emit(now, {point, Flash}); }
    void smokeGrenade(double now, Vertex point) { emit(now, {point, Smoke}); }
    void load(const std::filesystem::path &root, const Mission &m) {
        active.clear();
        sequence = 0;
        targets.fill({});
        std::array<bool, 256> seen{};
        for (const auto &o : m.objects) {
            if (o.type != 6088 || o.waypoint <= 0 || o.waypoint >= 256)
                continue;
            targets[o.waypoint] = seen[o.waypoint] ? Target{} : identify(o);
            seen[o.waypoint] = true;
        }
        // WAC ammunition can use unlabelled targets, including every marker in BH15.
        if (std::none_of(seen.begin(), seen.end(), [](bool present) { return present; }))
            return;
        dirt.load(root, "dirtpuf.tga");
        splash.load(root, "splash.tga");
        smoke.load(root, "smokepuf.tga");
        flame.load(root, "cflamet4.tga");
        glow.load(root, "spark1.tga");
    }
    void step(double now, const std::vector<int> &requests, Impact &impact) {
        active.erase(
            std::remove_if(active.begin(), active.end(),
                           [&](auto &e) { return now - e.start >= lifetime(e.source.kind); }),
            active.end());
        for (int id : requests) {
            if (id <= 0 || id >= 256 || targets[id].kind == None)
                continue;
            auto target = targets[id];
            if (target.kind == Fuel)
                impact.blast(now, target.at, true);
            emit(now, target);
        }
    }
    size_t size() const { return active.size(); }
    void draw(const Raster &r, double now) const {
        std::vector<Puff> puffs;
        for (const auto &e : active) {
            double t = now - e.start;
            if (t >= 0 && t < lifetime(e.source.kind))
                sample(e, r, t, puffs);
        }
        if (puffs.empty())
            return;
        std::stable_sort(puffs.begin(), puffs.end(),
                         [](auto &a, auto &b) { return a.camera.z > b.camera.z; });
        if (r.pending && r.pending->onDevice()) {
            for (const auto &p : puffs)
                p.sprite->draw(r, p.camera, p.size, p.angle, p.alpha, p.color, p.additive, .3);
            return;
        }
        RenderPool::instance().split(r.h, 32, [&](int first, int last) {
            Raster strip = r;
            strip.horizon -= first;
            strip.h = last - first;
            strip.pixels += first * r.w;
            strip.depth += first * r.w;
            for (const auto &p : puffs)
                p.sprite->draw(strip, p.camera, p.size, p.angle, p.alpha, p.color, p.additive, .3);
        });
    }
};
} // namespace bhd
