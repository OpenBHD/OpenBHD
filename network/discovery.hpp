#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bhd::lan {
// LAN IP > Search, combined retail build 1.4.0.20.
inline constexpr uint16_t port = 17479;
inline constexpr std::array<uint8_t, 28> query{
    0xa0, 0xf1, 0x88, 0xce, 0x10, 0x10, 0x18, 0, 0, 0, 0, 0, 0, 0,
    0,    0,    0,    0,    0,    0,    0,    0, 0, 0, 4, 0, 1, 0};
inline constexpr size_t replySize = 288;

struct Listing {
    std::string name;
    uint32_t players, limit, mode;
    bool dedicated;
    bool cooperative() const { return mode == 2; }
    bool full() const { return players == limit; }
};

// A reply's first four bytes are opaque. The observed type and size
// fields follow them. Read integers independently of alignment and CPU.
inline std::optional<Listing> parse(const uint8_t *data, size_t size) {
    // Each of these header bytes varies in its low bit between sessions.
    if (!data || size != replySize || (data[4] & 0xfe) != 0x10 || (data[5] & 0xfe) != 0x10 ||
        (data[6] & 0xfe) != 0x1c || (data[7] & 0xfe) != 0)
        return {};
    auto word = [&](size_t offset) {
        return uint32_t(data[offset]) | uint32_t(data[offset + 1]) << 8 |
               uint32_t(data[offset + 2]) << 16 | uint32_t(data[offset + 3]) << 24;
    };
    // Dedicated servers reserve one slot for themselves. An empty
    // four-player server advertises 1 of 5. Serve and Play counts the host.
    auto dedicated = word(272);
    if (word(276) != 0x01040014 || dedicated > 1 || word(40) < dedicated ||
        word(36) <= dedicated || word(36) > 256 + dedicated || word(40) > word(36))
        return {};
    Listing result{"", word(40) - dedicated, word(36) - dedicated, word(268), dedicated != 0};
    for (size_t i = 44; i < 108 && data[i]; ++i) {
        if (data[i] < 32 || data[i] == 127)
            return {};
        result.name.push_back(char(data[i]));
    }
    if (result.name.empty())
        return {};
    return result;
}

struct Server {
    std::string address;
    Listing game;
    unsigned elapsedMs;
};

// One instance per refresh. Addresses must be canonical dotted IPv4 from
// the UDP source. Never trust an address inside a game payload.
class Results {
    std::vector<Server> entries;

  public:
    static constexpr size_t capacity = 128;
    bool accept(const std::string &address, uint16_t sourcePort, const uint8_t *data, size_t size,
                unsigned elapsedMs, bool coopOnly = false) {
        if (sourcePort != port || entries.size() == capacity)
            return false;
        auto game = parse(data, size);
        if (!game || (coopOnly && !game->cooperative()))
            return false;
        auto known = std::find_if(entries.begin(), entries.end(),
                                  [&](const Server &item) { return item.address == address; });
        if (known != entries.end()) {
            known->game = *game;
            return true;
        }
        entries.push_back({address, *game, elapsedMs});
        return true;
    }
    const std::vector<Server> &servers() const { return entries; }
};

// An empty host means IPv4 limited broadcast. The caller must explicitly
// request a search. No background work, DNS, credentials or master server.
std::vector<Server> discover(const std::string &host, bool coopOnly = false);
} // namespace bhd::lan
