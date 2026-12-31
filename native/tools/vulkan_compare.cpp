// Match capture.cpp --opening, excluding the HUD and presentation filter.
// Warm both paths once, then time full scene draws with the simulation frozen.
#include "scene.hpp"
#include "vulkan_meshes.hpp"
#include <SDL3/SDL.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>

namespace {
using namespace bhd;
namespace fs = std::filesystem;
using Frame = std::vector<uint32_t>;

struct Options {
    int width = 960, height = 540, frames = 3;
    double zoom = 1, maxMae = 255;
    bool enhanced = false, night = false, direct = false, timing = false;
};

struct Error {
    uint64_t sum = 0;
    int peak = 0, extreme = 0, changed = 0;
    void compare(uint32_t a, uint32_t b, std::ostream &diff) {
        int worst = 0;
        for (int shift : {16, 8, 0}) {
            int delta = std::abs(int((a >> shift) & 255) - int((b >> shift) & 255));
            diff.put(char(delta));
            sum += delta;
            worst = std::max(worst, delta);
        }
        peak = std::max(peak, worst);
        changed += worst != 0;
        extreme += worst > 64;
    }
};

Error record(const fs::path &output, const Options &options, const Frame &cpu, const Frame &gpu) {
    std::ofstream pair(output.string() + "-pair.ppm", std::ios::binary);
    std::ofstream diff(output.string() + "-diff.ppm", std::ios::binary);
    pair.exceptions(std::ios::failbit | std::ios::badbit);
    diff.exceptions(std::ios::failbit | std::ios::badbit);
    const int w = options.width, h = options.height;
    pair << "P6\n" << 2 * w << " " << h << "\n255\n";
    diff << "P6\n" << w << " " << h << "\n255\n";
    Error errors;
    for (int y = 0; y < h; ++y) {
        for (auto frame : {&cpu, &gpu})
            for (int x = 0; x < w; ++x)
                for (int shift : {16, 8, 0})
                    pair.put(char((*frame)[y * w + x] >> shift));
        for (int n = y * w; n < (y + 1) * w; ++n)
            errors.compare(cpu[n], gpu[n], diff);
    }
    pair.close();
    diff.close();
    return errors;
}

bool compare(SDL_GPUDevice *device, const fs::path &game, const fs::path &out, const Options &opt,
             const std::string &code) {
    if (code.empty() ||
        code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") !=
            std::string::npos)
        throw std::invalid_argument("Invalid mission ID");
    Mission mission = load(game, code);
    Terrain terrain = loadTerrain(game, mission);
    Scene scene;
    scene.load(game, mission, terrain, opt.enhanced);
    scene.nightVision = opt.night;
    Player player(mission.start);
    scene.move(player, terrain, .016, 0, 0, 0);
    player.heading = std::fmod(player.heading + 360., 360.);
    for (int tick = 0; tick < 80 && player.alive; ++tick)
        scene.move(player, terrain, .05, 0, 0, 0);

    VulkanMeshes meshes(device);
    Frame cpu(size_t(opt.width) * opt.height), gpu(cpu.size());
    uint64_t ready = 0, captures = 0;
    auto draw = [&](Frame &frame, MeshSink *sink) {
        auto start = std::chrono::steady_clock::now();
        if (sink) meshes.begin(true);
        scene.draw(terrain, player, Scene::entryPitch, opt.zoom, opt.width, opt.height, frame.data(), 0,
                   false, nullptr, nullptr, true, sink);
        if (sink && meshes.image()) {
            ++ready;
            if (opt.timing) {
                // Include execution time without copying the image back to the host.
                if (!SDL_WaitForGPUIdle(device)) throw std::runtime_error(SDL_GetError());
            } else {
                ++captures;
                meshes.resolve();
            }
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
            .count();
    };
    draw(cpu, nullptr);
    draw(gpu, &meshes);
    double software = 0, hardware = 0;
    for (int i = 0; i < opt.frames; ++i) {
        software += draw(cpu, nullptr);
        hardware += draw(gpu, &meshes);
    }
    std::string mode = opt.enhanced ? "enhanced" : "classic";
    Error error;
    double mae = 0;
    if (!opt.timing) {
        auto prefix = code + "-" + mode + "-" + std::to_string(opt.width) + "x" + std::to_string(opt.height);
        if (opt.night) prefix += "-night";
        if (opt.zoom != 1) {
            std::ostringstream label;
            label << "-zoom-" << opt.zoom;
            prefix += label.str();
        }
        error = record(out / prefix, opt, cpu, gpu);
        mae = double(error.sum) / (3 * cpu.size());
    }
    std::cout << code << ',' << mode << ',' << opt.width << ',' << opt.height << ',' << opt.zoom << ','
              << player.heading << ',' << opt.frames << ',' << software / opt.frames << ','
              << hardware / opt.frames << ',' << meshes.draws << ',' << meshes.triangles;
    if (opt.timing)
        std::cout << ",,,,,";
    else
        std::cout << ',' << mae << ',' << error.peak << ',' << error.changed << ',' << error.extreme
                  << ',' << 100. * error.extreme / cpu.size();
    std::cout << ',' << meshes.uploads << ',' << meshes.readbacks - captures
              << ',' << meshes.shaded << ',' << ready << std::endl;
    if ((opt.direct || opt.timing) && (meshes.readbacks != captures || ready != uint64_t(opt.frames + 1))) {
        std::cerr << code << ": scene required CPU readback or missed direct presentation\n";
        return false;
    }
    return meshes.draws && meshes.triangles && mae <= opt.maxMae;
}

double number(const char *arg, double minimum, double maximum, bool integer = false) {
    char *end = nullptr;
    double value = std::strtod(arg, &end);
    if (arg == end || *end || !(value >= minimum && value <= maximum) ||
        (integer && std::floor(value) != value))
        throw std::invalid_argument("Invalid comparison argument");
    return value;
}
} // namespace

int main(int argc, char **argv) try {
    Options opt;
    bool threshold = false;
    int i = 3;
    while (i < argc && argv[i][0] == '-') {
        std::string flag = argv[i++];
        if (flag == "--require-direct") opt.direct = true;
        else if (flag == "--timing-only") opt.timing = true;
        else if (flag == "--night") opt.night = true;
        else if (flag == "--enhanced")
            opt.enhanced = true;
        else if (flag == "--classic")
            opt.enhanced = false;
        else if (flag == "--size" && i + 1 < argc) {
            opt.width = int(number(argv[i++], 64, 5120, true));
            opt.height = int(number(argv[i++], 64, 2160, true));
        } else if (flag == "--zoom" && i < argc)
            opt.zoom = number(argv[i++], 1, 8);
        else if (flag == "--frames" && i < argc)
            opt.frames = int(number(argv[i++], 1, 100, true));
        else if (flag == "--max-mae" && i < argc) {
            threshold = true;
            opt.maxMae = number(argv[i++], 0, 255);
        } else
            throw std::invalid_argument("Unknown or incomplete option: " + flag);
    }
    if (opt.timing && threshold)
        throw std::invalid_argument("--max-mae requires image comparison");
    if (i >= argc)
        throw std::invalid_argument("Missing mission ID");
    if (!SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    struct Quit {
        ~Quit() { SDL_Quit(); }
    } quit;
    std::unique_ptr<SDL_GPUDevice, decltype(&SDL_DestroyGPUDevice)> device(
        SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan"), SDL_DestroyGPUDevice);
    if (!device)
        throw std::runtime_error(SDL_GetError());
    std::cerr << SDL_GetCurrentVideoDriver() << " " << SDL_GetGPUDeviceDriver(device.get()) << '\n';
#ifdef SDL_PROP_GPU_DEVICE_NAME_STRING
    auto properties = SDL_GetGPUDeviceProperties(device.get());
    std::cerr << SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_NAME_STRING, "Unknown GPU") << " "
              << SDL_GetStringProperty(properties, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, "") << '\n';
#endif
    std::cout << std::fixed << std::setprecision(5)
              << "map,mode,width,height,zoom,yaw,frames,cpu_ms,gpu_ms,total_draws,total_triangles,"
                 "rgb_mae,peak,changed,over64,over64_percent,uploads,scene_readbacks,occlusion,direct_frames\n";
    bool ok = true;
    for (; i < argc; ++i)
        ok &= compare(device.get(), argv[1], argv[2], opt, argv[i]);
    return ok ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 2;
}
