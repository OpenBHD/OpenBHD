#include "hud.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <set>

using namespace bhd;

static void bounds() {
    constexpr size_t lod = 236, header = lod + 136, points = header + 60;
    constexpr size_t indices = points + 3 * 12 + 16;
    Bytes b(indices + 12);
    auto put = [&](size_t pos, auto value) {
        std::memcpy(b.data() + pos, &value, sizeof value);
    };
    std::memcpy(b.data(), "GPM\x02", 4);
    b[28] = 1;
    b[208] = 1;
    b[header + 20] = 3;
    b[header + 28] = 1;
    b[header + 36] = 1;
    put(points + 12, 8.f);
    put(points + 24 + 8, 4.f);
    b[indices + 1] = 1;
    b[indices + 2] = 2;
    auto mask = buildingFootprint(b, lod);
    assert(mask.size() == 1 && mask.front().size() == 1);
    assert(buildingFootprint(b, SIZE_MAX).empty());
    auto withChunk = b;
    withChunk.insert(withChunk.begin() + header, 116, 0);
    withChunk[header + 1] = 1;
    withChunk[header + 4] = 108;
    assert(buildingFootprint(withChunk, lod).size() == 1);
    withChunk[header + 4] = 156;
    assert(buildingFootprint(withChunk, lod).empty());
    withChunk[header + 7] = 255;
    assert(buildingFootprint(withChunk, lod).empty());
    b[indices] = 3;
    assert(buildingFootprint(b, lod).empty());
    b[indices] = 0;
    put(points, std::numeric_limits<float>::infinity());
    assert(buildingFootprint(b, lod).empty());
    put(points, 0.f);
    put(lod, UINT32_MAX);
    assert(buildingFootprint(b, lod).empty());
    put(lod, 0u);
    while (!b.empty()) {
        b.pop_back();
        assert(buildingFootprint(b, lod).empty());
    }
}

static void retail(const std::filesystem::path &root) {
    // Load each campaign building type once. Mission repeats should share
    // geometry, and models without supported volumes keep their roof mesh.
    Mission buildings;
    std::set<int> types;
    for (auto &code : catalog(root))
        for (auto &o : load(root, code).objects)
            if (mapBuilding(o.type) && types.insert(o.type).second)
                buildings.objects.push_back(o);
    auto models = loadWorld(root, buildings);
    size_t decoded = 0;
    for (const auto &o : models.objects) {
        assert(o.mesh && !o.mesh->empty());
        if (!o.footprint)
            continue;
        ++decoded;
        for (const auto &volume : *o.footprint)
            for (const auto &tri : volume)
                for (auto v : tri)
                    assert(std::isfinite(v.x + v.y + v.z));
    }
    assert(decoded > 0);
    for (int type : {1188, 4206}) {
        auto building = std::find_if(models.objects.begin(), models.objects.end(),
                                     [type](const Instance &o) { return o.type == type; });
        assert(building != models.objects.end() && building->footprint);
        // Volume 11 on mctargcd is a vertical quad with no projected area.
        assert(building->footprint->size() == (type == 1188 ? 10 : 4));
    }
    auto m = load(root, "BH08");
    auto world = loadWorld(root, m);
    auto east = std::find_if(world.objects.begin(), world.objects.end(), [&](const auto &o) {
        return m.objects[o.object].id == 13 && o.type == 1088;
    });
    assert(east != world.objects.end() && east->footprint && east->footprint->size() == 15);
    Player p(m.start);
    Rifle rifle;
    Hud hud(root / "localres.pff");
    Terrain t;
    std::vector<uint32_t> pixels(1024 * 768);
    auto draw = [&] {
        std::fill(pixels.begin(), pixels.end(), 0);
        hud.draw(pixels.data(), 1024, 768, m, p, t, rifle, "", nullptr, nullptr, &world);
    };
    auto gray = [&](int dx, int dy) {
        auto c = pixels[(604 + dy) * 1024 + 916 + dx];
        return (c & 255) >= 150 && ((c >> 16) & 255) >= 150;
    };
    // Radio Aidid east block. The lower volume fills the gap visible
    // between the two upper roofs. The road and internal seam stay open.
    draw();
    assert(gray(54, -17) && gray(54, 7) && gray(54, 29));
    assert(!gray(37, 7));
    int gap = 0;
    for (int y = -11; y <= -3; ++y)
        gap += !gray(54, y);
    assert(gap == 1);
    east->footprint.reset();
    draw();
    assert(!gray(54, 7));
    std::cout << decoded << " campaign building types with radar volumes\n";
}

int main(int argc, char **argv) {
    bounds();
    if (argc > 1)
        retail(argv[1]);
}
