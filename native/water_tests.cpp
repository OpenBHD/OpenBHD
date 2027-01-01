#include "water.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace bhd;

static void retail(const std::filesystem::path &root) {
    int checked = 0;
    bool sabre = false;
    for (const auto &code : catalog(root)) {
        auto m = load(root, code);
        auto t = loadTerrain(root, m);
        sabre |= code.substr(0, 2) == "TS";
        assert(m.start.z >= t.water);
        auto vessel = [&](int id, double tolerance) {
            auto it = std::find_if(m.objects.begin(), m.objects.end(),
                                   [id](const Object &o) { return o.id == id; });
            assert(it != m.objects.end());
            assert(t.height(it->x, it->y) < t.water);
            assert(std::abs(it->z - t.water) < tolerance);
        };
        if (code == "BH02") {
            assert(m.waterLevel == 55 && t.water == 27.5);
            vessel(746, .01);
        } else if (code == "BH03") {
            assert(m.waterLevel == 50 && t.water == 25);
            vessel(160, .55);
        } else if (code == "BH15") {
            assert(m.waterLevel == 0 && t.water == 33);
            vessel(199, .11);
        } else if (code == "TS03") {
            assert(m.waterLevel == 13 && t.water == 6.5);
            assert(t.height(m.start.x, m.start.y) < t.water);
            assert(t.surface(m.start.x, m.start.y) == t.water);
        } else if (code == "TS08") {
            assert(m.waterLevel == 35 && t.water == 17.5);
            vessel(2214, .04);
        } else {
            continue;
        }
        ++checked;
    }
    assert(checked == (sabre ? 5 : 3));
}

static void coverage() {
    ReflectionCoverage mask;
    Raster mirror{161, 101, 80, 50., nullptr, nullptr, {}, {}, {}};
    auto point = [](int x, int y) { return Vertex{x - 80.5, y - 50., 80}; };
    assert(mask.visible(mirror, point(0, 0), 1));
    for (int x = 0; x < mirror.w; ++x) {
        for (int y : {0, 17, 82, 100}) {
            mask.build(mirror.w, mirror.h, {{1, x + .75f, y + .5f, 0, 0, 0, 0, 0}});
            for (int dx : {0, 1})
                for (int dy : {0, 1})
                    assert(mask.visible(mirror, point(std::min(160, x + dx), std::min(100, y + dy)), 0));
        }
    }
    mask.build(161, 101, {{1, -15, 123, 0, 0, 0, 0, 0}, {0, 80, 50, 0, 0, 0, 0, 0}});
    assert(mask.visible(mirror, point(0, 100), 0));
    assert(!mask.visible(mirror, point(80, 50), 1));
    assert(mask.visible(mirror, {0, 0, .01}, 1));
    mask.build(161, 101, {});
    assert(!mask.visible(mirror, point(0, 100), 0));
}

static void reflection() {
    Terrain t;
    t.water = 4;
    Player p(Object{});
    p.z = 4;
    WacRuntime::Weather weather;
    Sky sky;
    Water water;
    constexpr int w = 321, h = 201;
    auto run = [&](double time, bool object, bool submerged) {
        std::vector<float> depth(w * h);
        std::vector<uint32_t> pixels(w * h);
        auto wet = water.begin(t.water, w, h);
        groundFrame(t, p, w, h, pixels.data(), 100., 170., depth.data(), weather, &sky, time, wet);
        auto original = pixels;
        int pier = 170 * w + 160;
        assert(wet[pier] > 0);
        depth[pier] = 2;
        pixels[pier] = 0xab7194;
        auto stored = depth;
        Raster eye{w, h, 170, 100, pixels.data(), depth.data(), {0, 0, 5.68}, {1, 0, 0}, {0, 1, 0}};
        int calls = 0;
        water.draw(t, p, eye, weather, sky, time, [&](Raster &r) {
            ++calls;
            assert(std::abs(r.eye.z - 2.32) < .0001);
            double z = submerged ? 2.5 : 4.;
            if (object)
                r.draw({{-2, 8, z}, {2, 8, z}, {0, 8, z + 1.45}, 0xff0000, -1});
        });
        assert(calls == 1 && stored == depth && pixels[pier] == 0xab7194);
        assert(std::equal(original.begin(), original.begin() + w * 100, pixels.begin()));
        return pixels;
    };
    auto bare = run(0, false, false), red = run(0, true, false);
    assert(bare == run(0, true, true));
    assert(bare != red && red == run(0, true, false) && red != run(.3, true, false));
    std::vector<float> z(w * h, .1f);
    std::vector<uint32_t> submerged(w * h, 0xffffff);
    Raster camera{w, h, 170, 100, submerged.data(), z.data(), {0, 0, 3.8}, {1, 0, 0}, {0, 1, 0}};
    z.back() = 2;
    water.draw(t, p, camera, weather, sky, 0, [](Raster &) { assert(false); });
    assert(submerged.back() > submerged[w * h - 2] && submerged.back() != 0xffffff);
    assert(!water.begin(0, w, h));
}
int main(int argc, char **argv) {
    coverage();
    reflection();
    Terrain sea;
    sea.water = 4;
    Current wash;
    wash.advance(sea, 0, 0, 0);
    wash.rotor({0, 0, 40}, 8, 4, .05);
    assert(wash.sample(11.25, 0).foam == 0);
    for (int i = 0; i < 10; i++) {
        wash.rotor({0, 0, 20}, 8, 4, .05);
        wash.advance(sea, 0, 0, .05);
    }
    assert(wash.sample(11.25, 0).foam > .65 && wash.sample(-11.25, 0).foam > .65);
    assert(wash.sample(0, 0).height < 0 && wash.sample(0, 0).foam == 0);
    assert(wash.sample(14, 0).foam == 0);
    for (int i = 0; i < 60; i++)
        wash.advance(sea, 0, 0, .05);
    assert(wash.sample(11.25, 0).foam < .04);
    wash.rotor({110, 0, 20}, 8, 4, .05);
    assert(wash.surfaceFoam(121.36, 0, 0, 0) > .5);
    assert(wash.surfaceFoam(110, 0, 0, 0) == 0);
    double aeration = 0;
    wash.surfaceFoam(110, 0, 0, 0, &aeration);
    assert(aeration == 0);
    wash.surfaceFoam(118, 0, 0, 0, &aeration);
    assert(aeration > .5);
    assert(wash.surfaceFoam(15.5, 0, 1, 0) == 0);
    wash.advance(sea, 0, 0, .05);
    assert(wash.surfaceFoam(121.36, 0, 0, 0) == 0);
    assert(waterHeight(55, 20) == 27.5);
    assert(waterHeight(0, 66) == 33);
    assert(waterHeight(0, 0) == 0);
    assert(waterHeight(-1, 0) == 0);
    assert(waterHeight(512, 0) == 0);
    assert(waterHeight(0, std::numeric_limits<double>::quiet_NaN()) == 0);
    if (argc > 1)
        retail(argv[1]);
    std::cout << "Water height checks passed\n";
}
