#include "mission_fx.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    MissionFx fx;
    Impact impact;
    // BH15 has no named particle effects. The ammo supplies the sprite.
    fx.load(argv[1], load(argv[1], "BH15"));
    constexpr int width = 320, height = 180;
    std::vector<uint32_t> frame(width * height, 0x181818);
    std::vector<float> z(width * height);
    Raster camera{width, height, 150, height * .5, frame.data(), z.data(),
                  {0, -12, 1}, {1, 0, 0}, {0, 1, 0}};
    const auto blankFrame = frame;
    fx.flashbang(0, {0, 0, 1});
    fx.draw(camera, .05);
    assert(frame != blankFrame);
    fx.step(.25, {}, impact);
    assert(!fx.size());
    frame = blankFrame;
    fx.smokeGrenade(1, {0, 0, 0});
    fx.draw(camera, 3);
    assert(frame != blankFrame);
    fx.step(30, {}, impact);
    assert(!fx.size());
    auto test = [&](const std::string &code, int id, const std::string &name) {
        auto m = load(argv[1], code);
        auto it = std::find_if(m.objects.begin(), m.objects.end(), [&](const Object &o) {
            return o.type == 6088 && o.effectName == name && (!id || o.waypoint == id);
        });
        assert(it != m.objects.end());
        id = it->waypoint;
        fx.load(argv[1], m);
        assert(!fx.size());
        fx.step(0, {0, -1, 256, 65535}, impact);
        assert(!fx.size());
        constexpr int w = 640, h = 360;
        std::vector<uint32_t> pixels(w * h, 0x181818);
        std::vector<float> depth(w * h);
        Raster r{w, h, 300, h * .5, pixels.data(), depth.data(),
                 {it->x, it->y - 20, it->z + 1}, {1, 0, 0}, {0, 1, 0}};
        auto blank = pixels;
        auto draw = [&](double at) {
            pixels = blank;
            fx.draw(r, at);
            return pixels;
        };
        assert(draw(.5) == blank);
        fx.step(.1, {id}, impact);
        assert(fx.size() == 1);
        auto onset = draw(.35);
        assert(onset != blank && draw(.35) == onset && draw(.6) != onset);
        assert(std::all_of(depth.begin(), depth.end(), [](float z) { return z == 0; }));
        r.focal *= 2;
        auto zoomed = draw(.35);
        assert(zoomed != onset && zoomed != blank);
        std::fill(depth.begin(), depth.end(), .5f);
        assert(draw(.35) == blank);
        fx.step(.4, {id}, impact);
        assert(fx.size() == 2);
        fx.step(64, {}, impact);
        assert(!fx.size());
        fx.step(65, std::vector<int>(1000, id), impact);
        assert(fx.size() == 64);
        auto duplicate = *it;
        m.objects.push_back(duplicate);
        fx.load(argv[1], m);
        fx.step(0, {id}, impact);
        assert(!fx.size());
        std::cout << code << " target " << id << " " << name << " passed\n";
    };
    test("BH18", 21, "Effect_HazeWhiteXXLFlat");
    test("TS10", 2, "Effect_FragGrndDirt");
    test("BH02", 0, "effect_waterexp");
}
