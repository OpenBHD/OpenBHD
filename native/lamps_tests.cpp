#include "lamps.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

int main(int argc, char **argv) {
    World world;
    Instance pole{};
    pole.type = 2116;
    pole.position = {1.9037, 19.9988, -5.0626};
    pole.c = 1;
    world.objects.push_back(pole);
    Lamps lamps;
    lamps.load(world);
    assert(lamps.size() == 1);
    constexpr uint32_t black = 0x161616;
    constexpr int w = 160, h = 120, center = (h / 2) * w + w / 2;
    std::vector<uint32_t> pixels(w * h, black);
    std::vector<float> depth(w * h, .05f);
    Raster r{w, h, 100, h / 2., pixels.data(), depth.data(), {}, {1, 0, 0}, {0, 1, 0}};
    auto blank = pixels;
    auto saved = depth;
    lamps.draw(r, false);
    assert(blank == pixels && saved == depth);
    lamps.draw(r, true);
    assert(saved == depth);
    assert(pixels[center] > 0xb0b0b0);
    assert((pixels[center] >> 16) > (pixels[center] & 255));
    assert(pixels[center + w * 24] > pixels[center + w * 42]);
    assert(pixels[center + w * 42] > black);
    assert(pixels[center + w * 58] == black);
    assert(pixels[center - w * 24] == black);
    pixels = blank;
    depth[center] = 1;
    lamps.draw(r);
    assert(blank == pixels);
    std::fill(depth.begin(), depth.end(), 0);
    depth[center + 2] = 1;
    lamps.draw(r);
    assert(pixels[center] > black && pixels[center] < 0x505050);
    assert(pixels[center + 2] == black);
    pixels = blank;
    depth = saved;
    r.forward = {0, -1, 0};
    lamps.draw(r);
    assert(pixels == blank);
    r.forward = {0, 1, 0};
    r.clipHeight = 1;
    lamps.draw(r);
    assert(pixels == blank);
    r.clipHeight = -INFINITY;
    Lighting day(WacRuntime::Weather{});
    std::fill_n(day.gain, 3, 1.);
    r.lighting = &day;
    lamps.draw(r);
    assert(pixels == blank);
    r.lighting = nullptr;
    auto &fixture = world.objects[0];
    fixture.type = 1436;
    lamps.load(world);
    assert(lamps.size() == 0);
    lamps.draw(r);
    assert(pixels == blank);
    fixture.type = 2116;
    lamps.load(world);
    depth[center + w * 25] = 1.f / 16;
    lamps.draw(r);
    assert(pixels[center] > 0xb0b0b0);
    assert(pixels[center + w * 25] > black);
    pixels = blank;
    depth = saved;
    fixture.type = 6323;
    fixture.position = {.42355, 20.00785, -3.4351};
    fixture.c = 0;
    fixture.s = 1;
    lamps.load(world);
    assert(lamps.size() == 1);
    lamps.draw(r);
    assert(pixels[center] > 0xa0a0a0);
    // TS07 cinmap faces left and down. A wall at equal depth
    // catches light on that side only. Turning the fixture reverses it.
    fixture.type = 2107;
    for (int side : {-1, 1}) {
        fixture.c = -side;
        fixture.s = 0;
        fixture.position = {side * .919, 20 - side * .7397, -2.8914};
        lamps.load(world);
        pixels = blank;
        depth = saved;
        lamps.draw(r);
        assert(depth == saved);
        auto lit = pixels[center + w * 12 + side * 20];
        assert((lit & 255) > (black & 255) + 15);
        assert((lit & 255) == (lit >> 16));
        assert(pixels[center + w * 12 - side * 20] == black);
        // The support can catch the soft halo but stays outside the beam.
        assert((pixels[center + w * 4] & 255) < (black & 255) + 10);
        assert(pixels[center] > 0x808080 && pixels[center] < 0xb0b0b0);
    }
    fixture.visible = false;
    lamps.load(world);
    assert(!lamps.size());
    fixture.visible = true;
    fixture.type = 4306;
    lamps.load(world);
    assert(!lamps.size());
    if (argc > 1) {
        for (const auto &[code, count] : {std::pair{"BH00", 3u}, {"BH04", 1u}, {"BH08", 1u},
                                          {"TS07", 2u}, {"TS08", 69u}}) {
            auto mission = load(argv[1], code);
            lamps.load(loadWorld(argv[1], mission));
            std::cout << code << " light sources: " << lamps.size() << '\n';
            assert(lamps.size() == count);
        }
    }
}
