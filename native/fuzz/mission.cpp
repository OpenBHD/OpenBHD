#include "../runtime.hpp"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

// Generate synthetic v17 missions so short inputs reach the event table.
// Every valid input has a paired rejection case with a missing suffix.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 6 || size > 512)
        return 0;
    const bool coop = data[0] & 1;
    const size_t starts = coop ? 4 : 1;
    const size_t markers = data[1] % 33;
    const size_t areas = data[2] % 9;
    const size_t triggers = data[3] % 9, actions = data[4] % 9;
    const size_t end = 616 + 176 * (starts + markers);
    const size_t index = end + 20096 + 32 * areas;
    const size_t records = index + 12 + 24;
    bhd::Bytes bytes(records + 32 * (triggers + actions) + 4);
    std::copy_n("BMS\x11", 4, bytes.begin());
    bytes[139] = coop;
    bytes[172] = uint8_t(starts + markers);
    bytes[180] = 1;
    bytes[576] = uint8_t(areas);
    for (size_t i = 0; i < starts + markers; ++i) {
        auto p = 616 + i * 176;
        unsigned type = i < starts ? 6001 : 6005;
        bytes[p] = uint8_t(type);
        bytes[p + 1] = uint8_t(type >> 8);
        bytes[p + 8] = uint8_t(i + 1);
        if (i >= starts) {
            bytes[p + 73] = 1;
            bytes[p + 74] = uint8_t(i - starts);
            bytes[end + 136 + 8 + 4 * (i - starts)] = uint8_t(i);
        }
    }
    bytes[end + 136] = 2;
    bytes[end + 136 + 4] = uint8_t(markers);
    bytes[index] = 1;
    bytes[index + 4] = bytes[index + 12 + 21] = uint8_t(triggers);
    bytes[index + 8] = bytes[index + 12 + 22] = uint8_t(actions);
    std::copy_n(data + 6, std::min(size - 6, 32 * (triggers + actions)), bytes.begin() + records);
    auto mode = coop ? bhd::MapMode::Coop : bhd::MapMode::Campaign;
    auto mission = bhd::parse(bytes, "BH01", mode);
    assert(mission.objects.size() == starts + markers && mission.start.id == 1);
    assert(mission.areas.size() == areas && mission.events.size() == 1);
    assert(mission.events.front().triggers.size() == triggers);
    assert(mission.events.front().actions.size() == actions);
    assert(mission.playerPaths.size() == (markers ? 1u : 0u));
    for (size_t i = 0; i < markers; ++i)
        assert(mission.playerPaths.front().at(i) == starts + i);

    bytes.resize(data[5] == 255 ? bytes.size() - 1 : size_t(data[5]) * bytes.size() / 256);
    try {
        bhd::parse(bytes, "BH01", mode);
    } catch (const std::runtime_error &) {
        return 0;
    }
    assert(false && "Incomplete mission was accepted");
    return 0;
}
