#pragma once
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
    std::vector<uint32_t> scratch;
    double x = 0, y = 0, sx = 0, sy = 0, opacity = 0;
    Vertex project(Vertex p) const {
        return {(p.x + sx * p.z) * scale - x, (p.y + sy * p.z) * scale - y, bias + p.z};
    }

  public:
    void build(const World &world, Vertex eye, const WacRuntime::Weather &weather, bool evening) {
        double sun = (weather.sun[0] + weather.sun[1] + weather.sun[2]) / 3;
        if (weather.sunIntensity >= 0)
            sun *= weather.sunIntensity * .01;
        opacity = std::clamp(sun / 260., 0., .46);
        if (opacity < .02)
            return;
        sx = evening ? 1.12 : -.65;
        sy = .42;
        x = std::floor((eye.x + sx * eye.z) * scale) - side / 2;
        y = std::floor((eye.y + sy * eye.z) * scale) - side / 2;
        heights.assign(side * side, 0);
        scratch.resize(side * side);
        Raster light{side, side, 1, 0, scratch.data(), heights.data(), {}, {}, {}};
        for (const auto &obj : world.objects) {
            if (!obj.visible)
                continue;
            auto center = project(obj.position);
            double extent = (obj.visual ? obj.visualRadius : obj.radius) * scale * 1.6;
            if (center.x < -extent || center.y < -extent || center.x > side + extent ||
                center.y > side + extent)
                continue;
            for (const auto &tri : *(obj.visual ? obj.visual : obj.mesh)) {
                auto vertex = [&](Vertex v) { return project(obj.point(v, tri)); };
                light.fill(vertex(tri.a), vertex(tri.b), vertex(tri.c), tri, tri.uv[0], tri.uv[1],
                           tri.uv[2]);
            }
        }
    }
    double shade(Vertex point) const {
        if (opacity < .02)
            return 0;
        auto p = project(point);
        double edge = std::min({p.x, p.y, side - 1 - p.x, side - 1 - p.y});
        if (edge <= 0)
            return 0;
        int i = int(p.x), j = int(p.y);
        auto row = [&](int k) {
            auto z = heights.data() + k * side + i;
            return (z[0] > p.z + .055 ? 1 - (p.x - i) : 0) + (z[1] > p.z + .055 ? p.x - i : 0);
        };
        return opacity * std::min(1., edge / 48.) *
               ((1 - (p.y - j)) * row(j) + (p.y - j) * row(j + 1));
    }
};
} // namespace bhd
