#include "grass.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

static void convoy(const Terrain &t, const Grass &grass) {
    // Terrain cell 2 repeats 1024 m to the west, the mission road does not.
    assert(t.index(1614, 186) == t.index(590, 186));
    assert(foliage::painted(t.tiles, 1614, -186));
    assert(!foliage::painted(t.tiles, 590, -186));
    // At 40 seconds the cell centre is between tyre marks.
    assert(t.tiles.color(1670, -194, 0x1000000) == 0x1000000);
    assert(foliage::painted(t.tiles, 1670, -194));

    constexpr int w = 320, h = 240;
    std::vector<uint32_t> pixels(w * h);
    std::vector<float> depth(w * h);
    for (bool enhanced : {false, true}) {
        std::fill(depth.begin(), depth.end(), 0);
        // 30 seconds along the convoy route. Look east across the tracks.
        Raster r{
            w,          h,        160, 89, pixels.data(), depth.data(), {1612.41, -185.34, 33.21},
            {0, -1, 0}, {1, 0, 0}};
        grass.draw(t, r, enhanced);
        int cover = 0, nearTrack = 0;
        for (int n = 0; n < w * h; ++n) {
            if (depth[n] <= 0)
                continue;
            ++cover;
            if (depth[n] > 1.f / 12.f && std::abs(n % w - w / 2) < w / 8)
                ++nearTrack;
        }
        // Retain visible roadside foliage while keeping at least 98% of
        // its pixels outside the near sight line down the lane.
        assert(cover > 100 && nearTrack * 50 < cover);
    }
}

int main(int argc, char **argv) {
    Bytes data(128);
    data[0] = 10;
    data[2] = 1;
    data[3] = 8;
    data[8] = data[10] = 255;
    data[65] = data[67] = 1;
    for (int y = 0; y < 256; ++y)
        data.insert(data.end(), {255, 253, 255, 253, 255, 253, 255, 253, 196, uint8_t(y)});
    auto valid = foliage::indices(data);
    assert(valid.size() == 65536 && valid[0] == 253 && valid[255] == 0 && valid.back() == 255);
    data[136] = 197;
    assert(foliage::indices(data).empty());
    data[136] = 196;
    data.pop_back();
    assert(foliage::indices(data).empty());

    // A vertical card over a flat terrain. Verify alpha rejection, terrain tint,
    // column boundaries and occlusion before loading the optional game data.
    constexpr int width = 64, height = 64;
    std::vector<uint32_t> pixels(width * height, 0);
    std::vector<float> depth(width * height, 0);
    Raster r{width, height, 32, 32, pixels.data(), depth.data(), {0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
    r.leftBound = 32;
    r.rightBound = 36;
    Terrain t;
    foliage::Patch patch;
    patch.cards.push_back({{{-1, 4, 0}, 2, 0}, {{1, 4, 0}, 2, 1}, 0, 1});
    patch.texture.assign(256 * 512, 0xffffff);
    size_t center = width * 32 + 32;
    depth[center + 1] = 1;
    patch.draw(r, t, 0, 0, 1);
    assert(pixels[center] && !pixels[center - 1] && !pixels[center + 4] && !pixels[center + 1]);
    assert(pixels[center - width * 5] > pixels[center + width * 5]);
    assert(depth[center] == .25f && depth[center + 1] == 1);
    patch.texture.assign(256 * 512, 0x1000000);
    std::fill(depth.begin(), depth.end(), 0);
    patch.draw(r, t, 0, 0, 1);
    assert(std::all_of(depth.begin(), depth.end(), [](float v) { return v == 0; }));

    // The enhanced pass keeps real roots on visible alpha runs, remains
    // deterministic when split into columns and respects existing depth.
    patch.findRoots();
    assert(patch.roots.empty());
    for (int i = 0; i < 256; ++i)
        if (i % 16 < 5)
            patch.texture[510 * 256 + i] = 0x72a640;
    patch.findRoots();
    assert(patch.roots.size() == 16);
    r.leftBound = 0;
    r.rightBound = width;
    r.focal = 80;
    std::fill(pixels.begin(), pixels.end(), 0);
    patch.blades(r, t, 0, 0, 1);
    assert(std::count_if(depth.begin(), depth.end(), [](float d) { return d > 0; }) > 0);
    auto reference = pixels;
    auto referenceDepth = depth;
    std::fill(pixels.begin(), pixels.end(), 0);
    std::fill(depth.begin(), depth.end(), 0);
    for (int i = 0; i < width; i += 8) {
        r.leftBound = i;
        r.rightBound = i + 8;
        patch.blades(r, t, 0, 0, 1);
    }
    assert(reference == pixels && depth == referenceDepth);
    std::fill(pixels.begin(), pixels.end(), 0);
    std::fill(depth.begin(), depth.end(), 1);
    r.leftBound = 0;
    patch.blades(r, t, 0, 0, 1);
    assert(std::all_of(pixels.begin(), pixels.end(), [](uint32_t v) { return v == 0; }));
    std::fill(depth.begin(), depth.end(), 0);
    r.focal = 32;

    Grass grass;
    if (argc > 1) {
        for (const auto &code : catalog(argv[1])) {
            auto m = load(argv[1], code);
            grass.load(argv[1], m);
            std::cout << code << " foliage types " << grass.size() << '\n';
            if (code == "BH01" || code == "TS01")
                assert(grass.size() == 3);
            if (code == "TS03" || code == "TS04" || code == "TS08")
                assert(grass.size() == 2);
            if (code == "BH01")
                convoy(loadTerrain(argv[1], m), grass);
            if (code == "TS03") {
                auto river = loadTerrain(argv[1], m);
                const auto &start = m.start;
                double yaw = start.heading * 0.017453292519943295;
                r.eye = {start.x, start.y, start.z + 1.68};
                r.forward = {std::sin(yaw), std::cos(yaw), 0};
                r.right = {r.forward.y, -r.forward.x, 0};
                r.leftBound = 0;
                r.rightBound = width;
                std::fill(pixels.begin(), pixels.end(), 0);
                grass.draw(river, r);
                auto expected = pixels;
                auto expectedDepth = depth;
                assert(std::count_if(depth.begin(), depth.end(), [](float v) { return v > 0; }) >
                       0);
                std::fill(pixels.begin(), pixels.end(), 0);
                std::fill(depth.begin(), depth.end(), 0);
                for (int col = 0; col < width; col += 8) {
                    r.leftBound = col;
                    r.rightBound = col + 8;
                    grass.draw(river, r);
                }
                assert(pixels == expected && depth == expectedDepth);

                // Move from the centre of the river onto its planted bank.
                r.eye.x -= 16;
                r.eye.z = river.surface(r.eye.x, r.eye.y) + 1.68;
                auto frame = [&](bool enhanced, int span) {
                    std::fill(pixels.begin(), pixels.end(), 0);
                    std::fill(depth.begin(), depth.end(), 0);
                    for (int col = 0; col < width; col += span) {
                        r.leftBound = col;
                        r.rightBound = col + span;
                        grass.draw(river, r, enhanced);
                    }
                    return std::make_pair(pixels, depth);
                };
                auto classic = frame(false, width);
                auto detailed = frame(true, width);
                assert(classic != detailed);
                assert(detailed == frame(true, 8));
            }
            if (code == "BH10")
                assert(grass.size() == 1);
            if (code == "BH18" || code == "TS11")
                assert(grass.size() == 0);
        }
    }
}
