#include "display_options.hpp"
#include <cassert>
#include <iostream>

int main() {
    bhd::DisplayOptions settings;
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
    std::cout << "Display sizes and aspect ratios passed\n";
}
