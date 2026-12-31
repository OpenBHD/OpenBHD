#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace bhd {
struct DisplayOptions {
    // A vertical resolution preserves the monitor aspect, including ultrawide.
    static constexpr std::array<int, 8> lines{0, 540, 720, 900, 1080, 1440, 2160, -1};
    int preset = 0;
    bool borderless = false;
    bool rawInput = true;
    bool magnifyNight = true;
    int sensitivity = 100;
    int sampleSide = 1;

    struct Size { int w, h; };
    Size renderSize(int w, int h) const {
        if (w <= 0 || h <= 0) return {0, 0};
        int target = lines.at(preset);
        if (target == 0) target = w > 1920 ? (h + 1) / 2 : h;
        if (target < 0) target = h;
        int rows = std::min({h, target, 4320});
        int cols = int((int64_t(w) * rows + h / 2) / h);
        if (cols > 7680) {
            cols = 7680;
            rows = int((int64_t(h) * cols + w / 2) / w);
        }
        return {std::max(1, cols), std::max(1, rows)};
    }
};
} // namespace bhd
