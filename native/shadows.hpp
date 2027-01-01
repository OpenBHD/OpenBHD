#pragma once
#include "terrain.hpp"
#include "raster.hpp"
#include "parallel.hpp"
#include "sky.hpp"

namespace bhd {
// Orthographic light projection, snapped to the world texel grid.
// Positive height moves the silhouette away from the light.
class Shadows {
    static constexpr int side = 768, scale = 12;
    static constexpr double bias = 2048;
    std::vector<float> heights;
    double x = 0, y = 0, sx = 0, sy = 0, opacity = 0;
    Vertex project(Vertex p) const {
        return {(p.x + sx * p.z) * scale - x, (p.y + sy * p.z) * scale - y, bias + p.z};
    }

  public:
    // The shadow projection offsets are the negative horizontal components
    // of the sun vector at unit elevation. A flat surface stays at its
    // calibrated exposure. Nearby slopes reduce skylight in depressions.
    double terrainShade(const Terrain &t, double x, double y, double z) const {
        if (!t.hasHeight)
            return .055;
        double e = t.height(x + 1, y), w = t.height(x - 1, y);
        double n = t.height(x, y + 1), s = t.height(x, y - 1);
        double dx = .5 * (e - w), dy = .5 * (n - s);
        double cosine = (1 + sx * dx + sy * dy) / std::sqrt(1 + dx * dx + dy * dy);
        double shelter = std::clamp((e + w + n + s - 4 * z) * .10, 0., .14);
        return std::clamp(.055 + shelter + opacity * (1 - std::max(0., cosine)), 0., .58);
    }

    void build(const World &world, Vertex eye, const WacRuntime::Weather &weather, bool evening) {
        double sun = (weather.sun[0] + weather.sun[1] + weather.sun[2]) / 3;
        if (weather.sunIntensity >= 0)
            sun *= weather.sunIntensity * .01;
        opacity = std::clamp(sun / 260., 0., .46);
        sx = evening ? 1.12 : -.65;
        sy = .42;
        if (opacity < .02)
            return;
        x = std::floor((eye.x + sx * eye.z) * scale) - side / 2;
        y = std::floor((eye.y + sy * eye.z) * scale) - side / 2;
        heights.assign(side * side, 0);
        // Depth only. Disjoint strips preserve triangle order and alpha-tested holes.
        RenderPool::instance().split(side, 96, [&](int first, int last) {
            Raster light{side, side, 1, 0, nullptr, heights.data(), {}, {}, {}};
            light.leftBound = first;
            light.rightBound = last;
            for (const auto &obj : world.objects) {
                if (!obj.visible)
                    continue;
                auto center = project(obj.position);
                double extent = (obj.visual ? obj.visualRadius : obj.radius) * scale * 1.6;
                if (center.x < first - extent || center.y < -extent || center.x > last + extent ||
                    center.y > side + extent)
                    continue;
                for (const auto &tri : *(obj.visual ? obj.visual : obj.mesh)) {
                    auto vertex = [&](Vertex v) { return project(obj.point(v, tri)); };
                    light.fill(vertex(tri.a), vertex(tri.b), vertex(tri.c), tri, tri.uv[0], tri.uv[1],
                               tri.uv[2]);
                }
            }
        });
    }
    double shade(Vertex point, bool enhanced = false) const {
        if (opacity < .02)
            return 0;
        auto p = project(point);
        double edge = std::min({p.x, p.y, side - 1 - p.x, side - 1 - p.y});
        if (edge <= 0)
            return 0;
        int i = int(p.x), j = int(p.y);
        if (enhanced) {
            // Bilinear interpolation between four overlapping 2x2 PCF
            // kernels. Boundaries fade before the extra texel is needed.
            if (edge <= 1)
                return 0;
            double u = p.x - i + .5, v = p.y - j + .5;
            if (u >= 1) {
                ++i;
                --u;
            }
            if (v >= 1) {
                ++j;
                --v;
            }
            auto row = [&](int k) {
                const float *z = heights.data() + k * side + i;
                double cutoff = p.z + .055;
                return (z[-1] > cutoff ? 1 - u : 0.) + (z[0] > cutoff ? 1. : 0.) +
                       (z[1] > cutoff ? u : 0.);
            };
            double covered = (1 - v) * row(j - 1) + row(j) + v * row(j + 1);
            return opacity * std::min(1., (edge - 1) / 48.) * covered * .25;
        }
        auto row = [&](int k) {
            auto z = heights.data() + k * side + i;
            return (z[0] > p.z + .055 ? 1 - (p.x - i) : 0) + (z[1] > p.z + .055 ? p.x - i : 0);
        };
        return opacity * std::min(1., edge / 48.) *
               ((1 - (p.y - j)) * row(j) + (p.y - j) * row(j + 1));
    }
};
} // namespace bhd
