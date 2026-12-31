#pragma once
#include "impact.hpp"
#include "lifecycle.hpp"
#include "parallel.hpp"

namespace bhd {
// Persistent bonfires in the four MED barrel models. The separate FX
// markers can be script-triggered and are not permanent fire sources.
class Fires {
    struct Barrel {
        int id;
        Vertex at;
        bool large;
        double radius;
        uint32_t color;
    };
    std::vector<Barrel> barrels;
    Impact::Sprite flame, core, smoke;

    // Add the GPM point light only to visible surfaces inside its sphere.
    // Reconstruct a surface from reciprocal depth so the road stays lit as
    // the camera turns, without illuminating the sky or foreground walls.
    static void pool(const Raster &r, Vertex center, const Barrel &b, double power) {
        double radius = b.radius;
        double near = std::max(.035, center.z - radius);
        auto edge = [&](double origin, double x, int limit) {
            double z = x < 0 ? near : center.z + radius;
            return int(std::clamp(origin + r.focal * x / z, 0., double(limit)));
        };
        int left = edge(r.w * .5, center.x - radius, r.w);
        int right = r.w - edge(r.w * .5, -center.x - radius, r.w);
        int top = edge(r.horizon, center.y - radius, r.h);
        int bottom = r.h - edge(r.h - r.horizon, -center.y - radius, r.h);
        double inv = 1. / (radius * radius);
        for (int y = top; y < bottom; ++y) {
            double row = (y - r.horizon) / r.focal;
            for (int x = left; x < right; ++x) {
                int n = y * r.w + x;
                if (r.depth[n] <= 0)
                    continue;
                double z = 1. / r.depth[n];
                double dx = (x - .5 * r.w) * z / r.focal - center.x;
                double dy = row * z - center.y, dz = z - center.z;
                double weight = 1. - (dx * dx + dy * dy + dz * dz) * inv;
                if (weight <= 0)
                    continue;
                weight *= weight;
                weight *= weight * power;
                auto channel = [&](unsigned shift) {
                    unsigned base = (r.pixels[n] >> shift) & 255;
                    double tint = double((b.color >> shift) & 255) / 255.;
                    return unsigned(std::min(255., base + (1.2 * base + 12.) * weight * tint))
                           << shift;
                };
                r.pixels[n] = channel(16) | channel(8) | channel(0);
            }
        }
    }

  public:
    void load(const std::filesystem::path &root, const Mission &m) {
        barrels.clear();
        for (const auto &o : m.objects) {
            if (o.type != 1555 && o.type != 1559 && o.type != 1560 && o.type != 1562)
                continue;
            // firebrl1..4.3di, GPM chunk 0x100 +64 BGR, +88 outer radius.
            bool large = o.type == 1555 || o.type == 1562;
            barrels.push_back({o.id,
                               {o.x, o.y, o.z},
                               large,
                               o.type == 1562 ? 6.7848 : 4.9344,
                               large            ? 0xfc9b43u
                               : o.type == 1559 ? 0xea7204u
                                                : 0xfb8922u});
        }
        if (barrels.empty())
            return;
        flame.load(root, "cflamet4.tga");
        core.load(root, "cflametm.tga");
        smoke.load(root, "smokepuf.tga");
    }
    size_t size() const { return barrels.size(); }

    void draw(const Raster &r, double elapsed, const Lifecycle &life) const {
        if (barrels.empty())
            return;
        if (r.pending && r.pending->onDevice()) {
            drawRows(r, r.h, elapsed, life);
            return;
        }
        RenderPool::instance().split(r.h, 32, [&](int first, int last) {
            // Shift the projection along with the row bases. The scope and
            // main pass use identical world positions and particle ages.
            Raster strip = r;
            strip.horizon -= first;
            strip.h = last - first;
            strip.pixels += first * r.w;
            strip.depth += first * r.w;
            drawRows(strip, r.h, elapsed, life);
        });
    }

  private:
    void drawRows(const Raster &r, int height, double elapsed, const Lifecycle &life) const {
        // The busiest retail mission (BH18) has 14 barrels. Keep a hard
        // limit for custom maps and fade distant sources into scene fog.
        unsigned visible = 0;
        for (const auto &b : barrels) {
            auto p = r.camera(b.at);
            if (p.z < .15 || p.z > 180 || b.at.z < r.clipHeight ||
                std::abs(p.x) > p.z * r.w * .5 / r.focal + b.radius || !life.alive(b.id))
                continue;
            double alpha = std::clamp((180. - p.z) / 50., 0., 1.);
            if (r.lighting)
                alpha *= std::clamp(1. - p.z * r.lighting->density, 0., 1.);
            if (!alpha)
                continue;
            if (++visible > 16)
                break;
            double time = elapsed + b.id * .731;
            double flicker = 1 + .10 * std::sin(17 * time) + .06 * std::sin(29 * time);
            // The light is above the open rim, at local height 1.709 m.
            auto center = p - Vertex{0, 1.709, 0};
            if (r.pending && r.pending->onDevice())
                r.pending->light(r, center, b.radius, flicker * alpha, 0, 0, b.color, {});
            else
                pool(r, center, b, flicker * alpha);
            double scale = b.large ? 1. : .63;
            auto particle = [&](const Impact::Sprite &tex, Vertex v, double size, double angle,
                                double opacity, bool additive) {
                // Limit work for point-blank views and high zoom.
                double projected = size * r.focal / p.z;
                if (projected > height * .85)
                    size *= height * .85 / projected;
                tex.draw(r, v, size, angle, opacity * alpha, additive ? 0xffffff : 0x48413d,
                         additive, .16);
            };
            // The barrel is 1.315 m tall. Lean each rising tongue separately
            // and fade at both ends of its cycle to avoid a visible restart.
            auto base = p - Vertex{0, 1.34, 0};
            for (int i = 0; i < 2; ++i) {
                double cycle = time * .48 + i * .5;
                double age = cycle - std::floor(cycle);
                auto at = base + Vertex{.45 * age + .1 * std::sin(4 * time + i),
                                        -scale * (.44 + 2.35 * age), .14};
                particle(smoke, at, scale * (1.45 + 1.55 * age), .45 * time + i,
                         .28 * std::sin(age * 3.141592654), false);
            }
            for (int i = 0; i < 3; ++i) {
                double cycle = time * (1.6 + .19 * i) + i / 3.;
                double age = cycle - std::floor(cycle);
                auto at = base + Vertex{scale * (.21 * (i - 1) + age * .12 * std::sin(9 * time)),
                                        scale * (.16 - .63 * age), -.05};
                particle(flame, at, scale * (1.72 - .4 * age), .23 * std::sin(6 * time + i),
                         1.25 * std::sin(age * 3.141592654), true);
            }
            particle(core, base - Vertex{0, 0, .22}, 2.25 * scale * flicker,
                     .07 * std::sin(time * 9), 1.85 * flicker, true);
        }
    }
};
} // namespace bhd
