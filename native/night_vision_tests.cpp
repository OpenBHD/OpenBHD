#include "night_vision.hpp"
#include <cassert>

int main() {
    using bhd::NightVision;
    NightVision nv;
    std::vector<float> depth{0, 1, 0, 1, 1};
    nv.remember(depth, 5, 1);
    depth[2] = 1; // Weapon drawn over sky after world pass.
    depth[3] = 0; // Cleared world depth must not turn a wall into sky.
    uint32_t pixels[]{0x141414, 0x141414, 0x141414, 0x141414, 0x141414};
    nv.finish(pixels, depth);
    assert(((pixels[0] >> 8) & 255) == 89);
    assert(((pixels[1] >> 8) & 255) == 174);
    assert(pixels[1] == pixels[2] && pixels[2] == pixels[3]);
    depth.assign(31 * 23, 1);
    std::vector<uint32_t> frame(depth.size(), 0);
    frame[11 * 31 + 15] = 0xffffff;
    nv.remember(depth, 31, 23);
    nv.finish(frame.data(), depth);
    assert(frame[11 * 31 + 15] == 0xffffff);
    assert(frame[11 * 31 + 17] > frame[0]);
    frame.assign(20, 0);
    depth.assign(20, 0);
    nv.remember(depth, 4, 5);
    nv.finish(frame.data(), depth);
    for (auto c : frame)
        assert(c == NightVision::phosphor(0, true));
    for (bool sky : {false, true}) {
        uint32_t last = 0;
        for (int i = 0; i < 256; ++i) {
            auto c = NightVision::phosphor(i, sky);
            assert((c & 255) == c >> 16);
            assert((c & 255) <= ((c >> 8) & 255));
            for (int shift : {0, 8, 16})
                assert(((c >> shift) & 255) >= ((last >> shift) & 255));
            last = c;
        }
    }
}
