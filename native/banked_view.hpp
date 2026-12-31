#pragma once
#include "parallel.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace bhd {
// The terrain renderer walks vertical columns. Render enough columns and rows
// for the rotated frustum, then resolve both colour and depth about the sight
// axis before drawing the arms or HUD. A magnified lens uses the same bank.
struct BankedView {
    std::vector<uint32_t> color;
    std::vector<float> depth;

    template <class Draw, class Roll = std::nullptr_t>
    auto render(int w, int h, double focal, uint32_t *dst, float *z, double angle, Draw draw,
                Roll roll = nullptr) {
        if (std::abs(angle) < 1.e-6)
            return draw(w, h, focal, dst, z);
        double c = std::cos(angle), s = std::sin(angle);
        int width = int(std::ceil(w * std::abs(c) + h * std::abs(s))) + 2;
        int height = int(std::ceil(w * std::abs(s) + h * std::abs(c))) + 2;
        color.resize(size_t(width) * height);
        depth.assign(color.size(), 0);
        auto result = draw(width, height, focal, color.data(), depth.data());
        if constexpr (!std::is_same_v<Roll, std::nullptr_t>)
            roll(result, dst, z, w, h, angle);
        else {
            auto mix = [](uint32_t a, uint32_t b, unsigned f) {
                auto blend = [&](unsigned mask) {
                    return (((a & mask) * (256 - f) + (b & mask) * f) >> 8) & mask;
                };
                return blend(0xff00ff) | blend(0xff00);
            };
            RenderPool::instance().split(h, 16, [&](int first, int last) {
                for (int y = first; y < last; ++y) {
                    double dx = .5 * (1 - w), dy = y + .5 * (1 - h);
                    double u = (width - 1) * .5 + dx * c + dy * s;
                    double v = (height - 1) * .5 - dx * s + dy * c;
                    for (int x = 0; x < w; ++x, u += c, v -= s) {
                        int i = int(u), j = int(v);
                        size_t a = size_t(j) * width + i, b = a + width;
                        unsigned fx = unsigned((u - i) * 256), fy = unsigned((v - j) * 256);
                        size_t n = size_t(y) * w + x;
                        dst[n] =
                            mix(mix(color[a], color[a + 1], fx), mix(color[b], color[b + 1], fx), fy);
                        z[n] = depth[(fy >= 128 ? b : a) + (fx >= 128)];
                    }
                }
            });
        }
        result.horizon -= (height - h) * .5;
        result.w = result.rightBound = w;
        result.h = h;
        result.pixels = dst;
        result.depth = z;
        return result;
    }
};
} // namespace bhd
