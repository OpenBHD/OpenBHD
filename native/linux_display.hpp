#pragma once
#include "runtime.hpp"
#include <climits>
#include <algorithm>
#include <SDL3/SDL.h>
#ifdef BHD_VULKAN
#include "presenter.hpp"
#endif
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace bhd::desktop {
inline bool option(const char *key, std::string_view value = "1") {
    auto s = SDL_getenv(key);
    return s && value == s;
}

struct Runtime {
    Runtime() {
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(SDL_GetError());
    }
    ~Runtime() { SDL_Quit(); }
};

class Display {
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> handle{nullptr, SDL_DestroyWindow};
#ifdef BHD_VULKAN
    std::unique_ptr<obhd::Presenter> gpu;
#endif
    void open(SDL_WindowFlags flags) {
        handle.reset(SDL_CreateWindow("OpenBHD", 1280, 720, flags | SDL_WINDOW_RESIZABLE));
        if (!handle)
            throw std::runtime_error(SDL_GetError());
        SDL_SetWindowMinimumSize(handle.get(), 640, 360);
    }

  public:
    SDL_Window *window() const { return handle.get(); }
    Display() {
#ifdef BHD_VULKAN
        if (!option("BHD_VIDEO", "software")) {
            try {
                open(SDL_WINDOW_VULKAN);
                gpu = std::make_unique<obhd::Presenter>(window());
                std::cout << SDL_GetCurrentVideoDriver() << " Vulkan" << std::endl;
                return;
            } catch (const std::exception &e) {
                if (option("BHD_VIDEO", "vulkan"))
                    throw;
                std::cerr << "Vulkan unavailable: " << e.what() << '\n';
            }
        }
#else
        if (option("BHD_VIDEO", "vulkan"))
            throw std::runtime_error("Build with BHD_VULKAN=1");
#endif
        open(0);
        std::cout << SDL_GetCurrentVideoDriver() << " software presentation" << std::endl;
    }
    void present(uint32_t *pixels, int w, int h, bool enhanced) {
#ifdef BHD_VULKAN
        if (gpu)
            return gpu->draw(pixels, w, h, enhanced);
#else
        (void)enhanced;
#endif
        auto *out = SDL_GetWindowSurface(window());
        if (!out)
            throw std::runtime_error(SDL_GetError());
        std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> source(
            SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, pixels, w * 4), SDL_DestroySurface);
        if (!source ||
            !SDL_BlitSurfaceScaled(source.get(), nullptr, out, nullptr, SDL_SCALEMODE_LINEAR) ||
            !SDL_UpdateWindowSurface(window()))
            throw std::runtime_error(SDL_GetError());
    }
};

// Each stream owns its queued samples. Limit concurrent channels even for
// custom scripts that request many clips on one simulation step.
class Audio {
    using Stream = std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)>;
    std::vector<Stream> active;
    bool enabled = !option("BHD_MUTE") && SDL_InitSubSystem(SDL_INIT_AUDIO);

  public:
    void play(const Bytes &wav) {
        if (!enabled || wav.empty() || wav.size() > 16u * 1024 * 1024)
            return;
        active.erase(
            std::remove_if(active.begin(), active.end(),
                           [](const Stream &s) { return SDL_GetAudioStreamQueued(s.get()) <= 0; }),
            active.end());
        if (active.size() >= 12)
            return;
        SDL_AudioSpec spec{};
        Uint8 *raw = nullptr;
        Uint32 n = 0;
        auto *io = SDL_IOFromConstMem(wav.data(), wav.size());
        if (!io || !SDL_LoadWAV_IO(io, true, &spec, &raw, &n))
            return;
        std::unique_ptr<Uint8, decltype(&SDL_free)> data(raw, SDL_free);
        Stream stream(
            SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr),
            SDL_DestroyAudioStream);
        if (stream && n <= INT_MAX && SDL_PutAudioStreamData(stream.get(), raw, int(n)) &&
            SDL_FlushAudioStream(stream.get()) && SDL_ResumeAudioStreamDevice(stream.get()))
            active.push_back(std::move(stream));
    }
};
} // namespace bhd::desktop
