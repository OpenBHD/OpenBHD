#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace bhd::ssaa {
// A single 3840 by 2160 frame holds 31.64 MiB of color samples. Keep the
// same sample budget for ultrawide outputs and bound each dimension too.
inline bool fits(int w, int h, int side) {
    if (side < 2 || side > 4 || w <= 0 || h <= 0 || w > 7680 / side || h > 4320 / side)
        return false;
    return w * h * side * side <= 3840 * 2160;
}

// Present RGB values are display encoded. Convert before the box average
// so a thin white line over black retains its brightness after filtering.
struct Transfer {
    std::array<uint16_t, 256> linear{};
    std::array<uint8_t, 65536> srgb{};
    Transfer() {
        for (size_t i = 0; i < linear.size(); ++i) {
            double c = double(i) / 255;
            double v = c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4);
            linear[i] = uint16_t(v * 65535 + .5);
        }
        for (size_t i = 0; i < srgb.size(); ++i) {
            double c = double(i) / 65535;
            double v = c <= .0031308 ? c * 12.92 : 1.055 * std::pow(c, 1. / 2.4) - .055;
            srgb[i] = uint8_t(v * 255 + .5);
        }
    }
};

// Forward traversal is safe because the destination never advances beyond
// the first sample of the current block. The HUD is composited afterwards.
inline void resolve(std::vector<uint32_t> &image, int w, int h, int side) {
    if (!fits(w, h, side) || image.size() != size_t(w) * h * side * side)
        throw std::invalid_argument("Invalid supersample dimensions");
    static const Transfer transfer;
    int stride = w * side;
    unsigned count = unsigned(side * side);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned r = 0, g = 0, b = 0;
            for (int row = 0; row < side; ++row) {
                auto *src = image.data() + (y * side + row) * stride + x * side;
                for (int i = 0; i < side; ++i) {
                    auto c = src[i];
                    r += transfer.linear[(c >> 16) & 255];
                    g += transfer.linear[(c >> 8) & 255];
                    b += transfer.linear[c & 255];
                }
            }
            auto encode = [&](unsigned v) { return transfer.srgb[(v + count / 2) / count]; };
            image[y * w + x] = (encode(r) << 16) | (encode(g) << 8) | encode(b);
        }
    }
    image.resize(size_t(w) * h);
}
} // namespace bhd::ssaa
