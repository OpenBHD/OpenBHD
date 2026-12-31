// Fixed-step launcher timing probe for loose Weapons Range South missions.
#include "../playtest.hpp"
#include "../session.hpp"
#include "../rockets.hpp"
#include <iomanip>
#include <iostream>

using namespace bhd;
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
#else
int main(int argc, char **argv) {
#endif
    try {
        if (argc != 3)
            throw std::runtime_error("Usage: trace_launcher GAME MAP.bms");
        const std::filesystem::path root(argv[1]);
        Playtest test;
        test.bms = argv[2];
        test.base = "BH00";
        test.start = 1;
        auto m = test.load();
        auto terrain = loadTerrain(root, m);
        Session s;
        s.begin(root, m, terrain, false);
        std::cout << "seconds,type,ssn,x,y,z\n" << std::fixed << std::setprecision(2);
        for (int tick = 1; tick <= 1100 && !s.ended(); ++tick) {
            s.apply(terrain, s.input(Action::Frame, .05));
            for (const auto &o : s.scene.shots()) {
                if (o.type != Rockets::soldier && o.type != -1)
                    continue;
                std::cout << tick * .05 << (o.type == -1 ? ",blast," : ",launch,")
                          << (o.type == -1 ? 0 : o.id) << ',' << o.x << ',' << o.y
                          << ',' << o.z << '\n';
            }
        }
        return std::cout ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
