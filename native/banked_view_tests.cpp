#include "banked_view.hpp"
#include <cassert>
using namespace bhd;
struct View {
    int w, h, rightBound;
    uint32_t *pixels;
    float *depth;
    double horizon;
};
int main() {
    BankedView bank;
    auto draw = [](int w, int h, double, uint32_t *dst, float *depth) {
        for (int i = 0; i < w * h; ++i) {
            dst[i] = i % w < w / 2 ? 0x220022 : 0xee00ee;
            depth[i] = i % w < w / 2 ? 1.f : 2.f;
        }
        return View{w, h, w, dst, depth, h * .5 + 7};
    };
    for (int w : {1, 31, 48, 113, 256}) {
        int h = w == 1 ? 1 : 48;
        std::vector<uint32_t> rgb(std::size_t(w) * h);
        std::vector<float> z(std::size_t(w) * h);
        for (int degrees = -360; degrees <= 360; degrees += 3) {
            auto view = bank.render(w, h, 30, rgb.data(), z.data(),
                                    degrees * .017453292519943295, draw);
            assert(view.w == w && view.h == h && view.horizon == h * .5 + 7);
            assert(view.rightBound == w && view.pixels == rgb.data() && view.depth == z.data());
            for (int i = 0; i < w * h; ++i) {
                assert(rgb[i] >= 0x220022 && rgb[i] <= 0xee00ee);
                assert(z[i] == 1 || z[i] == 2);
                if (w % 2 == 0 && std::abs(degrees) == 90 && std::abs(i / w - h / 2) > 1)
                    assert((z[i] == 1) == ((i / w < h / 2) == (degrees > 0)));
            }
        }
    }
}
