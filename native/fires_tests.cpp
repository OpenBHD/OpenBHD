#include "fires.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    auto m = load(argv[1], "BH08");
    Fires fires;
    fires.load(argv[1], m);
    assert(fires.size() == 9);
    Lifecycle life(m);
    auto source = std::find_if(m.objects.begin(), m.objects.end(),
                               [](const Object &o) { return o.id == 552; });
    assert(source != m.objects.end() && source->type == 1562);
    constexpr int w = 512, h = 384;
    std::vector<uint32_t> pixels(w * h, 0x161616);
    std::vector<float> depth(w * h);
    Raster r{w, h, 332, h * .5, pixels.data(), depth.data(),
             {m.start.x, m.start.y, m.start.z + 1.68}, {1, 0, 0}, {0, 1, 0}};
    const auto blank = pixels;
    for (int y = h / 2 + 1; y < h; ++y)
        std::fill_n(&depth[w * y], w, (y - r.horizon) / (1.68 * r.focal));
    const auto road = depth;
    fires.draw(r, .5, life);
    assert(pixels != blank && depth == road);
    auto lit = pixels;
    auto center = r.project(r.camera({source->x, source->y, source->z + 1.34}));
    assert(std::abs(center.x - 132) < 2);
    auto flame = pixels[int(center.y) * w + int(center.x)];
    assert((flame >> 16) > 150 && ((flame >> 8) & 255) > 100);
    auto ground = pixels[209 * w + 132];
    assert((ground >> 16) > (ground & 255) && (ground & 255) > 22);
    pixels = blank;
    fires.draw(r, .5, life);
    assert(pixels == lit);
    pixels = blank;
    fires.draw(r, .76, life);
    assert(pixels != lit && pixels != blank);
    pixels = blank;
    std::fill(depth.begin(), depth.end(), .5f);
    fires.draw(r, .5, life);
    assert(pixels == blank);
    depth = road;
    assert(life.kill(552));
    fires.draw(r, .5, life);
    assert(pixels == blank);
    fires.load(argv[1], load(argv[1], "BH18"));
    assert(fires.size() == 14);
    fires.load(argv[1], load(argv[1], "BH06"));
    assert(!fires.size());
    std::cout << "Bonfire checks passed\n";
}
