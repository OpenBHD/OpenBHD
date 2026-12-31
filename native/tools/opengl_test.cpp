// Only the diagnostic reads pixels. Gameplay never downloads the framebuffer.
#include "gl_presenter.hpp"
#include <cassert>
#include <cstdio>

int main() try {
    if (!SDL_Init(SDL_INIT_VIDEO))
        throw std::runtime_error(SDL_GetError());
    struct Quit {
        ~Quit() { SDL_Quit(); }
    } quit;
    bhd::GLPresenter::configure();
    constexpr int w = 640, h = 360;
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("OpenBHD GL tests", w, h, SDL_WINDOW_OPENGL), SDL_DestroyWindow);
    if (!window)
        throw std::runtime_error(SDL_GetError());
    bhd::GLPresenter gl(window.get());
    auto raw = SDL_GL_GetProcAddress("glReadPixels");
    assert(raw);
    decltype(&glReadPixels) read;
    std::memcpy(&read, &raw, sizeof(read));
    auto sample = [&](int x, int y) {
        uint32_t pixel = 0;
        read(x, h - 1 - y, 1, 1, GL_BGRA, GL_UNSIGNED_BYTE, &pixel);
        return pixel & 0xffffffu;
    };
    for (int scale : {1, 2, 1}) {
        int sw = w / scale, sh = h / scale;
        std::vector<uint32_t> pixels(sw * size_t(sh), 0x112233);
        std::fill_n(pixels.data(), sw * size_t(sh / 2), 0x005599);
        gl.draw(pixels.data(), sw, sh, false);
        assert(gl.render(pixels.data(), sw, sh, true));
        assert(sample(w / 2, 10) == 0x005599 && sample(w / 2, h - 10) == 0x112233);
    }
    std::vector<uint32_t> field(size_t(w) * h, 0x646464);
    int c = w * 50 + 50;
    field[c - 1] = 0x808080;
    assert(gl.render(field.data(), w, h, false));
    assert(sample(50, 50) == 0x646464);
    // A shallow slope with enough headroom to sharpen the middle value.
    field[c] = 0x686868;
    assert(gl.render(field.data(), w, h, true));
    auto filtered = sample(50, 50);
    assert(filtered < 0x686868 && filtered >= 0x646464);
    field[c] |= 0xff000000;
    assert(gl.render(field.data(), w, h, true));
    assert(sample(50, 50) == 0x686868);
    gl.finishMenu();
    std::puts("OpenGL scaling, orientation, edge filter and HUD protection passed");
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
