#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace bhd {
// Paired retail BH08 captures at 1024 by 768 show a tighter world
// projection with the weapon and HUD at their original scale.
struct NightVision {
    static constexpr double magnification = 1.764;
    static uint32_t phosphor(unsigned intensity, bool sky) {
        // Curve fitted to static walls and cloud layers. Flames and lamps
        // saturate the green channel first, then bloom toward white.
        double x = intensity;
        double green = sky ? 55. + 1.716 * x : 57. + 211. * x / (16. + x);
        double hot = std::clamp((x - 65.) / 120., 0., 1.);
        double spill = std::max(0., (green - 55.) * .225);
        unsigned g = unsigned(std::min(255., green + hot * 30. + .5));
        unsigned rb =
            unsigned(std::min(255., spill + (255. - spill) * hot * hot * (3. - 2. * hot) + .5));
        return rb * 0x10001 + (g << 8);
    }
    std::vector<uint8_t> sky;
    // Downsample the visible highlights after the depth test. The glow
    // spreads in screen space inside the intensifier, before the HUD.
    std::vector<float> glow, temp;
    int width = 0, height = 0, step = 0, cols = 0, rows = 0;
    void remember(const std::vector<float> &depth, int w, int h) {
        width = w;
        height = h;
        step = std::max(2, h / 80);
        cols = (w + step - 1) / step + 2;
        rows = (h + step - 1) / step + 2;
        glow.assign(std::size_t(cols) * rows, 0.f);
        temp.assign(glow.size(), 0.f);
        sky.resize(depth.size());
        for (size_t i = 0; i < depth.size(); ++i)
            sky[i] = depth[i] == 0;
    }
    void spread(uint32_t *pixels) {
        auto blur = [](const float *src, int i, int stride) {
            return (src[i - stride] + 2 * src[i] + src[i + stride]) * .25f;
        };
        for (int pass = 0; pass < 3; ++pass) {
            for (int y = 1; y < rows - 1; ++y)
                for (int i = y * cols + 1; i < (y + 1) * cols - 1; ++i)
                    temp[i] = blur(glow.data(), i, 1);
            for (int y = 1; y < rows - 1; ++y)
                for (int i = y * cols + 1; i < (y + 1) * cols - 1; ++i)
                    glow[i] = blur(temp.data(), i, cols);
        }
        float scale = 6.f / (step * step);
        for (int y = 0; y < height; ++y) {
            int row = (y + step / 2) / step;
            float fy = float((y + step / 2) % step) / step;
            auto at = [&](int x) {
                int i = row * cols + x;
                return scale * (glow[i] + fy * (glow[i + cols] - glow[i]));
            };
            float b = at(0);
            for (int col = 0; col < cols - 1; ++col) {
                float a = b;
                b = at(col + 1);
                if (a < .5f && b < .5f)
                    continue;
                int start = col * step - step / 2;
                for (int x = std::max(start, 0); x < std::min(width, start + step); ++x) {
                    auto &c = pixels[y * width + x];
                    unsigned light = unsigned(a + (b - a) * (x - start) / step + .5f);
                    unsigned g = std::min(255u, ((c >> 8) & 255) + light);
                    unsigned rb =
                        std::min(255u, (c & 255) + light / 5 + (light > 120 ? light - 120 : 0));
                    c = (g << 8) | std::min(g, rb) * 0x10001;
                }
            }
        }
    }
    void finish(uint32_t *pixels, const std::vector<float> &depth) {
        static const auto table = [] {
            std::array<std::array<uint32_t, 256>, 2> colors{};
            for (unsigned i = 0; i < 256; ++i) {
                colors[0][i] = phosphor(i, false);
                colors[1][i] = phosphor(i, true);
            }
            return colors;
        }();
        bool bright = false;
        for (size_t i = 0; i < sky.size(); ++i) {
            unsigned rgb = pixels[i];
            unsigned luma = 54 * ((rgb >> 16) & 255) + 183 * ((rgb >> 8) & 255) + 19 * (rgb & 255);
            unsigned value = (luma + 128) >> 8;
            if (value > 90) {
                bright = true;
                glow[(1 + i / width / step) * cols + 1 + i % width / step] += value - 90;
            }
            pixels[i] = table[sky[i] && depth[i] == 0][value];
        }
        if (bright)
            spread(pixels);
    }
};
} // namespace bhd
