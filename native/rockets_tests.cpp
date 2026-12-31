#include "rockets.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;
int main() {
    for (bool legacy : {false, true}) {
        Rockets rounds(legacy);
        assert(rounds.launch(1, {}, {0, 1, 0}));
        double y = 0;
        for (int i = 0; i < 15; ++i)
            rounds.step(.05, [](int, Vertex, Vertex, double l, int &) { return l; },
                        [&](Vertex, Vertex end) { y = end.y; },
                        [](int, int, Vertex, Vertex) { assert(false); });
        assert(std::abs(y - (legacy ? 67.5 : 37.5)) < 1.e-7);
    }
    for (double dt : {.1, .05, 1. / 60, 1. / 144}) {
        Rockets rounds;
        assert(!rounds.launch(1, {}, {}));
        assert(rounds.launch(1, {0, 0, 1}, {0, 5, 0}));
        int blasts = 0;
        double total = 0;
        for (int i = 0; i < 1000; ++i)
            rounds.step(
                dt,
                [](int id, Vertex o, Vertex d, double len, int &hit) {
                    assert(id == 1 && d.y == 1);
                    if (o.y + len > 36.02) {
                        hit = 23;
                        return 36.02 - o.y;
                    }
                    return len;
                },
                [&](Vertex a, Vertex b) {
                    assert(std::abs(a.y - total) < 1.e-7);
                    total += b.y - a.y;
                },
                [&](int source, int hit, Vertex p, Vertex) {
                    assert(source == 1 && hit == 23 && std::abs(p.y - 36.02) < 1.e-7);
                    ++blasts;
                });
        assert(blasts == 1 && std::abs(total - 36.02) < 1.e-7);
    }
    Rockets rounds;
    for (int i = 0; i < 32; ++i)
        assert(rounds.launch(i, {}, {1, 0, 0}));
    assert(!rounds.launch(1, {}, {1, 0, 0}));
    for (int i = 0; i < 100; ++i)
        rounds.step(
            .1, [](int, Vertex, Vertex, double l, int &) { return l; }, [](Vertex, Vertex) {},
            [](int, int, Vertex, Vertex) { assert(false); });
    assert(rounds.launch(1, {}, {1, 0, 0}));
    assert(Rockets::damage(0) > 100 && Rockets::damage(3) < 100 && !Rockets::damage(5));
    std::cout << "Rocket sweep, lifetime and radius passed\n";
}
