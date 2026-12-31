#include "display_options.hpp"
#include "supersample.hpp"
#include <climits>
#include <cassert>
#include <iostream>

int main() {
    bhd::DisplayOptions settings;
    assert(settings.sampleSide == 1);
    using namespace bhd::ssaa;
    assert(fits(1920, 1080, 2) && fits(1280, 720, 3) && fits(960, 540, 4));
    assert(!fits(1921, 1080, 2) && !fits(1280, 721, 3) && !fits(961, 540, 4));
    assert(!fits(INT_MAX, 1, 4) && !fits(1, INT_MAX, 3) && !fits(1, 1, INT_MAX));
    assert(!fits(1280, 720, 1) && !fits(0, 1, 2) && !fits(1, -1, 2));
    for (int side : {2, 3, 4}) {
        // Odd dimensions catch a resolve that mixes adjacent rows or blocks.
        std::vector<uint32_t> image(std::size_t(17) * 17 * side * side);
        for (int i = 0; i < int(image.size()); ++i) {
            int x = (i % (17 * side)) / side, y = i / (17 * side * side);
            unsigned n = (17 * y + x) & 255;
            image[i] = (n << 16) | ((255 - n) << 8) | 64;
        }
        resolve(image, 17, 17, side);
        assert(image.size() == 289);
        for (unsigned i = 0; i < image.size(); ++i) {
            unsigned n = i & 255;
            assert(image[i] == ((n << 16) | ((255 - n) << 8) | 64));
        }
    }
    std::vector<uint32_t> edge{0, 0xffffff, 0xffffff, 0};
    resolve(edge, 1, 1, 2);
    assert(edge.size() == 1 && edge[0] == 0xbcbcbc);
    bool rejected = false;
    try { resolve(edge, 1, 1, 4); }
    catch (const std::invalid_argument &) { rejected = true; }
    assert(rejected);
    assert(settings.rawInput && settings.magnifyNight);
    auto automatic = settings.renderSize(3840, 2160);
    assert(automatic.w == 1920 && automatic.h == 1080);
    settings.preset = 7;
    auto native = settings.renderSize(3840, 2160);
    assert(native.w == 3840 && native.h == 2160);
    settings.preset = 4;
    auto wide = settings.renderSize(3440, 1440);
    assert(wide.w == 2580 && wide.h == 1080);
    auto classic = settings.renderSize(1024, 768);
    assert(classic.w == 1024 && classic.h == 768);
    for (int i = 0; i < int(settings.lines.size()); ++i) {
        settings.preset = i;
        for (int w : {1024, 1365, 1920, 2560, 3440, 5120, 7680, 12000}) {
            for (int h : {540, 768, 900, 1080, 1440, 2160, 4320}) {
                auto size = settings.renderSize(w, h);
                assert(size.w > 0 && size.w <= w && size.w <= 7680);
                assert(size.h > 0 && size.h <= h);
                int error = size.w * h - size.h * w;
                assert(error * 2 <= std::max(w, h) && -error * 2 <= std::max(w, h));
            }
        }
    }
    std::cout << "Display sizes, aspect ratios and SSAA passed\n";
}
