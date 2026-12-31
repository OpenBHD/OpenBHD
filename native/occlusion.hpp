#pragma once
#include <system_error>
#include "parallel.hpp"
#include "raster.hpp"

namespace bhd {
// Screen-space contact shading of the world pass. The depth buffer contains
// reciprocal forward metres, zero for sky. Leave it untouched for water.
inline void ambientOcclusion(const Raster &r) {
    if (!r.depth || !r.pixels || r.w < 4 || r.h < 4 || !(r.focal > 0))
        return;
    const int step = std::clamp((r.h + 329) / 330, 2, 5);
    const int w = (r.w + step - 1) / step, h = (r.h + step - 1) / step;
    const float focal = float(r.focal), pixel = 1.f / focal;
    struct Tap {
        float q, amount;
    };
    thread_local std::vector<Tap> storage;
    storage.resize(size_t(w) * h);
    // Capture the caller's buffer explicitly. Each worker owns disjoint rows.
    auto tiles = storage.data();
    constexpr float minDepth = 1.f / 72.f;
    struct Offset {
        float x, y;
    };
    // Opposing taps at four radii. Alternate the rotation between cells to
    // avoid aligned bands without temporal jitter on a stationary camera.
    static constexpr Offset spiral[] = {{.16f, .09f}, {-.12f, .36f}, {-.61f, .15f}, {-.52f, -.76f}};
    auto &pool = RenderPool::instance();
    pool.split(h, 8, [&](int first, int last) {
        for (int j = first; j < last; ++j) {
            int y = j * step;
            float ry = (float(y) - float(r.horizon)) * pixel;
            for (int i = 0; i < w; ++i) {
                int x = i * step;
                auto src = r.depth + y * r.w + x;
                float q = *src;
                auto &out = tiles[j * w + i];
                out = {q, 0};
                if (!(q > minDepth && q < 16))
                    continue;
                float rx = (x - r.w * .5f) * pixel;
                // A planar surface has an affine inverse depth. Use the
                // nearer derivative at silhouettes, never a chord through sky.
                auto gradient = [&](int pos, int limit, int stride) {
                    float a = pos > 0 ? q - src[-stride] : q;
                    float b = pos + 1 < limit ? src[stride] - q : q;
                    float slope = std::abs(a) < std::abs(b) ? a : b;
                    return std::abs(slope) < q * .15f ? slope : 0.f;
                };
                float gx = gradient(x, r.w, 1), gy = gradient(y, r.h, r.w);
                float nz = focal * (rx * gx + ry * gy) - q;
                float invN = 1.f / std::sqrt(nz * nz + focal * focal * (gx * gx + gy * gy));
                float radius = std::clamp(.92f * focal * q, 4.f, 64.f);
                float total = 0;
                for (auto d : spiral) {
                    if ((i ^ j) & 1)
                        d = {-d.y, d.x};
                    int u = int(64.5f + d.x * radius) - 64, v = int(64.5f + d.y * radius) - 64;
                    for (int side : {-1, 1}) {
                        int dx = u * side, dy = v * side;
                        if (unsigned(x + dx) >= unsigned(r.w) || unsigned(y + dy) >= unsigned(r.h))
                            continue;
                        float sample = src[dy * r.w + dx];
                        float delta = sample - q;
                        float excess = delta - gx * dx - gy * dy;
                        if (!(sample > 0 && excess > 0))
                            continue;
                        // Multiply the view-space displacement by sample so
                        // the normal test can use the same units as excess.
                        float dz = -delta / q;
                        float ax = dx * pixel + rx * dz, ay = dy * pixel + ry * dz;
                        float d2 = ax * ax + ay * ay + dz * dz;
                        float falloff = 1.f - d2 / (sample * sample * 1.44f);
                        if (!(falloff > 0 && d2 > 0))
                            continue;
                        float facing = excess * invN / std::sqrt(d2);
                        total += std::max(0.f, facing - .13f) * falloff * falloff;
                    }
                }
                out.amount = std::min(.27f, total * .13f) * std::min(1.f, (q - minDepth) * 60.f);
            }
        }
    });
    pool.split(h, 8, [&](int first, int last) {
        for (int j = first; j < last; ++j) {
            for (int i = 0; i < w; ++i) {
                const auto *p = tiles + j * w + i;
                int next = i + 1 < w, row = j + 1 < h ? w : 0;
                const Tap a = p[0], b = p[next], c = p[row], d = p[row + next];
                if (a.amount + b.amount + c.amount + d.amount < .001f)
                    continue;
                for (int y = j * step; y < std::min(r.h, (j + 1) * step); ++y) {
                    float v = (y - j * step) / float(step);
                    for (int x = i * step; x < std::min(r.w, (i + 1) * step); ++x) {
                        int n = y * r.w + x;
                        float q = r.depth[n];
                        if (!(q > minDepth && q < 16))
                            continue;
                        float u = (x - i * step) / float(step);
                        // Reject interpolation across foreground edges.
                        float inv = 1.f / (q * (.08f * q + step * pixel * 2.f));
                        auto weight = [&](Tap t, float k) {
                            return k * std::max(0.f, 1.f - std::abs(q - t.q) * inv);
                        };
                        float ka = weight(a, (1 - u) * (1 - v)), kb = weight(b, u * (1 - v)),
                              kc = weight(c, (1 - u) * v), kd = weight(d, u * v);
                        float amount =
                            (ka * a.amount + kb * b.amount + kc * c.amount + kd * d.amount) /
                            std::max(.25f, ka + kb + kc + kd);
                        unsigned f = 256 - unsigned(256 * amount + .5f);
                        auto color = r.pixels[n];
                        r.pixels[n] = (color & 0xff000000) |
                                      ((((color & 0xff00ff) * f + 0x800080) >> 8) & 0xff00ff) |
                                      ((((color & 0xff00) * f + 0x8000) >> 8) & 0xff00);
                    }
                }
            }
        }
    });
}
} // namespace bhd
