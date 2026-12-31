#include "retail_save.hpp"
#include <algorithm>
#include <cassert>
#include <iostream>

using namespace bhd;

int main() {
    Bytes d(7732);
    auto put = [&](size_t pos, uint32_t value) {
        for (int i = 0; i < 4; ++i)
            d.at(pos + i) = uint8_t(value >> (i * 8));
    };
    auto section = [&](size_t off, size_t start, uint32_t count, uint32_t stride) {
        put(off, uint32_t(start));
        put(off + 4, count);
        put(off + 8, stride);
    };
    put(0, 1064);
    std::string header = "701BSPBHD_02.bms";
    std::copy(header.begin(), header.end(), d.begin() + 4);
    put(80, 1843);
    section(264, 1064, 1, 3656);
    section(296, 6180, 1, 1360);
    section(520, 7540, 2, 24);
    section(536, 7588, 1, 32);
    section(552, 7620, 3, 32);
    section(792, 7716, 1, 16);
    put(7540 + 20, 0x03020101);
    put(7564 + 20, 0x03020100);
    put(4720 + 36, 10000);
    put(4720 + 4, 98304);
    put(4720 + 8, uint32_t(-131072));
    put(4720 + 12, 32768);
    put(4720 + 16, 0xc0000000);
    put(6180 + 1012, 1);
    put(6180 + 1036, 3);
    put(6180 + 1040, 23);
    put(6180 + 1080, 270);
    auto r = parseRetailSave(d);
    assert(r.code == "BH02" && r.ticks == 1843 && r.actions == 3 && r.triggers == 1 && r.events == 2);
    assert(r.eventState == std::vector<uint8_t>({1, 0}));
    assert(r.x == 1.5 && r.y == -2 && r.z == .5 && r.heading == 180);
    assert(r.magazine == 23 && r.reserve == 270);
    put(6180 + 1040, 0);
    assert(!parseRetailSave(d).magazine);
    d[8] = 'T';
    d[9] = 'S';
    d[15] = '1';
    put(6180 + 1016, 12);
    put(6180 + 1080, 280);
    r = parseRetailSave(d);
    assert(r.code == "TS01" && r.magazine == 12 && r.reserve == 280);
    auto loose = d;
    std::string file = "spbhd_00.BMS";
    std::copy(file.begin(), file.end(), loose.begin() + 8);
    assert(parseRetailSave(loose).code == "BH00");
    auto reject = [](Bytes data) {
        try {
            parseRetailSave(data);
        } catch (const std::runtime_error &) {
            return;
        }
        assert(false);
    };
    for (size_t p : {0, 4, 8, 14, 20, 264, 268, 272, 296, 300, 304, 520, 540, 552, 560, 792, 4756}) {
        auto copy = d;
        put(p, 0xffffffff);
        reject(d);
        d.swap(copy);
    }
    for (size_t n : {0, 8, 1063, 1064, 4800, 7731})
        reject(Bytes(d.begin(), d.begin() + n));
    // Insert an actor partition in front of the synthetic player record.
    d.insert(d.begin() + 1064, 1460, 0);
    section(248, 1064, 0, 1460);
    section(216, 1064, 1, 1460);
    section(232, 2524, 0, 1460);
    section(264, 2524, 1, 3656);
    section(296, 7640, 1, 1360);
    section(520, 9000, 2, 24);
    section(536, 9048, 1, 32);
    section(552, 9080, 3, 32);
    section(792, 9176, 1, 16);
    put(1064 + 36, 746);
    put(1064 + 4, 32768);
    put(1064 + 8, uint32_t(-65536));
    put(1064 + 12, 1802240);
    put(1064 + 16, 0x80000000u);
    assert(parseRetailSave(d).actors.empty());
    auto actors = parseRetailSave(d, true).actors;
    assert(actors.size() == 1 && actors[0].id == 746 && actors[0].x == .5 &&
           actors[0].y == -1 && actors[0].z == 27.5 && actors[0].heading == 270.);
    for (size_t offset : {216, 220, 224, 232, 236, 240, 248, 252, 256}) {
        auto corrupt = d;
        put(offset, 0xffffffff);
        try {
            parseRetailSave(d, true);
            assert(false);
        } catch (const std::runtime_error &) {}
        d.swap(corrupt);
    }
    std::cout << "Retail BMX checks passed\n";
}
