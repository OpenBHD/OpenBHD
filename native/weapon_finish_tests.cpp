#include "weapon_finish.hpp"
#include "material.hpp"
#include <cassert>
#include <iostream>
#include <set>

using namespace bhd;

int main(int argc, char **argv) {
    assert(argc == 2);
    const std::filesystem::path root = argv[1];
    struct Item {
        const char *archive, *name, *digest;
    };
    constexpr Item items[] = {
#include "../weapons/catalog.inc"
    };
    unsigned models = 0, textures = 0;
    for (auto &item : items) {
        std::string file = item.name;
        if (file.find("_1st.3di") == std::string::npos)
            continue;
        auto raw = member(root / item.archive, file);
        auto data = sights::model(std::string(raw.begin(), raw.end()), file);
        Bytes converted(data.begin(), data.end());
        assert(!WeaponFinish(file, converted).ready());
        assert(!WeaponFinish("other.3di", converted, true).ready());
        WeaponFinish finish(file, converted, true);
        assert(finish.ready());
        auto mesh = modelMesh(root, file);
        assert(!mesh.empty());
        MaterialLoad active(true);
        auto enhanced = modelMesh(root, file);
        assert(mesh.size() == enhanced.size());
        std::map<const Bytes *, const Bytes *> used;
        auto same = [](Vertex v, Vertex w) { return v.x == w.x && v.y == w.y && v.z == w.z; };
        for (size_t i = 0; i < mesh.size(); ++i) {
            auto &t = mesh[i];
            auto &e = enhanced[i];
            assert(same(t.a, e.a) && same(t.b, e.b) && same(t.c, e.c));
            assert(t.object == e.object && t.joint == e.joint && t.cutout == e.cutout && !t.surface);
            for (size_t j = 0; j < 3; ++j)
                assert(same(t.uv[j], e.uv[j]) && same(t.normals[j], e.normals[j]));
            if (t.texture) {
                assert(e.texture && e.surface && e.surface->levels.size() == 12);
                auto binding = used.emplace(t.texture.get(), e.texture.get());
                assert(binding.first->second == e.texture.get());
            } else {
                assert(!e.texture);
            }
        }
        const size_t p = 236 + 48 * sights::u(data, 176);
        std::set<std::string> names;
        for (unsigned i = 0; i < sights::u(data, p); ++i) {
            auto name = data.substr(p + 4 + i * 60, 32);
            name.resize(name.find(".tga"));
            name += ".dds";
            auto key = name;
            for (auto &c : key)
                c = char(std::tolower(static_cast<unsigned char>(c)));
            if (!names.insert(key).second)
                continue;
            auto dds = member(root / item.archive, key);
            auto original = dds;
            // Medkit and satchel list a spare canvas atlas never drawn
            // by the first LOD. It should not start a texture conversion.
            auto found = std::find_if(used.begin(), used.end(),
                                      [&](auto &pair) { return *pair.first == dds; });
            if (found == used.end()) {
                assert(key == "icnvsmlt.dds");
                assert(!finish.apply(name, dds));
                continue;
            }
            assert(!finish.apply("unrelated.dds", dds) && dds == original);
            Bytes invalid(128);
            assert(!finish.apply(name, invalid) && invalid == Bytes(128));
            dds = *found->second;
            assert(original != dds);
            std::string encoded(dds.begin(), dds.end());
            assert(encoded.substr(84, 4) == "DXT5" && sights::u(encoded, 28) == 12);
            auto w = sights::u(encoded, 16), h = sights::u(encoded, 12);
            std::string src(original.begin(), original.end());
            assert(std::max(w, h) == 2048 && w * sights::u(src, 12) == h * sights::u(src, 16));
            size_t end = 128;
            for (int mip = 0; mip < 12; ++mip) {
                end += std::size_t(std::max(4u, w)) * std::max(4u, h);
                w = std::max(1u, w / 2);
                h = std::max(1u, h / 2);
            }
            assert(end == dds.size());
            unsigned changed = 0;
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    double u = (x + .5) / 32., v = (y + .5) / 32.;
                    changed += texel(original, u, v) != texel(dds, u, v);
                }
            assert(changed > 100);
            ++textures;
        }
        std::cout << file << " " << used.size() << std::endl;
        ++models;
    }
    assert(models == 29 && textures == 40);
    std::cout << models << " first-person models, " << textures << " material bindings\n";
}
