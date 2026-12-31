#pragma once
#include "wac.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
namespace bhd {
struct Environment {
    using Weather = WacRuntime::Weather;
    std::string first, second;
    void load(const std::filesystem::path &root, const Mission &m, Weather &w) {
        auto data = member(root / "resource.pff", m.environment + ".env");
        std::istringstream in(std::string(data.begin(), data.end()));
        std::string line;
        while (std::getline(in, line)) {
            line = line.substr(0, line.find(';'));
            std::replace(line.begin(), line.end(), ',', ' ');
            std::istringstream row(line);
            std::string name;
            if (!(row >> name))
                continue;
            auto rgb = [&](WacRuntime::Color &out) {
                int r, g, b;
                if (row >> r >> g >> b && std::min({r, g, b}) >= 0 && std::max({r, g, b}) <= 255)
                    out = {double(r), double(g), double(b)};
            };
            if (name == "sky_map1")
                row >> first;
            else if (name == "sky_map2")
                row >> second;
            else if (name == "sun_rgb")
                rgb(w.sun);
            else if (name == "sky_rgb")
                rgb(w.sky);
            else if (name == "ground_rgb")
                rgb(w.ground);
            else if (name == "cloud_rgb")
                rgb(w.cloud);
            else if (name == "fog_rgb")
                rgb(w.fog);
            else if (name == "skyfog_rgb")
                rgb(w.skyFog);
            else if (name == "water_rgb")
                rgb(w.water);
            else if (name == "vertex_rgb")
                rgb(w.vertex);
            else if (name == "terrain_rgb")
                rgb(w.terrain);
            else if (name == "ceiling_rgb")
                rgb(w.ceiling);
            else if (name == "sky_height")
                row >> w.skyHeight;
            else if (name == "sky_speed")
                row >> w.skySpeed;
            else if (name == "fog_level")
                row >> w.fogDistance;
            else if (name == "fog_type")
                row >> w.fogType;
        }
        // A zero mission field inherits the environment. WAC fogdist
        // orders run after this initialization and can replace either.
        if (m.fogDistance > 0)
            w.fogDistance = m.fogDistance;
    }
};
// Approximate the fixed-function lighting in sRGB. Use the same atmospheric
// attenuation for terrain and world geometry, leaving HUD pixels untouched.
struct Lighting {
    double gain[3], haze[3], density;
    explicit Lighting(const WacRuntime::Weather &w, bool terrain = false) {
        for (int i = 0; i < 3; ++i) {
            double sunlight = w.sun[i] * (w.sunIntensity < 0 ? 1 : w.sunIntensity * .01);
            double sky = w.sky[i], ground = w.ground[i];
            gain[i] =
                sky < 0 ? 1 : std::clamp((sky + ground * .46 + sunlight * .75) / 194., .035, 1.4);
            gain[i] *= terrain ? w.terrain[i] / 255. : .65 + .35 * w.vertex[i] / 128.;
            haze[i] = std::max(0., w.fog[i]);
        }
        density = w.fogDistance > 0 ? (w.fogType == 3 ? .75 : 1.) / w.fogDistance : 0;
    }
    uint32_t shade(uint32_t c, double distance) const {
        double f = std::min(1., distance * density);
        auto channel = [&](int i, int shift) {
            double value = ((c >> shift) & 255) * gain[i];
            return uint32_t(std::min(255., value + (haze[i] - value) * f + .5)) << shift;
        };
        return channel(0, 16) | channel(1, 8) | channel(2, 0);
    }
};
} // namespace bhd
