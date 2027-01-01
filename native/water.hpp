#pragma once
#include "reflection_coverage.hpp"
#include "current.hpp"
#include "scene.hpp"
#include "sky.hpp"
#include "parallel.hpp"

namespace bhd {
// A mirrored eye sees the same horizontal rays as the main camera. Flip
// its rows around the water horizon. Keep its depth separate from gameplay.
class Water {
    std::vector<float> surface, depth, underside;
    std::vector<uint32_t> color;
    std::vector<WaterPixel> field;
    static_assert(sizeof(WaterPixel) == 32, "The water shader reads two 16-byte texels");
    // Two moving fields of small wave slopes, sampled in world space.
    // A periodic table avoids per-pixel trigonometry and camera-locked noise.
    static double wave(double x, double y) {
        static const auto table = [] {
            std::array<float, 128 * 128> a{};
            uint32_t seed = 840;
            auto next = [&]() {
                seed = 1664525u * seed + 1013904223u;
                return seed >> 8;
            };
            // Sum short, directional wave trains with independent phases.
            // Integer frequencies make the derivatives continuous at seams.
            for (int band = 0; band < 56; ++band) {
                int dx = int(next() % 13) - 6, dy = int(next() % 23) + 3;
                double phase = next() * .000001;
                for (int j = 0; j < 128; ++j)
                    for (int i = 0; i < 128; ++i)
                        a[i + j * 128] +=
                            float(.061 * std::sin((i * dx + j * dy) * .04908738521234 + phase));
            }
            return a;
        }();
        int i = int(std::floor(x)), j = int(std::floor(y));
        double a = x - i, b = y - j;
        auto row = [&](int k) {
            auto p = table.data() + 128 * (k & 127);
            return p[i & 127] * (1 - a) + p[(i + 1) & 127] * a;
        };
        return (1 - b) * row(j) + b * row(j + 1);
    }
    uint32_t filtered(int w, int h, double x, double y) const {
        x = std::clamp(x, 0., w - 1.);
        y = std::clamp(y, 0., h - 1.);
        int i = int(x), j = int(y);
        auto row = [&](int k) {
            auto p = color.data() + k * w;
            return sky::mix(p[i], p[std::min(i + 1, w - 1)], unsigned((x - i) * 256));
        };
        return sky::mix(row(j), row(std::min(j + 1, h - 1)), unsigned((y - j) * 256));
    }

  public:
    Current current;
    ReflectionCoverage coverage;
    float *begin(double level, int width, int height) {
        surface.clear();
        if (level <= 0)
            return nullptr;
        surface.resize(size_t(width) * height, 0);
        return surface.data();
    }
    template <class Draw>
    void draw(const Terrain &t, const Player &p, const Raster &view,
              const WacRuntime::Weather &weather, const Sky &skyMap, double time, Draw geometry) {
        if (surface.empty())
            return;
        if (view.eye.z > t.water && std::none_of(surface.begin(), surface.end(), [](float z) { return z != 0; }))
            return;
        if (view.eye.z <= t.water) {
            // Beer attenuation on the submerged part of each camera ray.
            auto fog = view.lighting ? view.lighting->shade(0x31676b, 3) : 0x31676bu;
            if (view.pending && view.pending->onDevice()) {
                // The 128-sample wave table repeats every 640 pixels at
                // this scale. Evaluate the depth test on the device.
                underside.resize(surface.size());
                RenderPool::instance().split(view.h, 16, [&](int first, int last) {
                    for (int y = first; y < last; ++y) {
                        auto row = underside.data() + size_t(y) * view.w;
                        for (int x = 0; x < std::min(640, view.w); ++x)
                            row[x] = float(wave(x * .2 + time * 14, y * .3));
                        for (int x = 640; x < view.w; ++x)
                            row[x] = row[x - 640];
                    }
                });
                view.pending->submerge(view, float(t.water - view.eye.z), fog, underside.data());
                return;
            }
            view.resolve();
            RenderPool::instance().split(view.h, 16, [&](int first, int last) {
                for (int y = first; y < last; y++) {
                    double slope = (view.horizon - y - .5) / view.focal;
                    double exit = slope > 0 ? (t.water - view.eye.z) / slope : 1250;
                    for (int x = 0; x < view.w; x++) {
                        int n = y * view.w + x;
                        double distance = view.depth[n] > 0 ? 1. / view.depth[n] : 1250;
                        double side = (x - view.w * .5) / view.focal;
                        auto c = view.pixels[n];
                        if (exit < distance) {
                            // At shallow angles the underside reflects the water column.
                            if (slope * slope < 1.28 * (1 + side * side))
                                c = sky::mix(
                                    fog, c,
                                    unsigned(12 + 10 * std::clamp(wave(x * .2 + time * 14, y * .3),
                                                                  -1., 1.)));
                        }
                        double travel =
                            std::min(distance, exit) * std::sqrt(1 + side * side + slope * slope);
                        view.pixels[n] = sky::mix(fog, c, unsigned(224 * std::exp(-.21 * travel)));
                    }
                }
            });
            return;
        }
        // On the GPU path view.depth still describes the initial terrain.
        // Check visibility against the finished geometry in the fragment pass.
        bool gpu = view.pending && view.pending->beginMirror();
        size_t start = 0;
        if (gpu) {
            field.resize(surface.size());
        } else {
            view.resolve();
            while (start < surface.size() && (!surface[start] || surface[start] != view.depth[start]))
                ++start;
            if (start == surface.size())
                return;
        }
        int w = (view.w + 1) / 2, h = (view.h + 1) / 2;
        color.resize(size_t(w) * h);
        depth.assign(color.size(), 0);
        Player mirror = p;
        mirror.carrier = -1;
        mirror.z = 2 * t.water - view.eye.z - mirror.eyeHeight();
        double horizon = (view.h - view.horizon) * .5, focal = view.focal * .5;
        groundFrame(t, mirror, w, h, color.data(), horizon, focal, depth.data(), weather, &skyMap,
                    time, nullptr, true, nullptr, false, gpu ? view.pending : nullptr);
        Raster reflection{w,
                          h,
                          focal,
                          horizon,
                          color.data(),
                          depth.data(),
                          {p.x, p.y, mirror.z + mirror.eyeHeight()},
                          view.right,
                          view.forward,
                          view.lighting};
        reflection.clipHeight = t.water;
        if (gpu) reflection.pending = view.pending;
        // Software needs reflected colour immediately. Vulkan samples it
        // later, so compute the displaced texture coordinates first.
        if (!gpu) geometry(reflection);
        RenderPool::instance().split(view.h, 16, [&](int first, int last) {
            for (size_t n = std::max(start, size_t(first) * view.w); n < size_t(last) * view.w;
                 ++n) {
                if (!(surface[n] > 0) || !std::isfinite(surface[n]) ||
                    (!gpu && surface[n] != view.depth[n])) {
                    if (gpu) field[n].z = 0;
                    continue;
                }
                int x = int(n % view.w), y = int(n / view.w);
                double d = 1. / surface[n], side = (x + .5 - view.w * .5) / view.focal;
                auto point = view.eye + (view.forward + view.right * side) * d;
                double incidence = std::clamp((view.eye.z - t.water) / d, 0., 1.);
                double fade = std::min(1., view.focal * (.028 + .08 * incidence) / d);
                double a = wave(point.x * 28 + time * 6, point.y * 28 - time * 11);
                double b = wave(point.y * 41 + time * 9, point.x * 41 + time * 3);
                auto disturbance = current.sample(point.x, point.y);
                a += disturbance.dy * 4;
                b += disturbance.dx * 4;
                double ripple = (a + .6 * b) * fade;
                double strength = focal * .014 * fade;
                double rx = (x + .5) * .5 - .5 + strength * b * 1.65;
                double ry = (view.h - y - .5) * .5 - .5 + strength * (a + .3 * b);
                double grazing = 1 - incidence;
                double fresnel = .52 + .38 * grazing * grazing * grazing * grazing;
                double shallows = std::clamp((t.water - t.height(point.x, point.y)) * 1.8, 0., 1.);
                uint32_t bed = 0, weight = 0;
                if (shallows < 1 && view.lighting) {
                    bed = view.lighting->shade(t.color(point.x, point.y), d) & 0xffffffu;
                    weight = 256 - unsigned(shallows * 256);
                }
                if (gpu) {
                    // Quantize before narrowing to float to retain the exact
                    // fixed-point bilinear weights. Bit 16 of white carries
                    // the ninth weight bit for completely exposed sand.
                    auto texel = [](double v) { return float(std::floor(v * 256.) / 256.); };
                    field[n] = {surface[n], texel(rx), texel(ry), float(ripple), float(fresnel),
                                bed | (weight << 24), 0, (weight & 256u) << 8};
                } else {
                    auto reflected = filtered(w, h, rx, ry);
                    auto base = view.pixels[n];
                    if (weight) base = sky::mix(base, bed, weight);
                    auto channel = [&](int shift) {
                        double under = (base >> shift) & 255, refl = (reflected >> shift) & 255;
                        double v = under * .46 * (1 - fresnel) + refl * fresnel * (.85 + .18 * ripple);
                        return uint32_t(std::clamp(v * (1 + .19 * ripple) + .5, 0., 255.)) << shift;
                    };
                    view.pixels[n] = channel(16) | channel(8) | channel(0);
                }
                double aeration = 0;
                disturbance.foam =
                    current.surfaceFoam(point.x, point.y, disturbance.foam, a + b, &aeration);
                if (disturbance.foam > 0.01) {
                    double foam =
                        disturbance.foam * std::clamp(.74 + .42 * wave(point.x * 74 - time * 7,
                                                                       point.y * 74 + time * 4),
                                                      0., 1.);
                    auto c = view.lighting ? view.lighting->shade(0xc3dcda, d) : 0xc3dcda;
                    c = sky::mix(c, 0xc7dfec, 44);
                    if (gpu)
                        field[n].foam = c | (unsigned(218 * foam) << 24);
                    else
                        view.pixels[n] = sky::mix(view.pixels[n], c, unsigned(218 * foam));
                }
                if (aeration > 0.) {
                    // Narrow moving crests break up the foam sheet. Fade detail with distance.
                    double eddy = wave(point.x * 14 + time * 4 + b, point.y * 14 - time * 6 + a);
                    double crest = std::max(0., 1. - std::abs(eddy + .25 * (a + b)) * 5.);
                    double white = aeration * (.08 + .83 * crest * crest) * std::min(1., fade * 2.);
                    if (gpu)
                        field[n].white |= unsigned(256 * white);
                    else
                        view.pixels[n] = sky::mix(view.pixels[n], 0xd7ebff, unsigned(256 * white));
                }
            }
        });
        if (gpu) {
            coverage.build(w, h, field);
            geometry(reflection);
            view.pending->endMirror(reflection, field.data());
        }
    }
};
} // namespace bhd
