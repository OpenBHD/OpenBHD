#pragma once
#include "runtime.hpp"
#include <climits>
#include <charconv>
#include <algorithm>
#include <SDL3/SDL.h>
#include "audio_sdl.hpp"
#include "gl_presenter.hpp"
#ifdef BHD_VULKAN
#include "presenter.hpp"
#include "vulkan_meshes.hpp"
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
    std::unique_ptr<VulkanMeshes> geometry;
#endif
    std::unique_ptr<GLPresenter> gl;
    void open(SDL_WindowFlags flags) {
        int width = 1280, height = 720;
        if (const char *size = SDL_getenv("BHD_WINDOW_SIZE"); size && *size) {
            const char *end = size + std::char_traits<char>::length(size);
            auto x = std::from_chars(size, end, width);
            if (x.ec != std::errc{} || x.ptr == end || *x.ptr != 'x')
                throw std::runtime_error("Expected BHD_WINDOW_SIZE in WIDTHxHEIGHT format");
            auto y = std::from_chars(x.ptr + 1, end, height);
            if (y.ec != std::errc{} || y.ptr != end || width < 640 || width > 7680 || height < 360 ||
                height > 4320 || width * height > 16777216)
                throw std::runtime_error("Invalid BHD_WINDOW_SIZE");
        }
        if (option("BHD_FULLSCREEN"))
            flags |= SDL_WINDOW_FULLSCREEN;
        handle.reset(SDL_CreateWindow("OpenBHD", width, height, flags | SDL_WINDOW_RESIZABLE));
        if (!handle)
            throw std::runtime_error(SDL_GetError());
        SDL_SetWindowMinimumSize(handle.get(), 640, 360);
    }

  public:
    MeshSink *meshes() const {
#ifdef BHD_VULKAN
        return geometry.get();
#else
        return nullptr;
#endif
    }
    bool resident() const {
#ifdef BHD_VULKAN
        return geometry && geometry->image();
#else
        return false;
#endif
    }
    void beginFrame() {
#ifdef BHD_VULKAN
        if (geometry) geometry->begin(!option("BHD_READBACK"));
#endif
    }
    void resetMeshes() {
#ifdef BHD_VULKAN
        if (geometry) geometry->reset();
#endif
    }
    SDL_Window *window() const { return handle.get(); }
    Display() {
#ifdef BHD_VULKAN
        if (!option("BHD_VIDEO", "software") && !option("BHD_VIDEO", "opengl")) {
            try {
                open(SDL_WINDOW_VULKAN);
                gpu = std::make_unique<obhd::Presenter>(window());
                if (!option("BHD_MESHES", "cpu"))
                    geometry = std::make_unique<VulkanMeshes>(gpu->device());
                std::cout << SDL_GetCurrentVideoDriver()
                          << (geometry ? " Vulkan geometry" : " Vulkan presentation") << std::endl;
                return;
            } catch (const std::exception &e) {
                if (option("BHD_VIDEO", "vulkan"))
                    throw;
                geometry.reset();
                gpu.reset();
                std::cerr << "Vulkan unavailable: " << e.what() << '\n';
            }
        }
#else
        if (option("BHD_VIDEO", "vulkan"))
            throw std::runtime_error("Build with BHD_VULKAN=1");
#endif
        if (!option("BHD_VIDEO", "software")) {
            try {
                handle.reset();
                GLPresenter::configure();
                open(SDL_WINDOW_OPENGL);
                gl = std::make_unique<GLPresenter>(window());
                return;
            } catch (const std::exception &e) {
                if (option("BHD_VIDEO", "opengl"))
                    throw;
                handle.reset();
                std::cerr << "OpenGL unavailable: " << e.what() << '\n';
            }
        }
        open(0);
        std::cout << SDL_GetCurrentVideoDriver() << " software presentation" << std::endl;
    }
    void finishMenu() {
        if (gl) gl->finishMenu();
#ifdef BHD_VULKAN
        if (gpu && !SDL_WaitForGPUIdle(gpu->device()))
            throw std::runtime_error(SDL_GetError());
#endif
    }
    void present(uint32_t *pixels, int w, int h, bool enhanced) {
#ifdef BHD_VULKAN
        if (gpu)
            return gpu->draw(pixels, w, h, enhanced, geometry ? geometry->image() : nullptr);
#else
        (void)enhanced;
#endif
        if (gl) return gl->draw(pixels, w, h, enhanced);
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

using Audio = audio::GameAudio<audio::SDLDevice>;
} // namespace bhd::desktop
