#include "environment.hpp"
#include "scene.hpp"
#include "sky.hpp"
#include "shadows.hpp"
#include "parallel.hpp"

namespace bhd {
namespace {
uint32_t mix(uint32_t a, uint32_t b, double f) {
    auto channel = [&](int shift) {
        return uint32_t(((a >> shift) & 255) * (1 - f) + ((b >> shift) & 255) * f + 0.5) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}
} // namespace
// Project the height field in near-to-far order. A column only needs to
// remember its highest covered pixel, since the surface has no overhangs.
void groundFrame(const Terrain &t, const Player &p, int w, int h, uint32_t *dst, double horizon,
                 double focal, float *depth, const WacRuntime::Weather &weather, const Sky *skyMap,
                 double elapsed, float *surface, bool reflection, const Shadows *shadows,
                 bool enhanced, MeshSink *meshes) {
    auto color = [](const WacRuntime::Color &rgb, uint32_t fallback) {
        if (rgb[0] < 0)
            return fallback;
        return (uint32_t(rgb[0]) << 16) | (uint32_t(rgb[1]) << 8) | uint32_t(rgb[2]);
    };
    const uint32_t haze = color(weather.fog, 0xe4d9c2);
    const uint32_t sky = color(weather.sky, 0x658aa5);
    // Haze and the ground converge at the horizon. Keep the colour
    // below it consistent when the terrain ends behind water or a cabin.
    const uint32_t band = color(weather.skyFog, haze);
    Lighting light(weather, true);
    Lighting land = light;
    // Both presets share the same reduced-cost reflection pass.
    bool classic = !enhanced && !reflection;
    if (classic) {
        // BH00, BH15 and BH20 ground samples fit sky plus direct sun
        // at 128 neutral. Exclude the ground bounce used on meshes.
        double direct = weather.sunIntensity < 0 ? 1. : weather.sunIntensity * .01;
        // Estimate transmission to the cloud plane in linear haze (BH06).
        if (weather.fogType == 1 && weather.fogDistance > 0 && weather.skyHeight > 0)
            direct *= std::max(0., 1. - weather.skyHeight / weather.fogDistance);
        for (int i = 0; i < 3; ++i)
            if (weather.sky[i] >= 0 && weather.sun[i] >= 0) {
                double incident = weather.sky[i] + .75 * weather.sun[i] * direct;
                land.gain[i] = std::max(.035, incident / 128.) * weather.terrain[i] / 255.;
            }
    }
    auto material = t.detailMaterial(enhanced);
    const auto water = color(weather.water, 0x446676u);

    const double eye = (p.carrier ? p.z : std::max(p.z, t.surface(p.x, p.y))) + p.eyeHeight();
    bool underwater = !reflection && t.water > 0 && eye <= t.water;
    const double rad = p.heading * 0.017453292519943295;
    const double east = std::sin(rad), north = std::cos(rad);
    GroundPixel *field = meshes ? meshes->landscape(skyMap, w, h, p, horizon, focal, weather, elapsed)
                                : nullptr;
    if (!field) {
        for (int y = 0; y < h; ++y)
            std::fill_n(dst + y * w, w,
                        y + .5 >= horizon && weather.fogDistance > 0 && weather.fog[0] >= 0
                            ? haze
                            : mix(sky, band, std::clamp(1. - (horizon - y) / (h * .65), 0., 1.)));
        if (skyMap)
            skyMap->draw(dst, w, h, p, horizon, focal, weather, elapsed);
    }
    // A prone camera can see ground closer than the first 65 cm step.
    // Anchor that interval to the ground directly under the eye.
    double origin = underwater ? t.height(p.x, p.y) : t.surface(p.x, p.y);
    RenderPool::instance().split(w, 32, [&](int first, int last) {
        for (int i = first; i < last; ++i) {
            const double side = (i + .5 - w * .5) / focal;
            const double dx = east + side * north, dy = north - side * east;
            int ceiling = h;
            double previousHeight = origin, previousDistance = 0;
            for (double d = .65; d < 1250 && ceiling > 0; d += .18 + d * .014) {
                double x = p.x + dx * d, y = p.y + dy * d;
                double z = underwater ? t.height(x, y) : t.surface(x, y);
                double step = d - previousDistance, rise = z - previousHeight;
                previousHeight = z;
                previousDistance = d;
                bool wet = !underwater && t.water > 0 && z == t.water;
                bool continuous = enhanced && !wet && d < 90;
                // Enhanced depth samples rays through pixel centres. Round the
                // interval boundary to match, or clamping produces horizontal seams.
                int top =
                    std::max(0, int(horizon + (eye - z) * focal / d + (continuous ? .5 : 0.)));
                if (top >= ceiling)
                    continue;
                if (reflection && wet)
                    continue;
                bool relief =
                    !wet && material && !material->empty() && (enhanced ? continuous : d < 45);
                double shadow = enhanced && shadows && !wet
                    ? shadows->terrainShade(t, x, y, z)
                    : std::clamp(.055 + (t.height(x - .7, y + .7) - z) * .42, 0., .52);
                uint32_t rgb = 0;
                if (field && !relief)
                    rgb = wet ? water : t.color(x, y);
                else if (!relief) {
                    auto base = mix(wet ? water : t.color(x, y), 0x1d2631, shadow);
                    // The close-ground fit overexposes distant valleys in
                    // airborne views. Ease back to the existing far shading.
                    if (wet || !classic || d >= 150)
                        rgb = light.shade(base, d);
                    else {
                        rgb = land.shade(base, d);
                        if (d > 75)
                            rgb = mix(rgb, light.shade(base, d), (d - 75) / 75);
                    }
                }
                double lastAt = -1;
                uint32_t previous = 0;
                while (ceiling > top) {
                    int pos = (--ceiling) * w + i;
                    if (!field) dst[pos] = rgb;
                    double at = d, angle = 0;
                    if (continuous || relief) {
                        // Intersect the pixel ray with this height interval. Using a
                        // single sample for the entire span smears near road edges.
                        double incline = rise / step;
                        angle = (ceiling + .5 - horizon) / focal + incline;
                        at = angle > 1.e-6
                                 ? std::clamp((eye - z + d * incline) / angle, std::max(.035, d - step), d)
                                 : d;
                    }
                    double footprint = 0;
                    if (relief) {
                        double u = p.x + dx * at, v = p.y + dy * at;
                        // Estimate the ground footprint from the depth derivative.
                        footprint = at / (focal * std::clamp(angle, .001, 1.));
                        // Keep color samples closer than a quarter of a road texel.
                        // Reuse the underlying tint for sub-centimetre pixel spans.
                        if (at - lastAt >= .035) {
                            previous = t.color(u, v);
                            lastAt = at;
                        }
                        if (!field) {
                            uint32_t base;
                            if (enhanced)
                                base = material->shade(previous, u, v, footprint, at);
                            else {
                                double repeat = t.detailRepeat;
                                double contrast =
                                    material->contrast(u / repeat, -v / repeat, footprint / repeat);
                                double gain = 1. + contrast * std::clamp((45. - at) / 15., 0., 1.);
                                auto channel = [&](int shift) {
                                    return uint32_t(std::clamp(((previous >> shift) & 255) * gain + .5,
                                                               0., 255.))
                                           << shift;
                                };
                                base = channel(16) | channel(8) | channel(0);
                            }
                            dst[pos] = land.shade(mix(base, 0x1d2631, shadow), at);
                        }
                    }
                    double shade = 0;
                    if (shadows && !wet && d < 80) {
                        double shadowAt = at;
                        if (!continuous && ceiling > horizon && eye > z)
                            shadowAt = std::clamp((eye - z) * focal / (ceiling + .5 - horizon),
                                                  d - .18 - d * .014, d);
                        shade =
                            shadows->shade({p.x + dx * shadowAt, p.y + dy * shadowAt, z}, enhanced);
                        if (!field && shade > 0)
                            dst[pos] = mix(dst[pos], 0x060a12, shade);
                    }
                    if (field) {
                        uint32_t flags = 16u | unsigned(wet) | (unsigned(relief) << 1) |
                                         (unsigned(enhanced) << 2) | (unsigned(classic) << 3);
                        field[pos] = {((relief ? previous : rgb) & 0xffffffu) | (flags << 24),
                                      float(relief ? at : d), float(footprint),
                                      uint32_t(shadow * 65535 + .5) | (uint32_t(shade * 65535 + .5) << 16)};
                    }
                    // Keep continuous terrain depth for screen-space normals.
                    double inverse = 1. / (continuous ? at : d);
                    if (wet && surface && eye > t.water) {
                        inverse = std::max(1. / 1250.,
                                           (ceiling + .5 - horizon) / ((eye - t.water) * focal));
                        surface[pos] = float(inverse);
                    }
                    if (depth)
                        depth[pos] = float(inverse);
                }
            }
        }
    });
    if (field)
        meshes->terrain(light, land, enhanced ? 24. : t.detailRepeat, focal,
                        p.x, p.y, east, north, material);
}
void landscape(const Terrain &t, const Player &p, int w, int h, uint32_t *dst) {
    groundFrame(t, p, w, h, dst, h * .41, h * .84, nullptr);
}
} // namespace bhd
