#pragma once
#include "raster.hpp"

namespace bhd {
// Each eight-column strip records a conservative range of mirror rows that
// the water shader can sample, including both neighbours of each bilinear tap.
class ReflectionCoverage {
    static constexpr int strip = 8;
    std::vector<std::pair<int, int>> rows;
    int width = 0, height = 0;

  public:
    void build(int w, int h, const std::vector<WaterPixel> &field) {
        width = w;
        height = h;
        if (w <= 0 || h <= 0) return;
        rows.assign(1 + (w - 1) / strip, {h, -1});
        for (const auto &p : field) {
            if (!(p.z > 0) || !std::isfinite(p.x) || !std::isfinite(p.y)) continue;
            int x = int(std::clamp(p.x, 0.f, float(w - 1)));
            int y = int(std::clamp(p.y, 0.f, float(h - 1)));
            for (int i = x / strip; i <= std::min(w - 1, x + 1) / strip; ++i) {
                rows[i].first = std::min(rows[i].first, y);
                rows[i].second = std::max(rows[i].second, y + 1);
            }
        }
    }

    bool visible(const Raster &r, Vertex center, double radius) const {
        if (width != r.w || height != r.h || width <= 0 || height <= 0 ||
            !(center.z > radius + .1)) return true;
        // Bound projection of the whole sphere at its closest depth.
        // Include two pixels for raster rounding and subpixel centres.
        double sx = center.x / center.z, sy = center.y / center.z;
        double k = r.focal * radius / (center.z - radius);
        double x = width * .5 + sx * r.focal, y = r.horizon + sy * r.focal;
        double rx = 2 + k * (1 + std::abs(sx)), ry = 2 + k * (1 + std::abs(sy));
        if (!std::isfinite(x + y + rx + ry)) return true;
        int first = int(std::clamp(x - rx, 0., width - 1.)) / strip;
        int last = int(std::clamp(x + rx, 0., width - 1.)) / strip;
        for (int i = first; i <= last; ++i)
            if (rows[i].second >= 0 && rows[i].first <= y + ry && rows[i].second >= y - ry)
                return true;
        return false;
    }
};
} // namespace bhd
