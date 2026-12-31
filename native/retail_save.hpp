#pragma once
#include "runtime.hpp"
#include <fstream>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace bhd {
struct RetailSave {
    std::string code;
    uint32_t ticks, events, triggers, actions;
    double x, y, z, heading;
    std::optional<int> magazine, reserve;
    struct Actor {
        uint32_t id;
        double x, y, z, heading;
    };
    std::vector<Actor> actors;
    std::vector<Record> orders;
    std::vector<uint8_t> eventState;
};

// The 1.4.0.20 BMX stores a directory, then records of different strides.
// Interpret only the fields checked against original saves. Never map a
// retail structure onto a native pointer or use stored runtime addresses.
inline RetailSave parseRetailSave(const Bytes &data, bool includeActors = false) {
    auto check = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Invalid or unsupported retail BMX save");
    };
    check(data.size() >= 1064 && data.size() <= 64 * 1024 * 1024);
    auto word = [&](size_t p) {
        check(p <= data.size() - 4);
        return uint32_t(data[p]) | uint32_t(data[p + 1]) << 8 | uint32_t(data[p + 2]) << 16 |
               uint32_t(data[p + 3]) << 24;
    };
    check(word(0) == 1064 && word(4) == 0x42313037 && !data[20]);
    std::string file(data.begin() + 8, data.begin() + 20);
    // Loose Instant Action saves retain the case of the installed filename.
    for (size_t i = 0; i < file.size(); ++i) {
        if (i < 6 && file[i] >= 'a' && file[i] <= 'z')
            file[i] -= 'a' - 'A';
        if (i > 8 && file[i] >= 'A' && file[i] <= 'Z')
            file[i] += 'a' - 'A';
    }
    bool ts = file.substr(0, 6) == "TSBHD_";
    check((ts || file.substr(0, 6) == "SPBHD_") && file.substr(8) == ".bms");
    check(file[6] >= '0' && file[6] <= '9' && file[7] >= '0' && file[7] <= '9');
    RetailSave result{};
    result.code = (ts ? "TS" : "BH") + file.substr(6, 2);
    result.ticks = word(80);
    struct Section {
        size_t start, end;
        uint32_t count;
    };
    auto section = [&](size_t off, uint32_t stride) {
        size_t pos = word(off);
        uint32_t count = word(off + 4);
        check(word(off + 8) == stride && pos >= 1064 && pos <= data.size());
        check(count <= (data.size() - pos) / stride);
        return Section{pos, pos + size_t(count) * stride, count};
    };
    auto player = section(264, 3656);
    auto inventory = section(296, 1360);
    auto events = section(520, 24);
    auto triggers = section(536, 32);
    auto actions = section(552, 32);
    auto trailer = section(792, 16);
    check(player.count == 1 && inventory.count == 1 && player.end + 1460 == inventory.start);
    check(inventory.end <= events.start && events.end == triggers.start && triggers.end == actions.start);
    check(actions.end <= trailer.start && trailer.count == 1 && trailer.end == data.size());
    auto heading = [&](size_t at) {
        return std::fmod(450. - word(at + 16) * (360. / 4294967296.), 360.);
    };
    // Optional diagnostics only. The three observed actor partitions are
    // contiguous in this order. Never interpret their process addresses.
    if (includeActors) {
        auto first = section(248, 1460);
        auto second = section(216, 1460);
        auto third = section(232, 1460);
        check(first.start == 1064 && first.end == second.start && second.end == third.start &&
              third.end == player.start);
        for (size_t at = first.start; at < third.end; at += 1460)
            result.actors.push_back({word(at + 36), int32_t(word(at + 4)) / 65536.,
                                     int32_t(word(at + 8)) / 65536., int32_t(word(at + 12)) / 65536.,
                                     heading(at)});
    }
    // The two preceding fields in the live table contain process addresses.
    // Only read the state byte and never follow those pointers.
    for (size_t pos = events.start; pos < events.end; pos += 24)
        result.eventState.push_back(data[pos + 20]);
    result.events = events.count;
    result.triggers = triggers.count;
    result.actions = actions.count;
    // Unlike the live trigger operands, these match the authored action
    // records byte for byte in the observed BH01, BH02 and TS01 saves.
    result.orders.resize(actions.count);
    size_t offset = actions.start;
    for (auto &row : result.orders)
        for (auto &v : row) {
            v = int32_t(word(offset));
            offset += 4;
        }

    // The player actor follows the player record, outside its declared stride.
    size_t actor = player.end;
    check(word(actor + 36) == 10000 && word(actor + 32) == word(player.start));
    result.x = int32_t(word(actor + 4)) / 65536.;
    result.y = int32_t(word(actor + 8)) / 65536.;
    result.z = int32_t(word(actor + 12)) / 65536.;
    result.heading = heading(actor);
    // The observed M16 and G3 slots share the same reserve counter. A zero
    // magazine can also indicate an unissued weapon, so leave it unknown.
    auto inv = [&](size_t off) { return word(inventory.start + off); };
    bool m16 = result.code == "BH02" && !inv(1016) && inv(1040) && inv(1040) <= 30;
    bool g3 = result.code == "TS01" && !inv(1040) && inv(1016) && inv(1016) <= 20;
    if ((m16 || g3) && inv(1080) <= 300 && inv(1012) == 1 && inv(1036) == 3) {
        result.magazine = int(inv(m16 ? 1040 : 1016));
        result.reserve = int(inv(1080));
    }
    return result;
}

inline RetailSave readRetailSave(const std::filesystem::path &path, bool includeActors = false) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto length = file.tellg();
    if (!file || length < 1064 || length > 64 * 1024 * 1024)
        throw std::runtime_error("Cannot read a retail BMX save of this size");
    Bytes data(static_cast<size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char *>(data.data()), std::streamsize(data.size())))
        throw std::runtime_error("Incomplete retail BMX save");
    return parseRetailSave(data, includeActors);
}
inline void checkRetailActions(const RetailSave &saved, const Mission &map) {
    if (saved.code != map.code)
        throw std::runtime_error("Snapshot mission identifier mismatch");
    size_t triggers = 0, actions = 0;
    for (const auto &event : map.events) {
        triggers += event.triggers.size();
        for (const auto &row : event.actions) {
            if (actions >= saved.orders.size() || saved.orders[actions] != row)
                throw std::runtime_error("Saved actions differ from installed mission at row " +
                                         std::to_string(actions));
            ++actions;
        }
    }
    if (saved.events != map.events.size() || saved.triggers != triggers || saved.actions != actions)
        throw std::runtime_error("Saved event table sizes differ from installed mission");
}
} // namespace bhd
