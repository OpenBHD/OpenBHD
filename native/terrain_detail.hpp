#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace bhd {
// Derive fine relief from the TRN's own monochrome detail image. This is a
// lighting approximation, separate from the height field and mission decals.
class TerrainDetail {
    struct Level {
        int width;
        std::vector<float> relief;
        float sample(double u, double v) const {
            double x = u * width - .5, y = v * width - .5;
            int i = int(std::floor(x)), j = int(std::floor(y)), mask = width - 1;
            float fx = float(x - i), fy = float(y - j);
            auto row = [&](int k) {
                auto p = relief.data() + (k & mask) * width;
                return p[i & mask] + fx * (p[(i + 1) & mask] - p[i & mask]);
            };
            float a = row(j);
            return a + fy * (row(j + 1) - a);
        }
    };
    std::vector<Level> levels;
    float filtered(double u, double v, double footprint) const {
        double texels = footprint * levels.front().width;
        size_t level = 0;
        while (texels > 2 && level + 1 < levels.size()) {
            texels *= .5;
            ++level;
        }
        float a = levels[level].sample(u, v);
        if (texels <= 1 || level + 1 == levels.size())
            return a;
        return a + float(texels - 1) * (levels[level + 1].sample(u, v) - a);
    }

    void pyramid(Level combined) {
        int width = combined.width;
        levels.push_back(std::move(combined));
        while (width > 1) {
            const auto &prev = levels.back().relief;
            int w = width / 2;
            Level next{w, std::vector<float>(std::size_t(w) * w)};
            for (int j = 0; j < w; ++j)
                for (int i = 0; i < w; ++i) {
                    auto p = prev.data() + 2 * (j * width + i);
                    next.relief[j * w + i] = .25f * (p[0] + p[1] + p[width] + p[width + 1]);
                }
            levels.push_back(std::move(next));
            width = w;
        }
        levels.back().relief[0] = 0;
    }

  public:
    void build(const std::vector<uint8_t> &image, int width, double mean) {
        levels.clear();
        if (width < 2 || width > 2048 || (width & (width - 1)) ||
            image.size() != size_t(width * width))
            return;
        double variance = 0;
        for (auto v : image)
            variance += (v - mean) * (v - mean);
        double sigma = std::max(8., std::sqrt(variance / image.size()));
        Level level{width, std::vector<float>(image.size())};
        auto at = [&](int i, int j) {
            return int(image[(j & (width - 1)) * width + (i & (width - 1))]);
        };
        for (int y = 0; y < width; ++y)
            for (int x = 0; x < width; ++x) {
                // Central differences along the same northwest light axis as
                // the coarse slope shading. Limit the response of isolated pits.
                double slope = (at(x + 1, y) + at(x, y + 1) - at(x - 1, y) - at(x, y - 1)) * .5;
                auto grain = (at(x, y) - mean) * .084 + slope * .072;
                level.relief[y * width + x] = float(std::clamp(grain / sigma, -.32, .32));
            }
        // Bake a wider repeat once, instead of three filtered samples per
        // pixel. Integer rotations on the torus keep the wrapping seamless.
        int size = std::min(2 * width, 1024);
        Level combined{size, std::vector<float>(std::size_t(size) * size)};
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i) {
                double u = (i + .5) / size, v = (j + .5) / size;
                auto relief = level.sample(2 * u, 2 * v);
                relief += .53f * level.sample(3 * u - 2 * v, 2 * u + 3 * v);
                relief += .48f * level.sample(v, -u);
                combined.relief[j * size + i] = relief;
            }
        pyramid(std::move(combined));
    }

    // The classic detail texture is a neutral-grey multiplier. Build
    // mip levels from its own texels without the enhanced slope layers.
    void buildClassic(const std::vector<uint8_t> &image, int width, double mean) {
        levels.clear();
        if (width < 2 || width > 2048 || (width & (width - 1)) ||
            image.size() != size_t(width * width))
            return;
        Level base{width, std::vector<float>(image.size())};
        for (size_t i = 0; i < image.size(); ++i)
            base.relief[i] = float((image[i] - mean) / 128.);
        pyramid(std::move(base));
    }
    double contrast(double u, double v, double footprint) const {
        return empty() ? 0 : filtered(u, v, footprint);
    }
    const auto &mips() const { return levels; }
    bool empty() const { return levels.empty(); }
    uint32_t shade(uint32_t base, double x, double y, double footprint, double distance) const {
        if (empty() || distance >= 90)
            return base;
        double relief = filtered(x / 24., -y / 24., footprint / 24.);
        double fade = std::min(1., (90. - distance) / 60.);
        double gain = 1. + std::clamp(relief * 1.18, -.40, .40) * fade;
        auto channel = [&](int shift) {
            return uint32_t(std::min(255., ((base >> shift) & 255) * gain + .5)) << shift;
        };
        return channel(16) | channel(8) | channel(0);
    }
};
} // namespace bhd
