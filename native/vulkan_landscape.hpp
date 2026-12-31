#pragma once
#include "raster.hpp"
#include "sky.hpp"
#include "terrain_detail.hpp"
#include "sky_pass.hpp"
#include "terrain_pass.hpp"

namespace bhd {
// The simulation owns terrain sectors, paint overrides and shadow casters.
// The renderer receives their visible coverage and shades the samples.
class VulkanLandscape {
    obhd::SkyPass skyPass;
    obhd::Ground ground;
    std::vector<uint32_t> clouds;
    std::vector<GroundPixel> field;
    std::vector<obhd::GroundMip> pyramid;
    std::shared_ptr<const TerrainDetail> cached;
    uint64_t revision = 1;
    int width = 0, height = 0;

  public:
    explicit VulkanLandscape(SDL_GPUDevice *gpu) : skyPass(gpu), ground(gpu) {}
    GroundPixel *start(SDL_GPUTexture *target, const Sky *skyMap, int w, int h,
                       const Player &p, double horizon, double focal,
                       const WacRuntime::Weather &weather, double time) {
        width = w;
        height = h;
        sky::prepare(clouds, skyMap, w, h, p, horizon, focal, weather, time);
        skyPass.draw(target, w, h, clouds);
        field.assign(size_t(w) * h, {});
        return field.data();
    }

    void draw(SDL_GPUTexture *target, const Lighting &light, const Lighting &land, double repeat,
              double focal, double x, double y, double east, double north,
              const std::shared_ptr<const TerrainDetail> &material) {
        static_assert(sizeof(GroundPixel) == 16);
        if (material != cached) {
            cached = material;
            pyramid.clear();
            if (cached)
                for (const auto &level : cached->mips())
                    pyramid.push_back({level.width, level.relief.data()});
            ++revision;
        }
        obhd::GroundLight params{};
        for (int i = 0; i < 3; ++i) {
            params.gain[i] = float(light.gain[i]);
            params.land[i] = float(land.gain[i]);
            params.haze[i] = float(light.haze[i]);
        }
        params.density = float(light.density);
        params.focal = float(focal);
        params.repeat = float(repeat);
        params.x = float(std::fmod(x, repeat));
        params.y = float(std::fmod(y, repeat));
        params.east = float(east);
        params.north = float(north);
        ground.draw(target, width, height, field.data(), params, pyramid, revision);
    }
};
} // namespace bhd
