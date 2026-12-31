#include "occlusion.hpp"
#include <cassert>

using namespace bhd;
int main() {
    constexpr int w = 127, h = 91;
    constexpr uint32_t base = 0x8075bfe3;
    std::vector<uint32_t> pixels(w * h, base);
    std::vector<float> depth(w * h, 0);
    Raster r{w, h, 105, 45, pixels.data(), depth.data(), {}, {}, {}};
    auto render = [&]() {
        auto before = depth;
        std::fill(pixels.begin(), pixels.end(), base);
        ambientOcclusion(r);
        assert(depth == before);
    };
    auto unchanged = [&]() {
        render();
        for (auto c : pixels)
            assert(c == base);
    };
    ambientOcclusion({});
    unchanged();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            depth[y * w + x] = .2f + .001f * x + .0003f * y;
    unchanged(); // an inclined plane cannot occlude itself
    auto slab = [&](float front) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                depth[y * w + x] = x >= 47 && x <= 80 && y >= 15 && y <= 80 ? front : .25f;
    };
    slab(.5f);
    unchanged(); // two metres of separation, outside contact range
    slab(1.f / 3.65f);
    render();
    int shaded = 0;
    for (int i = 0; i < w * h; ++i) {
        auto c = pixels[i];
        if (c == base)
            continue;
        ++shaded;
        assert(depth[i] == .25f && i % w >= 20 && i % w < 108);
        assert((c >> 24) == (base >> 24));
        for (int shift : {0, 8, 16}) {
            auto channel = (c >> shift) & 255;
            auto original = (base >> shift) & 255;
            assert(channel <= original && channel >= original * .70);
        }
    }
    assert(shaded > 50);
    auto first = pixels;
    render();
    assert(pixels == first);
    slab(.25f);
    unchanged(); // cached samples must not carry over from the previous frame
}
