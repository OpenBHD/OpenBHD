// Observe the normal scene in an isolated, fixed-step session. No profile or saves.
#include "../native/playtest.hpp"
#include "../native/session.hpp"
#include <algorithm>
#include <iostream>
#include <iomanip>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using namespace bhd;
namespace fs = std::filesystem;
namespace {
unsigned integer(const fs::path &arg, unsigned limit) {
    std::string s = arg.string();
    if (s.empty() || s.size() > 5 || s.find_first_not_of("0123456789") != std::string::npos ||
        std::stoul(s) > limit)
        throw std::runtime_error("Invalid trace argument");
    return unsigned(std::stoul(s));
}

int mask(const std::array<bool, 8> &flags) {
    int result = 0;
    for (unsigned i = 0; i < flags.size(); ++i)
        if (flags[i]) result |= 1 << i;
    return result;
}

void report(const Session &s, unsigned tick, std::vector<int> &old, unsigned watch) {
    const auto &p = s.player;
    const auto &events = s.scene.missionEvents();
    std::cout << tick << ' ' << p.x << ' ' << p.y << ' ' << p.z << ' ' << p.health << ' ' << p.carrier
              << ' ' << events.fired << ' ' << events.unsupported << ' ' << int(events.result)
              << ' ' << mask(events.visible) << ' ' << mask(events.completed) << ' ' << mask(events.failed);
    if (watch) {
        const auto &objects = s.scene.positions();
        auto it = std::find_if(objects.begin(), objects.end(), [&](auto &o) { return unsigned(o.id) == watch; });
        if (it == objects.end()) throw std::runtime_error("Missing watch object");
        std::cout << ' ' << it->x << ' ' << it->y << ' ' << it->z << ' ' << int(it->alive)
                  << ' ' << it->team << ' ' << it->group << ' ' << it->route << ' ' << it->waypoint;
    }
    std::cout << " |";
    for (size_t i = 0; i < old.size(); ++i) {
        int value = events.triggered[i] ? 2 : events.latched(i) ? 1 : 0;
        if (old[i] != value) std::cout << ' ' << i << ':' << value;
        old[i] = value;
    }
    std::cout << '\n';
}

void capture(Session &s, const Terrain &t) {
    constexpr int w = 960, h = 540;
    std::vector<uint32_t> pixels(w*h);
    s.scene.draw(t, s.player, s.pitch, 1., w, h, pixels.data());
    std::cout.write(reinterpret_cast<const char *>(pixels.data()), pixels.size()*sizeof(uint32_t));
}
}

#include "debug.inl"

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    _setmode(_fileno(stdout), _O_BINARY);
#else
int main(int argc, char **argv) {
#endif
    try {
        if (argc != 8)
            throw std::runtime_error("Usage: trace GAME MAP.bms BASE START TICKS WATCH trace|capture|debug");
        const fs::path root(argv[1]);
        Playtest test;
        test.bms = argv[2];
        test.base = fs::path(argv[3]).string();
        test.start = int(integer(argv[4], 4));
        const unsigned limit = integer(argv[5], 600), watch = integer(argv[6], 65535);
        const bool render = fs::path(argv[7]) == "capture";
        const bool debug = fs::path(argv[7]) == "debug";
        const auto codes = catalog(root);
        if (!test.start || (!debug && !render && fs::path(argv[7]) != "trace") ||
            std::find(codes.begin(), codes.end(), test.base) == codes.end())
            throw std::runtime_error("Check trace mode, start and mission");
        auto mission = test.load();
        if (mission.events.size() > 4096) throw std::runtime_error("Too many events to trace");
        auto terrain = loadTerrain(root, mission);
        Session session;
        std::cout << std::setprecision(12);
        if (debug) {
            Probe probe(mission.events.size());
            session.begin(root, mission, terrain, false);
            return debugSession(session, terrain, probe);
        }
        session.begin(root, mission, terrain, false);
        std::vector<int> old(mission.events.size());
        for (unsigned tick = 0;; ++tick) {
            if (!render) report(session, tick, old, watch);
            if (tick == limit || session.ended()) break;
            session.apply(terrain, session.input(Action::Frame, .05));
        }
        if (render) capture(session, terrain);
        return std::cout ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
