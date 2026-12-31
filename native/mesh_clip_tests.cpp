#include "raster.hpp"
#include <cassert>

using namespace bhd;

struct Capture final : MeshSink {
    int count = 0;
    void submit(const Raster &, const Triangle &tri, Vertex a, Vertex b, Vertex c,
                Vertex, Vertex, Vertex) override {
        ++count;
        int i = 0;
        for (auto v : {a, b, c}) {
            assert(v.z >= .035 - 1e-12);
            assert(std::abs(tri.uv[i].x - v.x) < 1e-12);
            assert(std::abs(tri.uv[i].y - v.y) < 1e-12);
            ++i;
        }
    }
    void flush(const Raster &) override {}
};

int main() {
    Capture capture;
    Raster r{640, 360, 320, 180, nullptr, nullptr, {}, {}, {}};
    r.sink = &capture;
    Triangle t{};
    t.surface = std::make_shared<Surface>(Finish::Paint, Bytes{});
    t.uv = {Vertex{0, 0, 0}, Vertex{1, 0, 0}, Vertex{0, 1, 0}};
    auto check = [&](double a, double b, double c, int expected) {
        capture.count = 0;
        r.triangle({0, 0, a}, {1, 0, b}, {0, 1, c}, t);
        assert(capture.count == expected);
    };
    check(2, 2, 2, 1);
    check(-1, 2, 2, 2);
    check(-1, -1, 2, 1);
    check(-1, -1, -1, 0);
}
