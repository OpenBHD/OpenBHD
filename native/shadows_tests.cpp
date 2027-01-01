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
    assert(shadows.shade({-1.3, .84, 0}, true) > .38);
    assert(shadows.shade({32, 0, 0}, true) == 0);
    assert(shadows.shade({-31.99, 0, 0}, true) == 0);
    // A transparent texel crossing a strip boundary must still cut a hole.
    auto texture = std::make_shared<Bytes>(Bytes{'R','G','B','A',1,0,0,0,1,0,0,0,0,0,0,0});
    mesh->front().texture = texture;
    mesh->front().cutout = true;
    world.objects[0].position.x = 1.3;
    shadows.build(world, {}, weather, false);
    assert(shadows.shade({0, .84, 0}) == 0);
    mesh->front().cutout = false;
    shadows.build(world, {}, weather, false);
    assert(shadows.shade({-.09, .84, 0}) > .38 && shadows.shade({.09, .84, 0}) > .38);
    world.objects[0].position.x = 0;
    Terrain terrain;
    terrain.hasHeight = true;
    terrain.side = 1;
    terrain.sectors = {1};
    terrain.depths.assign(1024 * 1024, 256);
    auto slope = [&] { return shadows.terrainShade(terrain, 5, -5, 1); };
    double flat = slope();
    terrain.depths[terrain.index(6, 5)] = 384;
    terrain.depths[terrain.index(4, 5)] = 128;
    assert(slope() > flat);
    shadows.build(world, {}, weather, true);
    assert(slope() < flat);
    shadows.build(world, {}, weather, false);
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
    assert(slope() == flat);
}
