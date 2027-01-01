#include "item_catalog.hpp"
#include "material.hpp"
#include "archive_batch.hpp"
#include "weapon_finish.hpp"
#include "../weapons/model.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>

namespace bhd {
namespace {
template <class T> T get(const Bytes &b, size_t p) {
    if (p > b.size() || sizeof(T) > b.size() - p)
        throw std::runtime_error("Short mesh data");
    T v;
    std::memcpy(&v, b.data() + p, sizeof v);
    return v;
}
Bytes asset(const std::filesystem::path &root, std::string name) {
    for (auto &c : name)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    for (auto f : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
        try {
            return member(root / f, name);
        } catch (const std::runtime_error &) {
        }
    }
    return {};
}
// Sample the BC1 color block common to DXT1, DXT3 and DXT5.
uint32_t sample(const Bytes &d, double u, double v, bool cutout) {
    constexpr uint32_t fallback = 0x998c75;
    if (d.size() >= 16 && !std::memcmp(d.data(), "RGBA", 4) &&
        std::isfinite(u) && std::isfinite(v)) {
        unsigned w = get<uint32_t>(d, 4), h = get<uint32_t>(d, 8);
        if (!w || !h || w > 2048 || h > 2048 || d.size() != 12 + w * h * 4)
            return fallback;
        unsigned x = unsigned((u - std::floor(u)) * w) % w;
        unsigned y = unsigned((v - std::floor(v)) * h) % h;
        auto color = get<uint32_t>(d, 12 + (y*w+x)*4);
        return cutout && (color >> 24) < 128 ? 0x1000000 : color & 0xffffff;
    }
    if (d.size() < 128 || get<uint32_t>(d, 0) != 0x20534444 || !std::isfinite(u) ||
        !std::isfinite(v))
        return fallback;
    auto kind = get<uint32_t>(d, 84);
    if (kind != 0x31545844 && kind != 0x33545844 && kind != 0x35545844)
        return fallback;
    unsigned w = get<uint32_t>(d, 16), h = get<uint32_t>(d, 12);
    if (!w || !h || w > 16384 || h > 16384)
        return fallback;
    unsigned x = unsigned((u - std::floor(u)) * w) % w, y = unsigned((v - std::floor(v)) * h) % h;
    unsigned stride = kind == 0x31545844 ? 8 : 16;
    size_t p = 128 + ((y / 4) * ((w + 3) / 4) + x / 4) * stride + stride - 8;
    if (p + 8 > d.size())
        return fallback;
    int a = get<uint16_t>(d, p), b = get<uint16_t>(d, p + 2);
    int k = (get<uint32_t>(d, p + 4) >> (2 * ((y % 4) * 4 + x % 4))) & 3;
    unsigned pixel = (y % 4) * 4 + x % 4;
    // Alpha-tested cutouts are common on plants, fences and window cards.
    if (cutout && stride == 8 && a <= b && k == 3)
        return 0x1000000;
    if (cutout && kind == 0x33545844 && ((d[p - 8 + pixel / 2] >> (4 * (pixel % 2))) & 15) < 8)
        return 0x1000000;
    if (cutout && kind == 0x35545844) {
        auto bits = get<uint64_t>(d, p - 8);
        int lo = bits & 255, hi = (bits >> 8) & 255, idx = (bits >> (16 + 3 * pixel)) & 7;
        int denom = lo > hi ? 7 : 5;
        int alpha = idx == 0      ? lo
                    : idx == 1    ? hi
                    : idx > denom ? (idx == 7 ? 255 : 0)
                                  : ((denom + 1 - idx) * lo + (idx - 1) * hi) / denom;
        if (alpha < 128)
            return 0x1000000;
    }
    auto channel = [&](int shift, int mask) {
        int l = ((a >> shift) & mask) * 255 / mask, r = ((b >> shift) & mask) * 255 / mask;
        if (k < 2)
            return k ? r : l;
        if (stride == 8 && a <= b)
            return (l + r) / 2;
        return k == 2 ? (2 * l + r) / 3 : (l + 2 * r) / 3;
    };
    return (channel(11, 31) << 16) | (channel(5, 63) << 8) | channel(0, 31);
}
using Mesh = std::vector<Triangle>;
using Textures = std::map<std::string, std::shared_ptr<const Bytes>>;
Mesh decode(const std::filesystem::path &root, const std::string &file, Textures &textures,
            std::vector<Joint> *joints = nullptr, Footprint *footprint = nullptr, ArchiveBatch *batch = nullptr) {
    Bytes b = batch ? batch->asset(file) : asset(root, file);
    if (b.size() < 236 || std::memcmp(b.data(), "GPM\x02", 4))
        return {};
    // Reuse the same iron sight mounts as Weapons Overhaul, in memory only.
    if (file.find("_1st.3di") != std::string::npos) {
        try {
            auto converted = sights::model(std::string(b.begin(), b.end()), file);
            b.assign(converted.begin(), converted.end());
        } catch (const std::wstring &) {
            throw std::runtime_error("Unsupported first-person geometry");
        }
    }
    auto u = [&](size_t p) -> size_t { return get<uint32_t>(b, p); };
    size_t count = u(136), table = 236 + 48 * u(176), nt = u(table);
    if (!count || count > 65535 || !u(28) || nt > 2048)
        return {};
    size_t p = table + 4 + 60 * nt;
    p += 136 + u(p + 4);
    size_t lod = p + 44 * count, end = lod + 136 + u(lod);
    if (end > b.size())
        return {};
    if (footprint)
        *footprint = buildingFootprint(b, lod);
    size_t m = lod + 136 + 12 * u(lod + 24), sm = m + 72 * u(lod + 16), s = sm;
    const size_t groups = u(lod + 16);
    if (groups > 65535 || sm > end)
        return {};
    std::vector<size_t> stripGroups;
    for (size_t i = 0; i < groups; ++i) {
        size_t submeshes = u(m + i * 72 + 4);
        if (s + 32 * submeshes > end)
            return {};
        for (size_t k = 0; k < submeshes; ++k, s += 32) {
            size_t n = u(s + 4) + u(s + 12);
            if (n + stripGroups.size() > (end - s) / 40)
                return {};
            stripGroups.insert(stripGroups.end(), n, i);
        }
    }
    size_t strips = stripGroups.size();
    // Each strip selects a material in this LOD. Multiple materials may
    // reference a single texture with different blend and test settings.
    size_t materials = s, materialCount = u(lod + 8);
    for (size_t i = 0; i < strips; ++i) {
        if (materials + 40 > end)
            return {};
        materials += 40 + 2 * u(materials + 8);
    }
    if (materials + 152 * materialCount > end)
        return {};
    // GPM vertices already occupy model space. The group record stores
    // an absolute rotation pivot at +28. Applying it as a translation
    // would detach the wheels and move the tail rotor twice.
    size_t motion = materials + 152 * materialCount;
    std::vector<uint16_t> binding(groups);
    std::vector<bool> hidden(groups);
    bool aircraft = false;
    if (joints && u(188) && motion + 92 * groups == end) {
        size_t names = end;
        for (size_t k = 1; k < u(28); ++k) {
            if (names + 136 > b.size())
                return {};
            names += 136 + u(names);
        }
        size_t matrices = names + 44 * u(188);
        if (matrices + 64 * u(196) > b.size())
            return {};
        for (size_t i = 1; i < groups; ++i) {
            auto rec = motion + 92 * i;
            auto channel = [&](size_t offset, const char *name) {
                auto p = rec + offset;
                auto idx = b[p + 1];
                return b[p] == 0x71 && idx < u(188) &&
                       !std::memcmp(b.data() + names + 44 * idx, name, std::strlen(name) + 1);
            };
            bool main = channel(12, "HELO_ROTOR"), tail = channel(20, "HELO_TAILROTOR");
            bool wheel = channel(12, "VEHICLE_WHEELS") || channel(20, "VEHICLE_WHEELS");
            // SPECIAL1 is shared with unrelated ship and truck mechanisms.
            // The MH53 has one pitch channel, from zero to full deployment.
            bool ramp = file == "mh53.3di" && channel(20, "VEHICLE_SPECIAL1") &&
                        get<uint16_t>(b, rec + 22) == 256 && !get<int16_t>(b, rec + 24);
            bool door = file == "pwrgenhs.3di" && channel(28, "DOOR_00") &&
                        get<uint16_t>(b, rec + 30) == 64 && !get<int16_t>(b, rec + 32) &&
                        get<int16_t>(b, rec + 34) == 4096;
            if (!main && !tail && !wheel && !ramp && !door)
                continue;
            auto origin = m + 72 * i + 28;
            Vertex pivot{get<float>(b, origin), get<float>(b, origin + 4),
                         get<float>(b, origin + 8)};
            if (!(std::abs(pivot.x) + std::abs(pivot.y) + std::abs(pivot.z) < 10000))
                return {};
            auto kind = main   ? Joint::mainRotor
                        : tail ? Joint::tailRotor
                        : door ? Joint::door
                        : ramp ? Joint::cargoRamp
                               : Joint::wheel;
            if (main || tail) {
                aircraft = true;
                // Each rotor has blades followed by a blur disc driven
                // by the same channel around the same pivot. Draw blades.
                for (auto &j : *joints)
                    if (j.kind == kind && std::abs(pivot.x - j.pivot.x) +
                                                  std::abs(pivot.y - j.pivot.y) +
                                                  std::abs(pivot.z - j.pivot.z) <
                                              .001)
                        hidden[i] = true;
                if (hidden[i])
                    continue;
            }
            bool steering =
                wheel && (channel(12, "VEHICLE_STEERING") || channel(28, "VEHICLE_STEERING"));
            Joint joint{kind, pivot, steering, main ? 0. : 1., main ? 1. : 0.};
            if (door)
                joint.travel = get<int16_t>(b, rec + 34) * (6.283185307179586 / 16384.);
            if (ramp) {
                // GPM uses 16384 units per turn. Retail -2275 moves the
                // trailing edge down to the landing gear plane.
                joint.travel = get<int16_t>(b, rec + 26) * (6.283185307179586 / 16384.);
            }
            auto axis = u(rec + 8);
            if (tail && axis < u(196)) {
                // The Black Hawk's rotor shaft is tilted ten degrees.
                size_t matrix = matrices + axis * 64;
                double x = get<float>(b, matrix), y = get<float>(b, matrix + 16);
                double length = std::hypot(x, y);
                if (length > .99 && length < 1.01) {
                    joint.axisX = x / length;
                    joint.axisY = y / length;
                }
            }
            joints->push_back(joint);
            binding[i] = uint16_t(joints->size());
        }
    }
    WeaponFinish finish(file,b,MaterialLoad::current && !joints);
    Mesh mesh;
    for (size_t strip = 0; strip < strips; ++strip) {
        size_t tex = u(s), len = u(s + 8), start = u(s + 16);
        bool chain = u(s + 12) != 0;
        s += 40;
        if (s + 2 * len > end || start >= count)
            return {};
        std::string name;
        if (tex >= materialCount)
            return {};
        size_t material = materials + 152 * tex;
        for (size_t i = 0; i < 16 && b[material + i]; ++i)
            name += char(b[material + i]);
        if (!name.empty())
            name = name.substr(0, name.rfind('.')) + ".dds";
        // Stock optical glass uses a translucent material. Leave its depth
        // open for the projected lens while retaining the opaque housing.
        if (hidden[stripGroups[strip]] ||
            ((file.find("_1st.3di") != std::string::npos || (aircraft && name.empty())) &&
             b[material + 56] == 1)) {
            s += 2 * len;
            continue;
        }
        auto slot = textures.try_emplace(name);
        if (slot.second && !name.empty()) {
            auto raw = batch ? batch->asset(name) : asset(root, name);
            finish.apply(name,raw);
            slot.first->second=std::make_shared<Bytes>(std::move(raw));
        }
        const auto &d = slot.first->second;
        auto surface = MaterialLoad::get(d,surfaceType(name,file,false));
        for (size_t j = 2; j < len; j += chain ? 1 : 3) {
            auto idx = [&](size_t i) { return start + get<uint16_t>(b, s + 2 * i); };
            auto a = idx(j - 2), c = idx(j - 1), e = idx(j);
            if (std::max({a, c, e}) >= count)
                return {};
            if (a == c || c == e || e == a)
                continue;
            if (chain && (j & 1))
                std::swap(a, c);
            size_t index = 0;
            std::array<Vertex, 3> uv{}, normals{};
            auto point = [&](size_t i) {
                size_t q = p + 44 * i;
                normals[index] = unitNormal(
                    {get<float>(b, q + 12), get<float>(b, q + 16), get<float>(b, q + 20)});
                uv[index++] = {get<float>(b, q + 28), get<float>(b, q + 32), 0};
                Vertex v{get<float>(b, q), get<float>(b, q + 4), get<float>(b, q + 8)};
                if (!(std::abs(v.x) + std::abs(v.y) + std::abs(v.z) < 10000))
                    throw std::runtime_error("Invalid GPM position");
                return v;
            };
            Triangle t{point(a), point(c), point(e), 0, -1};
            t.joint = binding[stripGroups[strip]];
            if(file.find("_1st.3di")!=std::string::npos)
                t.object=int(stripGroups[strip]);
            t.color = 0x998c75;
            t.uv = uv;
            t.normals = normals;
            t.cutout = b[material + 57] == 2;
            // The reflection card is visible from outside. Keep it in
            // collision geometry even when looking out from the cabin.
            t.vehicleGlass = name == "KHGlass.dds" && b[material + 56] == 2;
            if (d && !d->empty())
                t.texture = d;
            t.surface = surface;
            mesh.push_back(t);
        }
        s += 2 * len;
    }
    return mesh;
}
// Model associations observed through the retail editor with isolated MIS probes.
const std::map<int, std::string> models = {
#include "items.inc"
};
} // namespace
// The static GPM volume table follows all LODs, motion channel names and
// bind matrices. Unknown layouts retain the projected-roof fallback.
Footprint buildingFootprint(const Bytes &b, size_t p) {
    auto u = [&](size_t i) -> size_t { return get<uint32_t>(b, i); };
    if (b.size() < 236 || std::memcmp(b.data(), "GPM\x02", 4) || p < 236 || !u(28) ||
        u(28) > 32 || !u(208) || u(208) > 512)
        return {};
    for (size_t i = 0; i < u(28); ++i) {
        if (p > b.size() || b.size() - p < 136 || u(p) > b.size() - p - 136)
            return {};
        p += 136 + u(p);
    }
    const auto count = u(208);
    if (u(188) > 65535 || u(196) > 65535)
        return {};
    p += 44 * u(188) + 64 * u(196);
    // Some buildings carry an optional 0x100 chunk ahead of the
    // volumes. The length excludes the tag and length words. Only
    // accept a complete table and exact final extent below.
    if (p <= b.size() && b.size() - p >= 8 && u(p) == 0x100) {
        size_t length = u(p + 4);
        if (length < 108 || (length - 108) % 48 || length > b.size() - p - 8)
            return {};
        p += 8 + length;
    }
    size_t data = p + 60 * count;
    if (data > b.size())
        return {};
    Footprint result;
    for (size_t i = 0; i < count; ++i, p += 60) {
        size_t points = u(p + 20), planes = u(p + 28), faces = u(p + 36);
        if (points < 3 || points > 256 || planes > 256 || !faces || faces > 1024 ||
            12 * points + 16 * planes + 12 * faces > b.size() - data)
            return {};
        std::vector<Vertex> vertices;
        for (size_t j = 0; j < points; ++j, data += 12) {
            Vertex v{get<float>(b, data), get<float>(b, data + 4), get<float>(b, data + 8)};
            if (!(std::abs(v.x) + std::abs(v.y) + std::abs(v.z) < 4096))
                return {};
            vertices.push_back(v);
        }
        data += 16 * planes;
        std::vector<std::array<Vertex, 3>> roof;
        for (size_t j = 0; j < faces; ++j, data += 12) {
            if (std::max({b[data], b[data + 1], b[data + 2]}) >= points)
                return {};
            auto a = vertices[b[data]], d = vertices[b[data + 1]], e = vertices[b[data + 2]];
            // The projected winding selects the upper cap even on sunken
            // volumes such as the east block at the Radio Aidid insertion.
            if (cross(d - a, e - a).y < -1.e-6)
                roof.push_back({a, d, e});
        }
        if (!roof.empty())
            result.push_back(std::move(roof));
    }
    return data == b.size() ? result : Footprint{};
}
uint32_t texel(const Bytes &b, double u, double v, bool cutout) { return sample(b, u, v, cutout); }
Mesh modelMesh(const std::filesystem::path &root, const std::string &name) {
    Textures textures;
    return decode(root, name, textures);
}
void Instance::pose(double mainAngle, double tailAngle, double wheelAngle, double steerAngle) {
    for (auto &j : joints) {
        if (j.kind == Joint::cargoRamp || j.kind == Joint::door)
            continue;
        double angle = j.kind == Joint::mainRotor   ? mainAngle
                       : j.kind == Joint::tailRotor ? tailAngle
                                                    : wheelAngle;
        double a = std::cos(angle), b = std::sin(angle), x = j.axisX, y = j.axisY;
        // Rotate about the axle, then steer the complete front wheel.
        j.x = {a + x * x * (1 - a), x * y * (1 - a), -y * b};
        j.y = {x * y * (1 - a), a + y * y * (1 - a), x * b};
        j.z = {y * b, -x * b, a};
        if (j.steering) {
            double cs = std::cos(steerAngle), sn = std::sin(steerAngle);
            for (Vertex *v : {&j.x, &j.y, &j.z}) {
                *v = {cs * v->x + sn * v->z, v->y, -sn * v->x + cs * v->z};
            }
        }
    }
}
void Instance::ramp(double fraction) {
    for (auto &j : joints) {
        if (j.kind != Joint::cargoRamp)
            continue;
        double angle = j.travel * std::clamp(fraction, 0., 1.);
        double cs = std::cos(angle), sn = std::sin(angle);
        j.y = {0, cs, sn};
        j.z = {0, -sn, cs};
    }
}
#include "model_edits.inl"
World loadWorld(const std::filesystem::path &root, const Mission &mission) {
    Textures textures;
    ArchiveBatch batch(root);
    auto overrides = items::overrides(root);
    // The stock table stays shared in the common case.
    bool custom = !overrides.empty();
    if (custom) overrides.insert(models.begin(), models.end());
    const auto &catalogue = custom ? overrides : models;
    World w;
    struct Shape {
        std::shared_ptr<const Mesh> mesh;
        double radius = 0;
        std::vector<Joint> joints;
        std::shared_ptr<const Footprint> footprint;
    };
    std::map<std::string, Shape> meshes;
    for (size_t i = 0; i < mission.objects.size(); ++i) {
        const auto &o = mission.objects[i];
        auto id = catalogue.find(o.type);
        if (id == catalogue.end())
            continue;
        auto slot = meshes.try_emplace(id->second);
        auto &shape = slot.first->second;
        if (slot.second) {
            Footprint footprint;
            auto mesh = decode(root, id->second + ".3di", textures, &shape.joints,
                               mapBuilding(o.type) ? &footprint : nullptr, &batch);
            if (!footprint.empty())
                shape.footprint = std::make_shared<Footprint>(std::move(footprint));
            for (const auto &tri : mesh)
                for (auto v : {tri.a, tri.b, tri.c})
                    shape.radius =
                        std::max(shape.radius, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
            shape.mesh = std::make_shared<Mesh>(std::move(mesh));
        }
        if (shape.mesh->empty())
            continue;
        double angle = o.heading * .017453292519943295;
        w.objects.push_back({int(i),
                             o.type,
                             {o.x, o.y, o.z},
                             std::cos(angle),
                             std::sin(angle),
                             shape.radius,
                             shape.mesh,
                             shape.joints});
        w.objects.back().footprint = shape.footprint;
        w.triangles += shape.mesh->size();
    }
    if (!mission.modelEdits.empty())
        applyModels(w, mission.modelEdits);
    return w;
}
} // namespace bhd
