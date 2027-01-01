// Replay an existing journal with the normal loader. Write only to stdout.
#include "checkpoint.hpp"
#include "save_file.hpp"
#include <iomanip>
#include <iostream>

using namespace bhd;
namespace fs = std::filesystem;
namespace cp = bhd::checkpoint;

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
#else
int main(int argc, char **argv) {
#endif
    if (argc != 3) {
        std::cerr << "Usage: trace_save GAME SLOT.bhd64\n";
        return 2;
    }
    size_t step = 0;
    try {
        const fs::path root(argv[1]);
        const auto data = readSave(argv[2]);
        const auto map = load(root, cp::mission(data));
        const auto terrain = loadTerrain(root, map);
        cp::Journal history;
        double elapsed = 0;
        std::vector<int> previous(map.events.size());
        std::cout << "mission,profile,step,seconds,action,x,y,z,health,carrier,magazine,state,event_changes\n"
                  << std::fixed << std::setprecision(4);
        SimulationProfile profile = SimulationProfile::Current;
        auto label = [&] {
            return profile == SimulationProfile::Squad ? "squad" :
                   profile == SimulationProfile::Groups ? "groups" :
                   profile == SimulationProfile::Approach ? "approach" :
                   profile == SimulationProfile::Recipients ? "recipients" :
                   profile == SimulationProfile::Launcher ? "launcher" :
                   profile == SimulationProfile::Acquisition ? "acquisition" :
                   profile == SimulationProfile::Road ? "road" :
                   profile == SimulationProfile::Departure ? "departure" :
                   profile == SimulationProfile::Patrol ? "patrol" :
                   profile == SimulationProfile::Slots ? "legacy" :
                   profile == SimulationProfile::Campaign ? "campaign" : "current";
        };
        auto trace = [&](const Session &s, const Control &input, SimulationProfile attempt) {
            if (profile != attempt) {
                profile = attempt;
                elapsed = 0;
                step = 0;
                previous.assign(map.events.size(), 0);
            }
            ++step;
            elapsed += input.dt;
            const auto &p = s.player;
            const auto &events = s.scene.missionEvents();
            std::cout << map.code << ',' << label() << ',' << step << ',' << elapsed << ',' << unsigned(input.action)
                      << ',' << p.x << ',' << p.y << ',' << p.z << ',' << p.health << ',' << p.carrier
                      << ',' << s.rifle.magazine << ',' << cp::stateDigest(s) << ',';
            bool first = true;
            for (size_t i = 0; i < previous.size(); ++i) {
                int now = events.triggered[i] ? 2 : events.latched(i) ? 1 : 0;
                if (previous[i] == now)
                    continue;
                if (!first)
                    std::cout << ' ';
                first = false;
                std::cout << i << (now == 2 ? ":fired" : now ? ":pending" : ":clear");
                previous[i] = now;
            }
            std::cout << '\n';
            if (!std::cout)
                throw std::runtime_error("Trace output failed");
        };
        cp::restore(data, history, root, map, terrain, false, trace);
        std::cout.flush();
        if (!std::cout)
            throw std::runtime_error("Trace output failed");
        std::cerr << map.code << " verified " << label() << " " << step << " records\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Replay stopped after " << step << " records. " << e.what() << '\n';
        return 1;
    }
}
