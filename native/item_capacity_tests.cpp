#include "runtime.hpp"
#include <cassert>
#include <iostream>

int main() {
    // A synthetic BMS v17 with 3,000 distinct non-player type IDs. This tests
    // placement storage only. Mesh resolution still needs a model association.
    constexpr size_t items = 3000;
    bhd::Bytes data(616 + (items + 1) * 176 + 20096 + 16);
    auto word = [&](size_t pos, unsigned value) {
        data.at(pos) = uint8_t(value);
        data.at(pos + 1) = uint8_t(value >> 8);
    };
    data[0] = 'B'; data[1] = 'M'; data[2] = 'S'; data[3] = 17;
    word(164, items);
    word(176, 1);
    for (size_t i = 0; i <= items; ++i) {
        word(616 + i * 176, i == items ? 6001 : 1000 + i);
        word(624 + i * 176, i + 1);
    }
    auto mission = bhd::parse(data, "BH00");
    assert(mission.objects.size() == items + 1 && mission.actorStart == items);
    for (size_t i = 0; i < items; ++i)
        assert(mission.objects[i].type == int(1000 + i));
    assert(mission.start.id == items + 1);
    std::cout << "3000 distinct item types and player start preserved\n";
}
