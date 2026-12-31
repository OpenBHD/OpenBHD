#include "terrain.hpp"
#include "scene.hpp"
#include "shadows.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;
static void orientation() {
    // One asymmetric square repeated with each orientation, plus a
    // translucent second layer over the last square.
    Bytes image(18 + 256 * 512 * 4);
    image[2] = 2;
    image[13] = 1;
    image[15] = 2;
    image[16] = 32;
    image[17] = 8;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            auto p = image.data() + 18 + ((511 - y) * 256 + x) * 4;
            p[0] = x;
            p[1] = y;
            p[3] = 255;
            p[64 * 4 + 2] = 255;
            p[64 * 4 + 3] = 128;
        }
    Bytes list{'0', 'l', 'i', 't', 9, 0, 0, 0, 124};
    list.resize(124);
    for (int i = 0; i <= 8; i++) {
        auto p = list.data() + 16 + i * 12;
        p[2] = 16 * std::min(i, 7);
        p[8] = i / 8;
        p[9] = i % 8;
    }
    auto tiles = GroundTiles::load(list, image);
    const unsigned x[] = {4, 59, 4, 59, 55, 8, 55, 8};
    const unsigned y[] = {8, 8, 55, 55, 4, 4, 59, 59};
    for (int i = 0; i < 8; ++i) {
        auto sample = tiles.color(i * 16 + 1.125, -2.125, 0xffffff);
        assert((sample & 255) == (i == 7 ? 4 : x[i]));
        assert(((sample >> 8) & 255) == (i == 7 ? 29 : y[i]));
        assert((sample >> 16) == (i == 7 ? 128u : 0u));
    }
    assert(tiles.color(0, 0, 1) == 0 && tiles.color(16, 0, 1) == 63);
    assert(tiles.color(1.25, -2.25, 1) == 0x0905);
    assert(tiles.color(128, 0, 1) == 1 && tiles.color(0, -16, 1) == 1);
    auto invalid = [&]() {
        try {
            GroundTiles::load(list, image);
        } catch (const std::runtime_error &) {
            return true;
        }
        return false;
    };
    list[24] = 32;
    assert(invalid());
    list[24] = 0;
    list[25] = 8;
    assert(invalid());
    list[25] = 0;
    image.pop_back();
    assert(invalid());
    list.pop_back();
    image.push_back(0);
    assert(invalid());
}
static void groundLighting() {
    Terrain t;
    t.side = 1;
    t.sectors = {1};
    t.hasColor = true;
    t.colors.resize(1024 * 1024, 0x808080);
    Player p(Object{});
    WacRuntime::Weather w;
    w.sky = {85, 85, 95};
    w.sun = {128, 126, 100};
    w.ground = {42, 35, 20};
    auto render = [&](bool enhanced = false, bool reflection = false) {
        std::vector<uint32_t> out(240);
        groundFrame(t, p, 1, 240, out.data(), 20., 200., nullptr, w, nullptr, 0, nullptr,
                    reflection, nullptr, enhanced);
        return out;
    };
    auto day = render();
    // Flat grey terrain with the Day5 colours and the existing slope bias.
    assert(day[200] == 0xaeaca5);
    auto enhanced = render(true);
    assert(enhanced[200] != day[200]);
    auto reflected = render(false, true);
    assert(reflected[200] == enhanced[200]);
    assert(day[20] == reflected[20]); // beyond the close lighting range
    w.ground = {0, 0, 0};
    assert(render()[200] == day[200]);
    w.sunIntensity = 0;
    auto ambient = render()[200];
    assert(ambient < day[200]);
    w.sunIntensity = 100;
    w.fogDistance = 200;
    w.fogType = 1;
    w.fog = {0, 0, 0};
    w.skyHeight = 160;
    auto hazy = render()[200];
    assert(ambient < hazy && hazy < day[200]);
    w.terrain = {0, 0, 0};
    assert(render()[200] == 0);
}
static void relief() {
    Terrain t;
    t.side = 1;
    t.hasHeight = t.hasColor = true;
    t.sectors = {1};
    t.depths.resize(1024 * 1024);
    t.colors.resize(t.depths.size(), 0x887766);
    t.detailSize = 64;
    t.detailMean = 127.5;
    for (int j = 0; j < 4096; ++j)
        t.detail.push_back(uint8_t((j * 37 + j / 64 * 59) & 255));
    constexpr int w = 160, h = 120;
    Player p(Object{});
    p.x = -1.3;
    p.y = -2.;
    WacRuntime::Weather weather;
    weather.sun = {130, 130, 130};
    std::vector<float> depth(w * h);
    auto render = [&](bool enhanced, const Shadows *shadows = nullptr) {
        std::vector<uint32_t> out(w * h);
        std::fill(depth.begin(), depth.end(), 0);
        groundFrame(t, p, w, h, out.data(), 40., 85., depth.data(), weather, nullptr, 0, nullptr,
                    false, shadows, enhanced);
        return out;
    };
    auto classic = render(false);
    auto originalDepth = depth;
    assert(!t.material && t.classic);
    assert(t.classic->contrast(0, 0, 2) == 0);
    // The same detail cannot emit light on an unlit road.
    auto initial = weather;
    weather.terrain = {0, 0, 0};
    auto dark = render(false);
    for (int y = 48; y < h; ++y)
        assert(dark[y * w + 80] == 0);
    weather = initial;
    auto enhanced = render(true);
    auto enhancedDepth = depth;
    assert(enhanced != classic && depth != originalDepth);
    // On flat ground reciprocal depth varies linearly, even between march steps.
    for (int y = 48; y < h; ++y)
        assert(std::abs(depth[y * w + 80] - (y + .5 - 40.) / (85 * 1.68)) < 1e-6);
    assert(render(false) == classic && depth == originalDepth);
    assert(render(true) == enhanced && depth == enhancedDepth);
    auto material = t.detailMaterial();
    assert(material && !material->empty());
    const uint32_t color = 0x786e60;
    assert(material->shade(color, -.25, -.75, .001, 3) ==
           material->shade(color, 23.75, 23.25, .001, 3));
    assert(material->shade(color, 1, 2, 64, 3) == color);
    assert(material->shade(color, 1, 2, .001, 90) == color);
    World world;
    auto mesh = std::make_shared<std::vector<Triangle>>();
    mesh->push_back({{-1, 2, -1}, {1, 2, -1}, {0, 2, 1}, 0, -1});
    world.objects.push_back({0, 0, {0, 0, 0}, 1, 0, 3, mesh});
    Shadows shadows;
    shadows.build(world, {}, weather, false);
    auto shaded = render(true, &shadows);
    assert(shaded != enhanced && depth == enhancedDepth);
    assert(shaded[90 * w + 80] < enhanced[90 * w + 80]);
    p.setPosture(Posture::Prone);
    for (int i = 0; i < 4; ++i) p.step(.2, 0, 0, 0);
    render(true);
    for (int y = h - 12; y < h; ++y)
        assert(std::abs(depth[y * w + 80] - (y + .5 - 40.) / (85 * .32)) < 1e-6);
    p.setPosture(Posture::Standing);
    for (int i = 0; i < 4; ++i) p.step(.2, 0, 0, 0);
    t.water = 1;
    assert(render(true) == render(false));
}
static void editedGround() {
    Terrain t;
    t.hasHeight = t.hasColor = true;
    t.side = 1;
    t.sectors = {1};
    t.depths.assign(1024*1024, 3*256);
    t.colors.assign(1024*1024, 0x123456);
    Bytes patch{'B','H','D','T','E','R','R','1', 0,5,0,0,
                3,0,254,255, 0,9,0,0, 0,255,0,0};
    t.edits.load(patch);
    assert(t.edits.water == 1280);
    assert(t.height(3,-2)==9 && t.height(3.5,-2)==6);
    assert(t.height(515,-2)==3 && t.height(3,2)==3);
    assert(t.color(3,-2)==0x00ff00 && t.color(515,-2)==0x123456);
    Bytes layered{'B','H','D','T','E','R','R','2', 0,5,0,0, 8,0,0,0};
    for (int y=0; y<128; ++y)
        for (int x=0; x<128; ++x)
            layered.insert(layered.end(), {uint8_t(x), uint8_t(y), 200});
    layered.insert(layered.end(), 8, 0);
    layered.insert(layered.end(), patch.begin()+12, patch.end());
    layered.insert(layered.end(), {255,0,0,0});
    t.edits.load(layered);
    assert(t.color(3,-2)==0x2f1fc8 && t.color(515,-2)==0x123456);
    assert(t.height(3,-2)==9);
    assert(t.edits.tiles[0].sample(-5,6,[](auto a, auto, auto){ return a; })==0x2f1fc8);
    assert((t.color(3.5,-2)&255)==120);
    for (int fault : {12,14,int(layered.size()-3),int(layered.size())}) {
        auto bad = layered;
        if (fault == int(layered.size())) bad.resize(600);
        else bad[fault] = 255;
        try { TerrainEdits{}.load(bad); assert(false); }
        catch (const std::runtime_error &) {}
    }
    for (int fault : {0,10,18,23,24}) {
        auto bad = patch;
        if (fault == 24) bad.pop_back();
        else bad[fault] = 1;
        try { TerrainEdits{}.load(bad); assert(false); }
        catch (const std::runtime_error &) {}
    }
}

int main(int argc, char **argv) {
    editedGround();
    orientation();
    groundLighting();
    relief();
    if (argc < 2)
        return 0;
    size_t bh = 0, ts = 0;
    for (auto &code : catalog(argv[1])) {
        auto m = load(argv[1], code);
        auto t = loadTerrain(argv[1], m);
        assert(t.tiles.size() > 0);
        (code[0] == 'T' ? ts : bh) += t.tiles.size();
        if (code == "BH06") {
            assert(m.tileAtlas == "trntile10" && t.tiles.size() == 568);
            // Paired dark road edges meet on the centreline between
            // the two rows of buildings. The cross street runs east-west.
            for (int y = -493; y < -444; y++) {
                auto red = [&](double x) { return t.color(x, y) >> 16; };
                assert(red(-893.1) < red(-900) && red(-892.9) < red(-886));
            }
            assert((t.color(-840, -440) >> 16) < (t.color(-840, -431) >> 16));
        }
    }
    assert(bh == 23805);
    if (std::filesystem::exists(std::filesystem::path(argv[1]) / "EXP1.PFF"))
        assert(ts == 1402);
    std::cout << bh + ts << " retail terrain tiles loaded\n";
}
