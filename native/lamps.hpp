#pragma once
#include "raster.hpp"
#include "parallel.hpp"

namespace bhd {
class Lamps {
    struct Light {
        Vertex center;
        double width, height, reach;
        uint32_t rgb;
        Vertex axis{};
    };
    std::vector<Light> sources;

    static void drawLight(Raster &r, const Light &light, double power, int first, int last) {
        const auto p = r.camera(light.center);
        const double radius = light.reach;
        const bool flood = dot(light.axis, light.axis) > .5;
        const auto axis = r.direction(light.axis);
        if (p.z <= -radius || p.z >= 250 || light.center.z < r.clipHeight)
            return;
        if (r.lighting)
            power *= 1 - std::clamp(p.z * r.lighting->density, 0., 1.);
        if (power <= 0)
            return;
        // Bound the pool by projecting its enclosing box, including lamps just off screen.
        const double nearScale = r.focal / std::max(.035, p.z - radius);
        const double farScale = r.focal / (p.z + radius);
        auto bound = [&](double origin, double v, int limit) {
            return int(std::clamp(origin + v * (v < 0 ? nearScale : farScale), 0., double(limit)));
        };
        int x0 = bound(.5 * r.w, p.x - radius, r.w);
        int x1 = r.w - bound(.5 * r.w, -p.x - radius, r.w);
        int y0 = bound(r.horizon, p.y - light.height, r.h);
        int y1 = r.h - bound(r.h - r.horizon, -p.y - radius, r.h);
        if (x0 >= x1 || y0 >= y1)
            return;

        y0 = std::max(first, y0);
        y1 = std::min(last, y1);
        const bool inFront = p.z > .035;
        const auto center = inFront ? r.project(p) : Vertex{};
        const double front = p.z - light.width - .08;
        const double blocker = front > 0 ? 1 / front : INFINITY;
        if (inFront && center.x >= 0 && center.x < r.w && center.y >= 0 && center.y < r.h &&
            r.depth[int(center.y) * r.w + int(center.x)] > blocker)
            return;
        const double glowRadius =
            inFront ? std::max(2., r.focal * light.width * (flood ? 3 : 8) / p.z) : 0;
        const double invRadius2 = 1 / (radius * radius);
        const double minDepth = 1 / (p.z + radius);
        for (int y = y0; y < y1; ++y) {
            const double row = (y - r.horizon) / r.focal;
            for (int x = x0; x < x1; ++x) {
                const int n = y * r.w + x;
                const double depth = r.depth[n];
                if (!(depth >= minDepth))
                    continue;
                const double z = 1 / depth;
                const double dy = row * z - p.y;
                if (dy < -light.height)
                    continue;
                const double dz = z - p.z, dx = (x - .5 * r.w) * z / r.focal - p.x;
                const double d2 = dx * dx + dz * dz;
                const double falloff = 1 - (d2 + dy * dy) * invRadius2;
                if (falloff <= 0)
                    continue;
                // The lamp glass occupies a short cylinder. Keep the support dark above it.
                const bool glass = d2 <= light.width * light.width && dy <= light.height;
                double pool = power * falloff * falloff;
                bool luminous = glass;
                if (flood) {
                    // Gate the tripod beam in camera space. The diffuse
                    // centre follows the lamp housing, including on slopes.
                    double axial = dot({dx, dy, dz}, axis);
                    double distance2 = d2 + dy * dy;
                    double radial2 = std::max(0., distance2 - axial * axial);
                    luminous = std::abs(axial) < .12 && radial2 < .1024;
                    double cone = std::clamp(
                        (axial / std::sqrt(std::max(.001, distance2)) - .54) / .4, 0., 1.);
                    pool *= 1.25 * cone * cone * (3. - 2. * cone);
                    if (!luminous && pool <= 0)
                        continue;
                }
                const uint32_t c = r.pixels[n];
                auto channel = [&](int shift) {
                    const double base = (c >> shift) & 255;
                    const double tint = ((light.rgb >> shift) & 255) / 255.;
                    double added = luminous ? (flood ? 120. : 200.) * power
                                   : flood  ? (65. + .48 * base) * pool
                                            : (14 + 1.8 * base) * pool;
                    return uint32_t(std::min(255., base + tint * added + .5)) << shift;
                };
                r.pixels[n] = channel(16) | channel(8) | channel(0);
            }
        }
        if (!inFront)
            return;
        // A small halo extends into the sky, where the depth buffer is empty.
        int left = int(std::max(0., center.x - glowRadius));
        int right = int(std::min(r.w - 1., center.x + glowRadius));
        int top = int(std::max(double(first), center.y - glowRadius));
        int bottom = int(std::min(last - 1., center.y + glowRadius));
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x) {
                int n = y * r.w + x;
                double dx = x - center.x, dy = y - center.y;
                double f = 1 - (dx * dx + dy * dy) / (glowRadius * glowRadius);
                if (f <= 0 || r.depth[n] > blocker)
                    continue;
                uint32_t c = r.pixels[n];
                auto channel = [&](int shift) {
                    double added = ((light.rgb >> shift) & 255) * (.11 * power * f * f * f);
                    return uint32_t(std::min(255., ((c >> shift) & 255) + added + .5)) << shift;
                };
                r.pixels[n] = channel(16) | channel(8) | channel(0);
            }
    }

  public:
    void load(const World &world) {
        sources.clear();
        // Retail GPM chunk 0x100, 108-byte record: BGR at +64, local
        // position at +72, radius at +88. Glass size and falloff are estimates.
        // MED 1436 (lpost01) explicitly has no light and lacks this record.
        for (const auto &o : world.objects) {
            if (!o.visible)
                continue;
            if (o.type == 2107) // cinmap.3di tripod, axis estimated from reflector
                sources.push_back({o.point({.919, 2.8914, -.7397}), .43, .39, 10., 0xffffff,
                                   unitNormal(o.direction({-.85, -.50, -.15}))});
            if (o.type == 2116) // lpost02.3di
                sources.push_back({o.point({-1.9037, 5.0626, .0012}), .38, .13, 10., 0xf6f1e7});
            if (o.type == 6323) // oplit01.3di
                sources.push_back({o.point({.00785, 3.4351, -.42355}), .11, .19, 10., 0xf6f1e7});
        }
    }
    size_t size() const { return sources.size(); }
    void draw(Raster &r, bool groupZeroOn = true) const {
        // BH00, BH04 and BH08 switch the default lights together. BMS
        // actor group (+72) is separate from the light group in action 38.
        if (!groupZeroOn)
            return;
        double power = 1;
        if (r.lighting) {
            auto g = r.lighting->gain;
            power = std::clamp(2.25 - (g[0] + g[1] + g[2]), 0., 1.);
        }
        if (r.pending && r.pending->onDevice()) {
            for (const auto &light : sources) {
                auto p = r.camera(light.center);
                if (p.z <= -light.reach || p.z >= 250 || light.center.z < r.clipHeight) continue;
                auto attenuated = power;
                if (r.lighting) attenuated *= 1 - std::clamp(p.z * r.lighting->density, 0., 1.);
                if (attenuated > 0)
                    r.pending->light(r, p, light.reach, attenuated, light.width, light.height,
                                     light.rgb, r.direction(light.axis));
            }
            return;
        }
        if (power > 0 && !sources.empty())
            RenderPool::instance().split(r.h, 24, [&](int first, int last) {
                for (const auto &light : sources)
                    drawLight(r, light, power, first, last);
            });
    }
};
} // namespace bhd
