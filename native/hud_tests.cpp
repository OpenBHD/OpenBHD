#include "hud.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
using Pixels = std::vector<uint32_t>;

static void airRadar(const std::filesystem::path &root) {
    Hud hud(root / "localres.pff");
    assert(load(root, "BH10").reverseNorth && load(root, "BH14").reverseNorth);
    for (auto code : {"TS02", "TS09"}) {
        auto m = load(root, code);
        assert(std::abs(m.mapZoom - .68) < .0001);
        auto t = loadTerrain(root, m);
        Player p(m.start);
        Rifle rifle;
        std::vector<Object> contacts;
        Pixels pixels(1024 * 768);
        hud.draw(pixels.data(), 1024, 768, m, p, t, rifle, "", &contacts);
        // Blank ocean sectors use the dark edge of the terrain colormap.
        // TS02 is over a green, nonempty sector at a similar altitude.
        auto pixel = pixels[1024 * (604 - 35) + 916 + 24];
        if (m.code == "TS09")
            assert((pixel & 255) < 8 && ((pixel >> 8) & 255) < 8);
        else
            assert(((pixel >> 8) & 255) > (pixel & 255));
    }
}

static void retail(const std::filesystem::path &root, int w, int h) {
    Mission m;
    Player p(m.start);
    Terrain t;
    Rifle rifle;
    Hud hud(root / "localres.pff");
    const Object *waypoint = nullptr;
    World world;
    GunPrompt prompt;
    auto frame = [&]() {
        Pixels pixels(size_t(w) * h, 0x606060);
        hud.draw(pixels.data(), w, h, m, p, t, rifle, "", nullptr, waypoint, &world, prompt);
        return pixels;
    };

    auto healthy = frame();
    {
        Pixels saved(size_t(w) * h, 0x606060);
        hud.draw(saved.data(), w, h, m, p, t, rifle, "", nullptr, waypoint, &world, prompt, false,
                 -1, false, {"Game loaded", "The game has been saved.  (Saves left: 0)", "Unable to save game"});
        size_t changed = 0;
        for (size_t i = 0; i < saved.size(); ++i)
            if (saved[i] != healthy[i]) {
                assert(i / w > size_t(h * .88) && i % w < size_t(w * .5));
                ++changed;
            }
        assert(changed > 100);
    }
    {
        auto equipment = [&](int remaining, bool detonator = false) {
            Pixels pixels(size_t(w) * h, 0x606060);
            hud.draw(pixels.data(), w, h, m, p, t, rifle, "", nullptr, waypoint, &world,
                     prompt, false, remaining, detonator);
            return pixels;
        };
        auto charge = equipment(2), empty = equipment(0), remote = equipment(2, true);
        assert(equipment(-1) == healthy);
        assert(equipment(-1, true) == remote && equipment(0, true) == remote);
        const double scale = std::min(w / 1024., h / 768.);
        const double bottom = w > h * 4 / 3 ? h * .025 - 6 * scale : 0.;
        const int left = int(w > h * 4 / 3 ? w * .025 : 12 * scale);
        auto differs = [&](const Pixels &a, const Pixels &b, int top, int end) {
            int count = 0;
            auto row = [&](int y) { return int(std::round(h - bottom - (768 - y) * scale)); };
            for (int y = row(top); y < row(end); ++y)
                for (int x = left; x < left + 128 * scale; ++x)
                    count += a[y * w + x] != b[y * w + x];
            return count;
        };
        assert(differs(charge, remote, 608, 625) > 40);
        assert(differs(charge, remote, 625, 668) > 100);
        assert(!differs(charge, empty, 608, 668));
        assert(differs(charge, empty, 669, 689) > 5);
        assert(differs(healthy, charge, 693, 709) > 100);
        auto saved = rifle;
        rifle.magazine = rifle.reserve = 0;
        assert(equipment(2) == charge && equipment(0, true) == remote);
        rifle = saved;
        assert(frame() == healthy);
    }
    auto warning = [&]() {
        Pixels pixels(size_t(w) * h, 0x606060);
        hud.draw(pixels.data(), w, h, m, p, t, rifle, "", nullptr, waypoint, &world, prompt, true);
        return pixels;
    };
    auto center = w * (h / 2) + w / 2;
    auto diagonal = center + int(std::round(8 * std::min(w/1024.,h/768.))) * (w + 1);
    assert(healthy[center] == 0xffffff && healthy[diagonal] == 0x606060);
    auto alert = warning();
    assert(alert[center] == 0xff0202 && alert[diagonal] == 0xff0202);
    rifle.aim = 1;
    auto scoped = warning();
    assert(scoped[center] == 0x606060 && scoped[diagonal] == 0xff0202);
    rifle.aim = 0;
    p.alive = false;
    assert(warning()[diagonal] == 0x606060);
    p.alive = true;
    auto settle = [&]() {
        for (int i = 0; i < 8; ++i)
            p.step(.25, 0, 0, 0);
        return frame();
    };
    p.setPosture(Posture::Crouching);
    auto transition = frame();
    auto low = settle();
    assert(healthy != low && transition != low && transition != healthy);
    p.setPosture(Posture::Prone);
    auto flat = settle();
    assert(flat != low && flat != healthy);
    p.setPosture(Posture::Standing);
    assert(settle() == healthy);
    {
        const double s = std::min(w / 1024., h / 768.);
        auto sample = [&](const Pixels &pixels, int x, int y) {
            return pixels[int(std::round(y * s)) * w + w / 2 + int(std::round(x * s))];
        };
        p.submerged = true;
        auto full = frame();
        p.breath = .5;
        auto half = frame();
        p.breath = 0;
        auto empty = frame();
        for (int x : {-75, 75}) {
            assert(sample(full, x, 85) == 0xff00);
            assert(sample(half, x, 85) == 0);
            assert(sample(empty, x, 85) == 0);
        }
        assert(sample(half, 0, 85) == 0xff00);
        assert(sample(empty, 0, 85) == 0);
        assert(sample(empty, 0, 80) == 0xff00);
        assert(sample(empty, -100, 85) == 0xff00);
        assert(sample(empty, 100, 85) == sample(healthy, 100, 85));
        int caption = 0;
        for (int y = 96; y < 109; ++y)
            for (int x = -22; x <= 24; ++x)
                caption += (sample(empty, x, y) & 0xff00) > 0x8000;
        assert(caption > 40);
        p.submerged = false;
        assert(frame() == healthy);
        p.breath = 1;
    }
    prompt = {1. / 6., 0, true};
    auto offered = frame();
    assert(offered != healthy);
    int green = 0;
    double unit = std::min(w / 1024., h / 768.);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t i = size_t(y) * w + x;
            if (healthy[i] == offered[i])
                continue;
            assert(std::abs(x - w * .5 - h / 6.) < 34 * unit && std::abs(y - h * .5) < 12 * unit);
            green += (offered[i] & 0xff00) > 0xe000;
        }
    assert(green > 80);
    p.usingGun = true;
    assert(frame() == healthy);
    p.usingGun = false;
    rifle.aim = 1;
    auto aimed = frame();
    prompt = {};
    assert(frame() == aimed);
    rifle.aim = 0;
    // With the fallback 64 m radius a 41 m contact is 56 px from centre.
    // The same projection must carry pickup symbols as we turn.
    Object pickup;
    pickup.id = 55;
    pickup.type = 2041;
    pickup.y = 41;
    m.objects.push_back(pickup);
    auto medkit = frame();
    m.objects.front().type = 2042;
    assert(frame() != medkit);
    m.objects.front().type = 2041;
    // Contacts from the three BH00 calibration panels. Scenery can
    // share the same shape as a live truck and still have no symbol.
    if (w == 1024 && h == 768) {
        auto contact = [&](int type, int team = 0) {
            auto &o = m.objects.front();
            o.type = type;
            o.team = team;
            o.heading = 0;
            return frame();
        };
        auto baseline = contact(1254);
        assert(baseline == healthy);
        for (int type : {1221, 1234, 1251, 1257, 1259, 1283})
            assert(contact(type) == baseline);
        for (int type : {1220, 1253, 1258, 1261, 1265, 1266, 1285, 1286, 1290, 1276})
            assert(contact(type) != baseline);
        auto armory = contact(1125);
        assert(armory != baseline && armory == contact(1165) && armory == contact(1186));
        assert(contact(1125, 2) == baseline);
        assert(contact(2041) == contact(2044) && contact(2042) == contact(2045));
        assert(contact(4091) != baseline && contact(1879) != contact(1902));
        auto ink = [&](const Pixels &pixels, auto test) {
            int n = 0;
            for (int y = 540; y <= 556; ++y)
                for (int x = 908; x <= 924; ++x) {
                    auto c = pixels[1024 * y + x];
                    n += test(c >> 16 & 255, c >> 8 & 255, c & 255);
                }
            return n;
        };
        auto green = [](int r, int g, int b) { return g > 150 && r < 110 && b < 110; };
        auto amber = [](int r, int g, int b) { return r > 160 && g > 130 && b < 90; };
        auto blue = [](int r, int g, int b) { return b > 165 && r < 140 && g < 170; };
        assert(ink(armory, green) > 20);
        assert(ink(contact(4091), blue) > 12);
        assert(ink(contact(1902), amber) > 15);
        assert(ink(contact(1879), amber) > 15);
        for (int type : {2041, 2042}) {
            int bright = ink(contact(type), green);
            assert(bright >= 5 && bright < 32);
        }
        assert(!mapBuilding(1111) && !mapBuilding(1112) && !mapBuilding(1125));
        assert(mapBuilding(1114) && mapBuilding(1132));
    }
    m.objects.front() = pickup;
    auto markerAt = [&](double heading, int dx, int dy, double distance = 41, double radius = 64) {
        m.objects.front().y = distance;
        p.heading = heading;
        auto with = frame();
        m.objects.front().alive = false;
        auto without = frame();
        m.objects.front().alive = true;
        double scale = std::min(w / 1024., h / 768.);
        bool wide = w > h * 4 / 3;
        int x = int(w - (wide ? w * .025 : 18 * scale) - 90 * scale);
        int y = int(h - (wide ? h * .025 - 6 * scale : 0.) - 164 * scale);
        int offset = int(std::round(distance * std::round(88 * scale) / radius));
        int changed = 0;
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
                if (with[j * w + i] != without[j * w + i]) {
                    ++changed;
                    assert(std::hypot(i - x - offset * dx, j - y - offset * dy) < 10 * scale);
                }
        assert(changed > 10);
    };
    // The north tab alone rotates by half a turn. The contact a fixed
    // distance ahead must stay above the centre in both orientations.
    if (w == 1024 && h == 768) {
        auto north = frame();
        m.reverseNorth = true;
        auto reversed = frame();
        markerAt(0, 0, -1);
        m.reverseNorth = false;
        int changed = 0;
        for (int dy = 80; dy <= 96; ++dy)
            for (int dx = -8; dx <= 8; ++dx) {
                int top = (604 - dy) * w + 916 + dx;
                int bottom = (604 + dy) * w + 916 - dx;
                assert(north[top] == reversed[bottom]);
                changed += north[top] != reversed[top];
            }
        assert(changed > 50);
    }
    markerAt(0, 0, -1);
    markerAt(90, -1, 0);
    markerAt(180, 0, 1);
    markerAt(270, 1, 0);
    m.mapZoom = .5;
    markerAt(0, 0, -1, 30, 40);
    m.mapZoom = .2;
    p.heading = 0;
    m.objects.clear();
    // A triangular roof should leave the opposite corner of its bounds
    // clear, and disappearing geometry should leave no stale map outline.
    Triangle roof{{0, 2, 0}, {16, 2, 0}, {0, 2, 16}, 0, -1};
    auto building = std::make_shared<std::vector<Triangle>>(1, roof);
    world.objects.push_back({0, 1094, {12, 12, 0}, 1, 0, 24, building});
    auto house = frame();
    double s = std::min(w / 1024., h / 768.);
    int cx = int(w - (w > h * 4 / 3 ? w * .025 : 18 * s) - 90 * s);
    int cy = int(h - (w > h * 4 / 3 ? h * .025 - 6 * s : 0.) - 164 * s);
    auto roofChanged = [&](double distance) {
        int n = int(std::round(distance * std::round(88 * s) / 64.));
        int pixel = (cy - n) * w + cx + n;
        return house[pixel] != healthy[pixel];
    };
    assert(roofChanged(16) && !roofChanged(25));
    world.objects.front().visible = false;
    assert(frame() == healthy);
    world.objects.clear();
    Object marker;
    marker.id = 12;
    marker.x = 24;
    marker.team = 1;
    marker.type = 1272;
    m.actorStart = 1;
    m.objects.push_back(marker);
    p.carrier = 12;
    auto rotor = frame();
    assert(rotor != healthy);
    m.objects[0].heading = 90;
    assert(frame() != rotor);
    m.objects[0].alive = false;
    assert(frame() == healthy);
    m.objects[0].alive = true;
    m.objects[0].team = 2;
    assert(frame() == healthy);
    m.objects[0].team = 1;
    m.objects[0].x = 120;
    assert(frame() == healthy);
    // The TS09 escort is 38 m away at the four-second opening capture.
    // It should leave the display at the same range as other contacts.
    m.objects.front().x = 38;
    p.carrier = 0;
    m.mapZoom = .5;
    assert(frame() != healthy);
    m.mapZoom = .68;
    assert(frame() == healthy);
    m.objects.front().x = 14;
    assert(frame() != healthy);
    m.objects.front().type = 1250;
    assert(frame() == healthy);
    m.mapZoom = .2;
    m.objects.clear();
    p.carrier = 0;
    marker.model = "Alpha";
    marker.z = 10;
    waypoint = &marker;
    auto above = frame();
    marker.z = -10;
    auto below = frame();
    assert(above != below && above != healthy && below != healthy);
    marker.model.clear();
    auto unnamed = frame();
    marker.model = "null";
    assert(frame() == unnamed && unnamed != below);
    marker.model = "Bravo";
    assert(frame() != below);
    // Compare the actual atlas cells and offsets, including wide layouts.
    auto beacon = [&](double dz, int elevation) {
        marker.z = p.z + dz;
        auto pixels = frame();
        int x = cx - int(std::round(105 * s));
        int y = cy - int(std::round(elevation * 7 * s));
        auto rgb = pixels[y * w + x];
        int red = (rgb >> 16) & 255, green = (rgb >> 8) & 255, blue = rgb & 255;
        if (elevation > 0)
            assert(red > 200 && green > 115 && green < 200 && blue < 30);
        else if (elevation < 0)
            assert(blue > 200 && red < 100 && green > 95 && green < 160);
        else
            assert(green > 190 && red < 30 && blue < 30);
    };
    beacon(-1.15, -1);
    beacon(-1.1, 0);
    beacon(2.85, 0);
    beacon(2.9, 1);
    p.posture = Posture::Crouching;
    beacon(-1.45, 0);
    beacon(-1.8, -1);
    beacon(2.6, 1);
    p.posture = Posture::Prone;
    beacon(-1.8, 0);
    beacon(2.2, 1);
    p.posture = Posture::Standing;
    p.carrier = 7;
    p.usingGun = true;
    beacon(3., 0);
    p.usingGun = false;
    beacon(-1.86, -1);
    p.carrier = 0;
    waypoint = nullptr;
    p.health = 20;
    auto hurt = frame();
    assert(healthy != hurt);
    p.hurt = .5;
    auto pulse = frame();
    assert(hurt != pulse);
    auto checkDirection = [&](double bearing, int dx, int dy) {
        p.hurtHeading = bearing;
        auto result = frame();
        double scale = std::min(w / 1024., h / 768.);
        bool wide = w > h * 4 / 3;
        int x = int(w - (wide ? w * .025 : 18 * scale) - 90 * scale);
        int y = int(h - (wide ? h * .025 - 6 * scale : 0) - 164 * scale);
        int n = int(48 * scale);
        size_t target = size_t(y + dy * n) * w + size_t(x + dx * n);
        size_t other = size_t(y - dy * n) * w + size_t(x - dx * n);
        assert(result[target] != pulse[target]);
        assert(result[other] == pulse[other]);
    };
    checkDirection(0, 0, -1);
    checkDirection(90, 1, 0);
    checkDirection(180, 0, 1);
    checkDirection(270, -1, 0);
    p.hurt = 0;
    assert(frame() == hurt);
    p.health = 100;
    assert(frame() == healthy);
    p.alive = false;
    p.health = 0;
    auto dead = frame();
    assert(dead[size_t(w) * (h / 2) + w / 2 + 7] == 0x606060);
    p.alive = true;
    p.health = 100;
    assert(frame() == healthy);
}

int main(int argc, char **argv) {
    // Disposable BH08 markers on axis, near axis and on the diagonal.
    assert(Hud::displayMetres(45.73, 0) == 45);
    assert(Hud::displayMetres(0, 999.85) == 999);
    assert(Hud::displayMetres(300, 300) == 403);
    assert(Hud::displayMetres(2048, 2048) == 2752);
    assert(Hud::displayMetres(1000, 100) == 1034);
    assert(Hud::displayMetres(-1000, -800) == 1275);
    // Stationary Alpha deltas, then three seconds north in BH08.
    assert(Hud::displayMetres(-8.06934, 39.29092) == 42);
    assert(Hud::displayMetres(-8.06934, 24.29092) == 27);
    assert(Hud::displayMetres(3.98215, -171.6543) == 173);
    assert(Hud::displayMetres(-12.60565, -51.51416) == 55);
    assert(Hud::displayMetres(20.44308, -35.24072) == 42);
    assert(Hud::displayMetres(7.82811, 4.69513) == 9);
    if (argc > 1) {
        for (auto pair : {std::pair{"BH01", "(V,2)"}, std::pair{"BH02", "(ZU,-1)"},
                          std::pair{"BH03", "(ZM,10)"}, std::pair{"BH04", "(ZT,-8)"},
                          std::pair{"BH08", "(AM,46)"}, std::pair{"BH18", "(ZM,3)"},
                          std::pair{"BH19", "(K,11)"}, std::pair{"BH14", "(ZC,29)"},
                          std::pair{"TS07", "(D,-5)"}, std::pair{"TS08", "(ZY,-16)"}}) {
            Mission m = load(argv[1], pair.first);
            Player p(m.start);
            assert(Hud::grid(m, p) == pair.second);
        }
        Mission m;
        Player p(m.start);
        // Retail TS07 probes without a commander map marker.
        p.x = 24;
        p.y = -226;
        assert(Hud::grid(m, p) == "(ZZ,-5)");
        p.x = 25;
        p.y = -199;
        assert(Hud::grid(m, p) == "(A,-4)");
        p.x = 75;
        p.y = -201;
        assert(Hud::grid(m, p) == "(B,-5)");
        p.x = -25;
        p.y = -200;
        assert(Hud::grid(m, p) == "(ZZ,-5)");
        m.objects.emplace_back().type = 2043;
        p.x = p.y = 0;
        assert(Hud::grid(m, p) == "(ZZ,-1)");
        p.x = 50;
        p.y = -.01;
        assert(Hud::grid(m, p) == "(A,-1)");
        p.x = 1350;
        p.y = 50;
        assert(Hud::grid(m, p) == "(AA,0)");
        // BH00 with only its commander map marker changed.
        p.x = 1253.84;
        p.y = 161;
        auto &anchor = m.objects.front();
        anchor.x = anchor.y = -49;
        assert(Hud::grid(m, p) == "(Y,3)");
        anchor.x = anchor.y = -50;
        assert(Hud::grid(m, p) == "(Z,4)");
        anchor.x = anchor.y = 100;
        assert(Hud::grid(m, p) == "(W,1)");
        airRadar(argv[1]);
        retail(argv[1], 1024, 768);
        retail(argv[1], 1720, 720);
        std::cout << "HUD checks passed\n";
    }
}
