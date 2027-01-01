// Run an x64 opening and compare its event latches with a retail save.
// Match inputs separately. Player movement, firing and difficulty affect the result.
#include "retail_save.hpp"
#include "playtest.hpp"
#include "session.hpp"
#include <algorithm>
#include <charconv>
#include <iostream>
#include <iomanip>

using namespace bhd;
namespace fs = std::filesystem;
static bool compare(const fs::path &root, const fs::path &path,
                    const std::vector<int> &ids, const fs::path &loose,
                    uint32_t begin, uint32_t end) {
    auto saved = readRetailSave(path, !ids.empty());
    Playtest probe;
    probe.bms = loose;
    probe.base = saved.code;
    auto map = loose.empty() ? load(root, saved.code) : probe.load();
    checkRetailActions(saved, map);
    if (saved.ticks > 62 * 3600)
        throw std::runtime_error("Outside the first hour of simulation");
    auto terrain = loadTerrain(root, map);
    Session s;
    s.begin(root, map, terrain, false);
    // The retail slot timer advances once per 62 ticks. Preserve the fractional
    // part and compare positions separately from the event state.
    uint32_t ticks = 0;
    while (!s.ended() && ticks < saved.ticks) {
        auto input = s.input(Action::Frame, 1. / 62);
        input.forward = ticks >= begin && ticks < end;
        s.apply(terrain, input);
        ++ticks;
    }
    const auto &events = s.scene.missionEvents();
    std::cout << saved.code << " tick " << saved.ticks << " position difference "
              << std::fixed << std::setprecision(3)
              << std::hypot(saved.x - s.player.x, saved.y - s.player.y, saved.z - s.player.z) << " m";
    if (s.ended())
        std::cout << " ended at " << ticks;
    for (int id : ids) {
        std::cout << "\n  SSN " << id;
        auto retail = [=](const auto &o) { return o.id == unsigned(id); };
        auto native = [=](const auto &o) { return o.id == id; };
        const auto &objects = s.scene.positions();
        if (std::count_if(saved.actors.begin(), saved.actors.end(), retail) != 1 ||
            std::count_if(objects.begin(), objects.end(), native) != 1) {
            std::cout << " absent or ambiguous";
            continue;
        }
        const auto &r = *std::find_if(saved.actors.begin(), saved.actors.end(), retail);
        const auto &o = *std::find_if(objects.begin(), objects.end(), native);
        const double heading = std::fmod(360. + std::fmod(o.heading, 360.), 360.);
        std::cout << " retail " << r.x << ' ' << r.y << ' ' << r.z
                  << " native " << o.x << ' ' << o.y << ' ' << o.z
                  << " horizontal difference " << std::hypot(o.x - r.x, o.y - r.y)
                  << " m, native route " << o.route << " point " << o.waypoint
                  << ", heading retail " << r.heading << " native " << heading
                  << " difference " << std::abs(std::remainder(o.heading - r.heading, 360.)) << " degrees";
    }
    size_t errors = 0, compared = 0;
    for (size_t i = 0; i < saved.events; ++i) {
        // The editor may append a blank record. It has no simulated rule.
        if (map.events[i].actions.empty() && map.events[i].triggers.empty())
            continue;
        ++compared;
        if (saved.eventState[i] == unsigned(events.latched(i)))
            continue;
        std::cout << "\n  event " << i << " retail " << unsigned(saved.eventState[i])
                  << " native " << events.latched(i);
        if (!events.implemented[i])
            std::cout << " unsupported";
        ++errors;
    }
    std::cout << "\n  " << compared - errors << " of " << compared
              << " event states matched" << std::endl;
    return !errors && !s.ended();
}
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
#else
int main(int argc, char **argv) {
#endif
    try {
        int i = 1;
        fs::path loose;
        if (i + 1 < argc && fs::path(argv[i]) == "--map") {
            loose = argv[i + 1];
            if (loose.empty())
                throw std::runtime_error("Missing loose map path");
            i += 2;
        }
        uint32_t first = 0, stop = 0;
        if (i < argc && fs::path(argv[i]) == "--forward") {
            auto tick = [&] {
                if (++i >= argc)
                    throw std::runtime_error("Expected two forward movement ticks");
                auto arg = fs::path(argv[i]).u8string();
                uint32_t value = 0;
                auto end = arg.data() + arg.size();
                auto result = std::from_chars(arg.data(), end, value);
                if (result.ec != std::errc{} || result.ptr != end || value > 62 * 3600)
                    throw std::runtime_error("Expected a tick in the first hour");
                return value;
            };
            first = tick();
            stop = tick();
            if (stop <= first)
                throw std::runtime_error("Forward movement must end after it starts");
            ++i;
        }
        std::vector<int> ids;
        while (i + 1 < argc && fs::path(argv[i]) == "--actor") {
            auto arg = fs::path(argv[i + 1]).u8string();
            int id = 0;
            auto end = arg.data() + arg.size();
            auto result = std::from_chars(arg.data(), end, id);
            if (result.ec != std::errc{} || result.ptr != end || id <= 0 || id > 65535)
                throw std::runtime_error("Expected a positive 16-bit actor SSN");
            ids.push_back(id);
            i += 2;
        }
        if (argc - i < 2)
            throw std::runtime_error("Usage: compare_events [--map MAP.bms] [--forward FIRST STOP] [--actor SSN] GAME SAVE.bmx [more saves...]");
        fs::path root(argv[i++]);
        bool ok = true;
        for (; i < argc; ++i)
            ok &= compare(root, argv[i], ids, loose, first, stop);
        return ok ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 2;
    }
}
