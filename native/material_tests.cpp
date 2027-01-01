#include "raster.hpp"
#include "skinned.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;
int main(int argc, char **argv) {
    assert(surfaceType("idltf01a.dds", "", true) == Finish::Skin);
    assert(surfaceType("ADLTATAN.DDS", "", true) == Finish::Fabric);
    assert(surfaceType("a_c_skn1.dds", "", true) == Finish::Scales);
    assert(surfaceType("GBUSH1A.DDS", "", false) == Finish::Leaf);
    assert(surfaceType("rhib.dds", "rhib.3di", false) == Finish::Paint);
    assert(surfaceType("bm203.dds", "car15_1st.3di", false) == Finish::Steel);
    Surface map(Finish::Paint, {});
    assert(map.levels.empty());
    map.levels.push_back({2, 2, {0xff000000, 0xffffffff, 0x00ffffff, 0xff000000}});
    assert(map.sample(.5, .5, false, 0) == 0x808080);
    assert(map.sample(-.75, .75, true, 0) == 0x1000000);
    assert(map.sample(.75, 1.25, false, 3) == 0xffffff);
    assert(map.sample(NAN, 0, false, 0) == 0x998c75);
    map.develop();
    assert(map.relief.size() == 4);
    Facet facet;
    facet.geom = {0, 0, 1};
    facet.sun = facet.geom;
    const double warm[] = {255, 145, 30}, cool[] = {30, 145, 255};
    auto shade = [&](const double *haze) {
        return facet.shade(0x808080, {}, {}, facet.geom, map, haze);
    };
    facet.energy = 0;
    assert((shade(warm) >> 16) > (shade(cool) >> 16));
    assert((shade(warm) & 255) < (shade(cool) & 255));
    facet.energy = 1;
    auto bright = facet.shade(0xffeedd, {}, {}, facet.geom, map, warm);
    assert((bright >> 16) > ((bright >> 8) & 255));
    assert(((bright >> 8) & 255) > (bright & 255));
    assert(!MaterialLoad::current);
    if (argc > 1) {
        auto before = loadRig(argv[1], "delta01.3di");
        assert(!before.mesh.front().surface);
        {
            MaterialLoad scope(true);
            auto after = loadRig(argv[1], "delta01.3di");
            assert(after.mesh.size() == before.mesh.size());
            assert(after.mesh.front().surface->kind == Finish::Fabric);
            assert(after.mesh.back().surface->kind == Finish::Skin);
            auto animal = loadRig(argv[1], "croc.3di");
            for (auto &t : animal.mesh) {
                assert(t.surface && t.surface->kind == Finish::Scales);
                assert(t.surface->levels.size() > 1 && !t.surface->relief.empty());
            }
            MaterialLoad nested(false);
            assert(!MaterialLoad::current);
        }
        assert(!MaterialLoad::current);
    }
    std::cout << "Material binding, mip filtering and coverage passed\n";
}
