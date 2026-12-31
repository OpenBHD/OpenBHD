#pragma once
#include <windows.h>
#include <stdexcept>
#ifdef BHD_VULKAN
#include "presenter.hpp"
#include "resolve.hpp"
#include "vulkan_meshes.hpp"
#include <SDL3/SDL.h>
#include "gl_presenter.hpp"
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <memory>
#include <string_view>

namespace bhd {
// Win32 retains ownership of the HWND, message loop, game input and dialogs.
// SDL only wraps the existing window for the selected graphics context.
class WindowsDisplay {
    bool initialized = false;
    SDL_Window *wrapped = nullptr;
    std::unique_ptr<obhd::Presenter> presenter;
    std::unique_ptr<GLPresenter> gl;
    std::unique_ptr<VulkanMeshes> geometry;
    std::vector<uint32_t> scene;
    std::unique_ptr<obhd::Resolve> resolve;
    SDL_GPUTexture *resolved = nullptr;
    bool filter = false;
    bool layer = false;

    static bool option(const char *key, std::string_view value) {
        auto text = SDL_getenv(key);
        return text && value == text;
    }

  public:
    WindowsDisplay() = default;
    WindowsDisplay(const WindowsDisplay &) = delete;
    WindowsDisplay &operator=(const WindowsDisplay &) = delete;
    ~WindowsDisplay() { close(); }

    void close() {
        gl.reset();
        resolve.reset();
        geometry.reset();
        presenter.reset();
        if (wrapped)
            SDL_DestroyWindow(wrapped);
        wrapped = nullptr;
        if (initialized)
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        initialized = false;
    }

    void open(HWND hwnd) {
        if (option("BHD_VIDEO", "software")) return;
        if (!option("BHD_VIDEO", "opengl")) {
            try {
                attach(hwnd, false);
                return;
            } catch (const std::exception &e) {
                close();
                if (option("BHD_VIDEO", "vulkan")) throw;
                std::fprintf(stderr, "Vulkan unavailable: %s\n", e.what());
            }
        }
        try {
            attach(hwnd, true);
        } catch (const std::exception &e) {
            close();
            if (option("BHD_VIDEO", "opengl")) throw;
            std::fprintf(stderr, "OpenGL unavailable, using GDI: %s\n", e.what());
        }
    }

  private:
    void attach(HWND hwnd, bool useGL) {
        SDL_SetMainReady();
        initialized = SDL_InitSubSystem(SDL_INIT_VIDEO);
        if (!initialized)
            throw std::runtime_error(SDL_GetError());
        if (useGL) GLPresenter::configure();
        auto props = SDL_CreateProperties();
        if (!props)
            throw std::runtime_error(SDL_GetError());
        if (SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, hwnd) &&
            SDL_SetBooleanProperty(props, useGL ? SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN :
                                        SDL_PROP_WINDOW_CREATE_VULKAN_BOOLEAN, true))
            wrapped = SDL_CreateWindowWithProperties(props);
        SDL_DestroyProperties(props);
        if (!wrapped)
            throw std::runtime_error(SDL_GetError());
        if (useGL) {
            gl = std::make_unique<GLPresenter>(wrapped);
            return;
        }
        presenter = std::make_unique<obhd::Presenter>(wrapped);
        if (!option("BHD_MESHES", "cpu"))
            geometry = std::make_unique<VulkanMeshes>(presenter->device());
        std::fprintf(stderr, "Win32 Vulkan %s\n", geometry ? "geometry" : "presentation");
    }

  public:
    VulkanMeshes *meshes() const { return geometry.get(); }
    void begin(bool direct) {
        layer = false;
        resolved = nullptr;
        if (geometry) geometry->begin(direct && !option("BHD_READBACK", "1"));
    }
    bool resident() const { return geometry && geometry->image(); }
    void supersample(int w, int h, int side) {
        if (!resolve) resolve = std::make_unique<obhd::Resolve>(presenter->device());
        resolved = resolve->draw(geometry->image(), w, h, side);
    }
    void reset() {
        layer = false;
        resolved = nullptr;
        if (geometry)
            geometry->reset();
        filter = false;
    }
    explicit operator bool() const { return presenter || gl; }

    // Snapshot resolved scene colours before HUD, subtitles and Win32 overlays.
    // Keep the snapshot across exposure repaints that reuse cached scene pixels.
    void beforeHud(HDC dc, uint32_t *bits, int width, int height, const uint32_t *pixels,
                   int w, int h, bool enhanced) {
        filter = enhanced && (presenter || gl) && bits;
        layer = resident();
        if (layer || !filter)
            return;
        if (w == width && h == height) {
            scene.assign(pixels, pixels + size_t(width) * height);
        } else {
            blit(dc, width, height, w, h, pixels);
            GdiFlush();
            scene.assign(bits, bits + size_t(width) * height);
        }
    }

    static void blit(HDC dc, int width, int height, int w, int h, const uint32_t *pixels) {
        BITMAPINFO info{};
        auto &b = info.bmiHeader;
        b.biSize = sizeof(b);
        b.biWidth = w;
        b.biHeight = -h;
        b.biPlanes = 1;
        b.biBitCount = 32;
        StretchDIBits(dc, 0, 0, width, height, 0, 0, w, h, pixels, &info, DIB_RGB_COLORS, SRCCOPY);
    }

    // Preserve the HUD alpha from the source bitmap. GDI drawing operations
    // may clear the high byte even on an otherwise identical BGRA surface.
    bool drawLayer(uint32_t *bits, int width, int height, const uint32_t *hud, int w, int h) {
        if (!layer || !bits) return false;
        GdiFlush();
        if (width == w && height == h)
            std::copy_n(hud, size_t(w)*h, bits);
        else
            for (int y = 0; y < height; ++y) {
                auto src = hud + size_t(y*h/height)*w;
                for (int x = 0; x < width; ++x) bits[size_t(y)*width+x] = src[x*w/width];
            }
        scene.assign(bits, bits + size_t(width)*height);
        return true;
    }

    // GDI black on a transparent black overlay leaves RGB unchanged.
    // Mark letterboxing and subtitle backgrounds opaque in the saved layer.
    void blackPanel(RECT rect, int width, int height) {
        if (!layer || scene.size() != size_t(width) * height) return;
        const int left = std::clamp<int>(rect.left, 0, width);
        const int right = std::clamp<int>(rect.right, left, width);
        for (int y = std::max<int>(0, rect.top); y < std::min<int>(height, rect.bottom); ++y)
            std::fill_n(scene.data() + size_t(y) * width + left, right - left, 0xff000000u);
    }

    void finishMenu() {
        if (gl) gl->finishMenu();
        if (presenter && !SDL_WaitForGPUIdle(presenter->device()))
            throw std::runtime_error(SDL_GetError());
    }
    void present(uint32_t *bits, int width, int height, bool gameplay) {
        GdiFlush();
        bool apply = gameplay && filter && scene.size() == size_t(width) * height;
        if (layer && resident() && scene.size() == size_t(width) * height) {
            for (size_t i = 0; i < scene.size(); ++i) {
                auto rgb = bits[i] & 0xffffff;
                bits[i] = (scene[i] & 0xffffff) == rgb ? scene[i] : rgb | 0xff000000u;
            }
            presenter->draw(bits, width, height, gameplay && filter, resolved ? resolved : geometry->image());
            SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
            return;
        }
        if (apply) {
            for (size_t i = 0; i < scene.size(); ++i) {
                auto rgb = bits[i] & 0xffffff;
                bits[i] = rgb | ((scene[i] & 0xffffff) != rgb ? 0xff000000u : 0u);
            }
        }
        if (gl) gl->draw(bits, width, height, apply);
        else presenter->draw(bits, width, height, apply);
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    }
};
} // namespace bhd
#endif


namespace bhd {
// Always pair BeginPaint and EndPaint, including when a device operation fails.
struct PaintSurface {
    HWND window;
    PAINTSTRUCT paint{};
    HDC dc, buffer = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    uint32_t *bits = nullptr;

    explicit PaintSurface(HWND hwnd) : window(hwnd), dc(BeginPaint(hwnd, &paint)) {}
    PaintSurface(const PaintSurface &) = delete;
    PaintSurface &operator=(const PaintSurface &) = delete;
    ~PaintSurface() {
        if (previous)
            SelectObject(buffer, previous);
        if (bitmap)
            DeleteObject(bitmap);
        if (buffer)
            DeleteDC(buffer);
        EndPaint(window, &paint);
    }

    void create(int width, int height, bool readable) {
        if (!dc || !(buffer = CreateCompatibleDC(dc)))
            throw std::runtime_error("Cannot create display context");
        if (readable) {
            BITMAPINFO info{};
            auto &b = info.bmiHeader;
            b.biSize = sizeof(b);
            b.biWidth = width;
            b.biHeight = -height;
            b.biPlanes = 1;
            b.biBitCount = 32;
            void *data = nullptr;
            bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &data, nullptr, 0);
            bits = static_cast<uint32_t *>(data);
        } else {
            bitmap = CreateCompatibleBitmap(dc, width, height);
        }
        if (!bitmap || !(previous = SelectObject(buffer, bitmap)))
            throw std::runtime_error("Cannot allocate display surface");
    }
};
} // namespace bhd
