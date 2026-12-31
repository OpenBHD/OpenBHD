#include "sky.hpp"
#include "environment.hpp"
#include <cassert>
#include <iostream>
#include <set>
#include <sstream>

using namespace bhd;

static Bytes flatPcx(bool planar) {
    Bytes image(128);
    image[0] = 10;
    image[1] = 5;
    image[2] = 1;
    image[3] = 8;
    image[8] = image[10] = 255;
    image[65] = planar ? 3 : 1;
    image[67] = 1;
    for (int y = 0; y < 256; ++y)
        for (int channel = 0; channel < image[65]; ++channel) {
            uint8_t value = planar ? uint8_t(10 + channel) : 255;
            for (int k = 0; k < 4; ++k)
                image.insert(image.end(), {255, value});
            image.insert(image.end(), {196, value});
        }
    if (!planar) {
        image.push_back(12);
        image.resize(image.size() + 765);
        image.insert(image.end(), {10, 11, 12});
    }
    return image;
}

static void expectInvalid(const Bytes &bad) {
    try {
        sky::Layer layer;
        layer.decode(bad);
        assert(false);
    } catch (const std::runtime_error &) {
    }
}

int main(int argc, char **argv) {
    Sky sky;
    for (bool planar : {false, true}) {
        auto data = flatPcx(planar);
        sky.high.decode(data);
        for (const auto &level : sky.high.mip)
            assert(std::all_of(level.begin(), level.end(), [](auto c) { return c == 0x0a0b0c; }));
        data[128] = 192;
        expectInvalid(data);
        data.resize(128);
        expectInvalid(data);
    }
    expectInvalid({});
    Player p(Object{});
    WacRuntime::Weather weather;
    constexpr int w = 321, h = 181;
    constexpr uint32_t base = 0xb4c2d8;
    auto frame = [&](double t, double horizon = 90., double focal = 130.) {
        std::vector<uint32_t> data(w * h, base);
        sky.draw(data.data(), w, h, p, horizon, focal, weather, t);
        return data;
    };
    auto flat = frame(0);
    assert(flat[0] != base &&
           std::all_of(flat.begin() + 90 * w, flat.end(), [](auto c) { return c == base; }));
    sky.low.decode(flatPcx(false));
    auto solid = [&](uint32_t color) {
        for (auto &level : sky.low.mip)
            std::fill(level.begin(), level.end(), color);
    };
    solid(0x808080);
    assert(frame(0) == flat);
    solid(0x4080c0);
    assert(frame(0)[0] == sky::mix(base, 0x050b12, 244));
    weather.cloud = {64, 128, 192};
    assert(frame(0)[0] == sky::mix(base, 0x020b1b, 244));
    weather.cloud = {-1, -1, -1};
    weather.fog = {165, 125, 70};
    weather.fogType = 1;
    weather.fogDistance = 100;
    weather.skyHeight = 160;
    auto hidden = frame(0);
    assert(hidden[0] == 0xa57d46 && hidden[89 * w] == 0xa57d46);
    assert(hidden[90 * w] == base);
    weather.fogDistance = 500;
    auto partial = frame(0);
    assert(partial[0] != 0xa57d46 && partial[89 * w] == 0xa57d46);
    weather.fogType = 3;
    weather.skyFog = {210, 160, 140};
    auto band = frame(0);
    assert(band[0] != partial[0] && band[89 * w] == 0xa57d46);
    weather.fogType = 2;
    auto linear = frame(0);
    assert(linear[0] != band[0] && linear[89 * w] == 0xa57d46);

    weather = {};
    // Encode PCX columns as red, rows as green. Looking north, moving
    // across a scanline increases the row coordinate. East advances columns.
    sky.low = {};
    for (int y = 0; y < 256; ++y)
        for (int x = 0; x < 256; ++x)
            sky.high.mip[0][y * 256 + x] = (x << 16) | (y << 8);
    weather.skyHeight = 48;
    auto north = frame(0);
    auto r = [](uint32_t c) { return c >> 16; };
    auto g = [](uint32_t c) { return (c >> 8) & 255; };
    assert(r(north[180]) == r(north[240]) && g(north[180]) < g(north[240]));
    p.heading = 90;
    auto east = frame(0);
    assert(r(east[180]) < r(east[240]) && g(east[180]) == g(east[240]));
    // Odd scale factors place the centre sample at exactly the same angle.
    std::vector<uint32_t> large(9 * w * h, base);
    sky.draw(large.data(), 3 * w, 3 * h, p, 270., 390., weather, 0);
    assert(large[3 * w + 3 * 240 + 1] == east[240]);
    p.heading = 0;
    sky.load({}, "", "");
    assert(frame(0) == std::vector<uint32_t>(w * h, base));
    if (argc == 1)
        return 0;

    std::filesystem::path root = argv[1];
    for (auto code : {"BH06", "BH15", "BH19"}) {
        auto m = load(root, code);
        WacRuntime script(m, root);
        Environment env;
        env.load(root, m, script.weather);
        if (m.code == "BH06") {
            assert(m.fogDistance == 200 && script.weather.fogDistance == 200);
            auto inherited = m;
            inherited.fogDistance = 0;
            env.load(root, inherited, script.weather);
            assert(script.weather.fogDistance == 1000);
        } else if (m.code == "BH15") {
            assert(!m.fogDistance && script.weather.fogDistance == 1000);
        } else {
            assert(m.fogDistance == 275 && script.weather.fogDistance == 275);
            EventRuntime events(m);
            Player player(m.start);
            events.step(0, player);
            script.step(0, player, events);
            assert(script.weather.fogDistance == 270);
        }
    }
    std::set<std::string> files;
    int environments = 0;
    for (auto prefix : {"dawn", "day", "dusk", "night"}) {
        int count = std::string(prefix) == "day" ? 6 : std::string(prefix) == "dusk" ? 4 : 5;
        for (int i = 1; i <= count; ++i) {
            auto data = member(root / "resource.pff", prefix + std::to_string(i) + ".env");
            std::istringstream env(std::string(data.begin(), data.end()));
            std::string line, first, second;
            while (std::getline(env, line)) {
                std::istringstream fields(line.substr(0, line.find(';')));
                std::string key;
                fields >> key;
                if (key == "sky_map1")
                    fields >> first;
                if (key == "sky_map2")
                    fields >> second;
                if (key == "sky_height")
                    fields >> weather.skyHeight;
                if (key == "sky_speed")
                    fields >> weather.skySpeed;
            }
            assert(!first.empty());
            files.insert(first);
            if (!second.empty())
                files.insert(second);
            sky.load(root, first, second);
            assert(!sky.high.empty() && sky.low.empty() == second.empty());
            p.x = -617.;
            p.y = 131.;
            p.z = 12.;
            p.heading = 0;
            auto start = frame(0);
            assert(start != flat);
            assert((frame(3) == start) == (weather.skySpeed == 0));
            assert(start != frame(0, 90, 260));
            p.heading = 90;
            assert(start != frame(0));
            p.heading = 360;
            assert(start == frame(0));
            p.heading = 0;
            // Day5 aligns in the same angular space at different map origins.
            p.x += 40;
            p.y -= 120;
            assert(start == frame(0));
            assert(frame(0, -40) == std::vector<uint32_t>(w * h, base));
            ++environments;
        }
    }
    assert(environments == 20 && files.size() == 31);
    std::cout << environments << " environments, " << files.size() << " cloud maps\n";
}
