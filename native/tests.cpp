#include "terrain.hpp"
#include <cassert>

namespace bhd {
void landscape(const Terrain &, const Player &, int, int, uint32_t *);
}
using namespace bhd;

int main(int argc, char **argv) {
    if (argc == 2) {
        const std::vector<std::string> issued{
            "BH00", "BH02", "BH04", "BH06", "BH08", "BH10", "BH14", "BH18",
            "TS01", "TS04", "TS05", "TS06", "TS08", "TS11"};
        for (const auto &code : catalog(argv[1]))
            assert(load(argv[1], code).satchels ==
                   (std::find(issued.begin(), issued.end(), code) != issued.end()));
    }
    Object start;
    start.heading = -360;
    Player p(start), q(start);
    assert(p.heading == 0);
    for (int i = 0; i < 60; ++i)
        p.step(1. / 60, 1, 1, 0);
    assert(std::abs(std::hypot(p.x, p.y) - 5) < 1e-8);
    q.step(10, 1, 0, 0);
    assert(std::abs(q.y - 1.25) < 1e-8);
    Player crawler(start);
    crawler.setPosture(Posture::Prone);
    crawler.step(.1, 0, 0, 0);
    assert(crawler.eyeHeight() > .32 && crawler.eyeHeight() < 1.68);
    for (int i = 0; i < 28; ++i)
        crawler.step(.25, 1, 0, 0);
    assert(std::abs(crawler.y - 7) < 1e-8 && crawler.eyeHeight() == .32);
    crawler.setPosture(Posture::Crouching);
    for (int i = 0; i < 28; ++i)
        crawler.step(.25, 1, 0, 0);
    assert(std::abs(crawler.y - 24.5) < 1e-8 && crawler.eyeHeight() == 1.2);
    for (int i = 0; i < 16; ++i)
        crawler.step(.25, -1, 0, 0);
    assert(std::abs(crawler.y - 17.5) < 1e-8);
    Player a(start), b(start);
    for (int i = 0; i < 120; ++i)
        a.step(1. / 120, 1, 0, -1);
    for (int i = 0; i < 30; ++i)
        b.step(1. / 30, 1, 0, -1);
    assert(a.x == b.x && a.y == b.y && std::abs(a.heading - 260) < 1e-8);

    Terrain t;
    t.side = 1;
    t.hasHeight = t.hasColor = true;
    t.sectors = {1};
    t.depths.resize(1024 * 1024);
    t.colors.resize(1024 * 1024, 0x937754);
    auto flat=t.colors[0];
    t.colors[0]=0; t.colors[1]=0xff0000;
    t.colors[1024]=0x00ff00; t.colors[1025]=0x0000ff;
    assert(t.color(.5,-.5)==0x3f3f3f);
    std::fill(t.colors.begin(),t.colors.end(),flat);
    t.detailSize=2;
    t.detail={0,100,200,100};
    auto grain=t.detailMaterial(false);
    assert(grain->contrast(-.25,-.25,0)==grain->contrast(.75,.75,0));
    assert(grain->contrast(.75,.75,0)==100./128.);
    t.depths[0] = 256;
    assert(t.height(.5, -.5) == .25);
    std::vector<uint32_t> frame(320 * 180);
    landscape(t, a, 320, 180, frame.data());
    auto first = frame;
    a.z = 40;
    landscape(t, a, 320, 180, frame.data());
    assert(first != frame);

    constexpr size_t index = 616 + 176 + 20096;
    Bytes data(index + 12 + 24 + 32 + 4);
    auto put = [&](size_t off, uint32_t n) {
        for (int i = 0; i < 4; ++i)
            data.at(off + i) = uint8_t(n >> (8 * i));
    };
    put(0, 0x11534d42);
    put(164, 1);
    put(180, 1);
    put(616, 6001);
    put(index, 1);
    put(index + 4, 1);
    data[index + 12 + 21] = 1;
    put(index + 12 + 24, 0xffffffff);
    assert(parse(data, "BH00").events.at(0).triggers.at(0)[0] == -1);
    {
        // Area [1,0,2,...] could pass a scan for one rule with two
        // records. The actual index follows it and has only one record.
        auto original = data;
        data.insert(data.begin() + index, 32, 0);
        put(576, 1);
        put(index, 1);
        put(index + 8, 2);
        put(index + 16, 4);
        auto withArea = parse(data, "BH00");
        assert(withArea.areas.size() == 1 && withArea.areas.front()[2] == 2);
        assert(withArea.events.at(0).triggers.at(0)[0] == -1);
        data = original;
    }
    {
        auto original = data;
        auto invalidStart = [&](MapMode mode) {
            try {
                parse(data, "BH00", mode);
            } catch (const std::runtime_error &) {
                return;
            }
            assert(false);
        };
        invalidStart(MapMode::Coop);
        data[139] = 1;
        invalidStart(MapMode::Coop);
        assert(parse(data, "TS02", MapMode::Coop).objects.size() == 1);
        data.insert(data.begin() + 616 + 176, 3 * 176, 0);
        put(172, 3);
        for (int i = 1; i <= 3; ++i) {
            put(616 + i * 176, 6001);
            put(616 + i * 176 + 8, i);
        }
        invalidStart(MapMode::Campaign);
        assert(parse(data, "BH00", MapMode::Coop).objects.size() == 4);
        put(616 + 176 + 8, 2);
        invalidStart(MapMode::Coop);
        data = original;
    }
    {
        auto original = data;
        constexpr size_t start = 616 + 176;
        data.insert(data.begin() + start, 352, 0);
        put(172, 2);
        put(start, 6005);
        put(start + 176, 6005);
        data[start + 73] = data[start + 176 + 73] = 4;
        data[start + 74] = 8;
        constexpr size_t row = start + 352 + 4 * 136;
        put(row + 4, 2);
        put(row + 8, 1);
        auto markers = [&] { return parse(data, "BH00").objects; };
        assert(markers()[1].nextMarker == 0 && markers()[2].nextMarker == 8);
        put(row, 1);
        assert(markers()[1].nextMarker == -1 && markers()[2].nextMarker == 8);
        put(row, 0);
        for (unsigned bad : {1u, 2u, 0xffffffffu}) {
            put(row + 12, bad);
            assert(markers()[1].nextMarker == -1 && markers()[2].nextMarker == -1);
        }
        data = original;
    }
    put(136, 0x220002);
    put(572, 0x3f000000);
    auto normal = parse(data, "BH00");
    assert(!normal.reverseNorth && normal.mapZoom == .5 && !normal.satchels);
    auto issued = [&](std::vector<std::string> items, std::vector<std::string> optional) {
        auto copy = data;
        size_t pos = 616;
        auto append = [&](size_t offset, const std::vector<std::string> &list) {
            size_t begin = pos;
            for (const auto &s : list) {
                copy.insert(copy.begin() + pos, s.begin(), s.end());
                pos += s.size();
                copy.insert(copy.begin() + pos++, 0);
            }
            copy.insert(copy.begin() + pos++, 0);
            assert(pos - begin < 256);
            copy[offset] = uint8_t(pos - begin);
        };
        append(578, items);
        append(582, optional);
        auto mission = parse(copy, "BH00");
        assert(mission.primary == items.front());
        return mission.satchels;
    };
    const std::string charge = "WPN_SATCHEL_CHARGE", remote = "WPN_SATCHEL_DETONATOR";
    assert(issued({"WPN_M16", charge, remote}, {}));
    assert(issued({remote, "WPN_M16", charge}, {}));
    assert(!issued({"WPN_M16"}, {charge, remote}));
    assert(!issued({charge}, {remote}));
    assert(!issued({remote}, {charge}));
    assert(!issued({charge + "_SPARE", remote}, {}));
    data[136] |= 0x20;
    auto reversed = parse(data, "BH00");
    assert(reversed.reverseNorth && reversed.start.heading == normal.start.heading);
    put(572, 0x7fc00000);
    assert(parse(data, "BH00").mapZoom == .2);
    put(572, 0);
    assert(parse(data, "BH00").mapZoom == 0);
    auto reject = [&] {
        try {
            parse(data, "BH00");
        } catch (const std::runtime_error &) {
            return;
        }
        assert(false);
    };
    data[index + 12 + 21] = 2;
    reject();
    data[index + 12 + 21] = 1;
    put(616, 6005);
    reject();
    put(616, 6001);
    data.pop_back();
    reject();
    put(164, 0xffffffff);
    reject();
    data.clear();
    reject();
}
