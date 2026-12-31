#include "discovery.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace bhd::lan;

static void describe(const Listing &s) {
    std::cout << (s.mode == 0 ? "Deathmatch"
                  : s.mode == 1 ? "Team Deathmatch"
                  : s.cooperative() ? "Cooperative"
                                    : "Mode " + std::to_string(s.mode))
              << (s.dedicated ? "  Dedicated" : "")
              << "  " << s.players << " of " << s.limit << (s.full() ? "  Full" : "") << "  ";
    // The host's ANSI code page is unknown. Keep terminal output printable.
    constexpr char hex[] = "0123456789ABCDEF";
    for (unsigned char c : s.name) {
        if (c >= 128 || c == '\\')
            std::cout << "\\x" << hex[c >> 4] << hex[c & 15];
        else
            std::cout << c;
    }
    std::cout << '\n';
}

int main(int argc, char **argv) try {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "--decode" && argc == 3) {
        std::ifstream input(argv[2], std::ios::binary);
        if (!input)
            throw std::runtime_error("Cannot open reply file");
        std::array<uint8_t, replySize + 1> data{};
        input.read(reinterpret_cast<char *>(data.data()), data.size());
        auto game = parse(data.data(), size_t(input.gcount()));
        if (input.bad() || !game)
            throw std::runtime_error("Invalid LAN reply");
        describe(*game);
        return 0;
    }
    bool coopOnly = argc > 2 && std::string(argv[argc - 1]) == "--coop";
    int count = argc - int(coopOnly);
    if ((mode == "--host" && count == 3 && *argv[2]) || (mode == "--lan" && count == 2)) {
        auto servers = discover(mode == "--host" ? argv[2] : "", coopOnly);
        for (const auto &server : servers) {
            std::cout << server.address << "  " << server.elapsedMs << " ms  ";
            describe(server.game);
        }
        if (servers.empty())
            std::cout << "No matching sessions found.\n";
        return 0;
    }
    std::cout << "bhd-lan --host IPv4 [--coop]\n"
                 "bhd-lan --lan [--coop]\n"
                 "bhd-lan --decode REPLY.bin\n";
    return mode == "--help" || argc == 1 ? 0 : 2;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
