#include "carriage.hpp"
#include "fastrope.hpp"
#include <cassert>
#include <iostream>
#include <set>

using namespace bhd;

int main(int argc, char **argv) {
    FastRope rope;
    constexpr int w = 320, h = 240, center = (h / 2) * w + w / 2;
    std::vector<uint32_t> pixels(w * h);
    std::vector<float> depth(w * h);
    Raster r{w, h, 240, h / 2., pixels.data(), depth.data(), {}, {1, 0, 0}, {0, 1, 0}};
    Vertex top{0, 5, 2}, bottom{0, 5, -2};
    rope.draw(r, top, top, 0);
    rope.draw(r, {0, -5, 2}, {0, -5, -2}, 0);
    assert(*std::max_element(depth.begin(), depth.end()) == 0);
    depth[center] = .25f;
    rope.draw(r, top, bottom, 0);
    assert(!pixels[center] && depth[center] == .25f);
    assert(depth[center + 1] > .2 && depth[center + 1] < .203);
    assert(!pixels[center + 3] && !pixels[center - 3]);
    assert(pixels[center - 95 * w] && pixels[center + 95 * w]);
    assert(!pixels[center - 97 * w] && !pixels[center + 97 * w]);
    std::fill(depth.begin(), depth.end(), 0);
    std::fill(pixels.begin(), pixels.end(), 0);
    rope.draw(r, {-1, 5, 2}, {1, 5, -2}, .7);
    assert(pixels[center] && pixels[center - 47 - 94 * w] && pixels[center + 47 + 94 * w]);
    assert(!pixels[center - 94 * w]);

    if (argc > 1) {
        auto controls = sockets(argv[1], "fblkhawf.3di");
        auto at = std::find_if(controls.begin(), controls.end(),
                               [](const Socket &s) { return s.name == "attach"; });
        assert(at != controls.end());
        Instance v{};
        v.position = {17, 22, 15};
        v.s = 1;
        v.cr = std::cos(.1);
        v.sr = std::sin(.1);
        auto diff = FastRope::anchor(v) - v.point(at->position);
        assert(dot(diff, diff) < 1.e-12);
        MaterialLoad materials(true);
        rope.load(argv[1]);
        Lighting light(WacRuntime::Weather{});
        for (auto lighting : {static_cast<Lighting *>(nullptr), &light}) {
            r.lighting = lighting;
            std::fill(depth.begin(), depth.end(), 0);
            std::fill(pixels.begin(), pixels.end(), 0);
            rope.draw(r, top, bottom, .5);
            assert(pixels[center]);
            std::set<uint32_t> colors(pixels.begin(), pixels.end());
            assert(colors.size() > 12);
        }
    }
    std::cout << "Fast rope placement and depth passed\n";
}
