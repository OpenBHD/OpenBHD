#include "shadows.hpp"
#include <cassert>
using namespace bhd;
int main() {
    Shadows shadows;
    World world;
    auto mesh = std::make_shared<std::vector<Triangle>>();
    mesh->push_back({{-1, 2, -1}, {1, 2, -1}, {0, 2, 1}, 0, -1});
    world.objects.push_back({0, 0, {0, 0, 0}, 1, 0, 3, mesh});
    WacRuntime::Weather weather;
    weather.sun = {110, 110, 110};
    shadows.build(world, {}, weather, false);
    assert(shadows.shade({-1.3, .84, 0}) > .38);
    assert(shadows.shade({0, 0, 2}) == 0);
    assert(shadows.shade({0, 0, 0}) == 0);
    world.objects[0].position.x += 3;
    shadows.build(world, {}, weather, false);
    assert(!shadows.shade({-1.3, .84, 0}) && shadows.shade({1.7, .84, 0}) > .38);
    world.objects[0].visible = false;
    shadows.build(world, {}, weather, false);
    assert(!shadows.shade({1.7, .84, 0}));
    weather.sunIntensity = 0;
    world.objects[0].visible = true;
    shadows.build(world, {}, weather, false);
    assert(!shadows.shade({1.7, .84, 0}));
}
