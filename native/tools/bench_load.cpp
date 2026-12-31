// Compile from native with g++ -std=c++17 -O2 tools/bench_load.cpp runtime.cpp world.cpp -o bench_load
#include "../world.hpp"
#include <chrono>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    auto codes = bhd::catalog(argv[1]);
    for (int pass = 0; pass < 4; ++pass) {
        auto start = std::chrono::steady_clock::now();
        size_t objects = 0, triangles = 0;
        for (const auto &code : codes) {
            auto mission = bhd::load(argv[1], code);
            auto world = bhd::loadWorld(argv[1], mission);
            objects += world.objects.size();
            triangles += world.triangles;
        }
        auto elapsed = std::chrono::steady_clock::now() - start;
        std::cout << codes.size() << " maps " << objects << " models " << triangles
                  << " triangles " << std::chrono::duration<double>(elapsed).count() << " s" << std::endl;
    }
}
