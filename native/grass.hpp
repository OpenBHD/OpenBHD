#pragma once
#include "raster.hpp"
#include "terrain.hpp"
#include <sstream>

namespace bhd {
namespace foliage {
// TRN foliage maps are single-plane, 8-bit indexed PCX files. Palette indices,
// not the displayed colors, select the graphic. Four terrain metres per pixel.
inline Bytes indices(const Bytes &data) {
    if (data.size() < 128 || data[0] != 10 || data[2] != 1 || data[3] != 8 || data[4] || data[5] ||
        data[6] || data[7] || data[8] != 255 || data[9] || data[10] != 255 || data[11] ||
        data[65] != 1 || data[66] || data[67] != 1)
        return {};
    Bytes out;
    out.reserve(65536);
    size_t end = data.size();
    if (end >= 897 && data[end - 769] == 12)
        end -= 769;
    for (size_t i = 128; i < end && out.size() < 65536;) {
        uint8_t b = data[i++];
        unsigned run = 1;
        if (b >= 192) {
            run = b - 192;
            if (i == end || !run || run > 256 - (out.size() % 256))
                return {};
            b = data[i++];
        }
        out.insert(out.end(), run, b);
    }
    if (out.size() != 65536)
        return {};
    return out;
}
// Unlike the repeating PCX, track and pavement decals belong to this
// particular world location. Inspect the 4 m card footprint, including
// its edges: the centre often lies on clear alpha between the tyre tracks.
inline bool painted(const GroundTiles &tiles, double x, double y) {
    if (!tiles.size())
        return false;
    // GroundTiles::color preserves the input if no texel contributed,
    // otherwise its result is RGB. This works even on black decals.
    constexpr uint32_t blank = 0x1000000;
    for (double j : {0., -2., 2.})
        for (double i : {0., -2., 2.})
            if (tiles.color(x + i, y + j, blank) != blank)
                return true;
    return false;
}

struct Edge {
    Vertex base;
    double height, u;
};
struct Card {
    Edge a, b;
    double top, bottom;
};
struct Patch {
    std::vector<Card> cards;
    std::vector<uint32_t> texture;
    int low = 0, high = 2;
    bool forceOn = false;

    // A clump starts at a run of opaque texels on the bottom of the
    // retail strip. Sample each clump independently so dry stems keep
    // their own colour and gaps in the original patch remain open.
    struct Root {
        Vertex base;
        double height;
        uint32_t color;
    };
    std::vector<Root> roots;

    void findRoots() {
        roots.clear();
        for (const auto &card : cards) {
            int row = std::clamp(int(512 * card.bottom) - 2, 0, 511);
            int begin = -1;
            for (int i = 0; i <= 256; ++i) {
                double u = card.a.u + (card.b.u - card.a.u) * (i / 256.);
                int col = int((u - std::floor(u)) * 256) & 255;
                auto color = texture[row * 256 + col];
                if (i < 256 && color != 0x1000000) {
                    if (begin < 0)
                        begin = i;
                    continue;
                }
                if (begin < 0)
                    continue;
                if (i - begin >= 3) {
                    double f = ((begin + i) / 2) / 256.;
                    double tex = card.a.u + (card.b.u - card.a.u) * f;
                    int tx = int((tex - std::floor(tex)) * 256) & 255;
                    roots.push_back({card.a.base + (card.b.base - card.a.base) * f,
                                     card.a.height + (card.b.height - card.a.height) * f,
                                     texture[row * 256 + tx]});
                }
                begin = -1;
            }
        }
    }

    void blades(Raster &r, const Terrain &t, double x, double y, double fade) const {
        // Position determines variation, independent of frame and worker order.
        uint32_t seed = uint32_t(int(x)) * 747796405u ^ uint32_t(int(y)) * 2891336453u;
        auto unit = [&]() {
            seed = seed * 1664525u + 1013904223u;
            return (seed >> 8) / 16777216.;
        };
        constexpr Vertex dirs[] = {{1, 0, 0},  {.707, .707, 0},   {0, 1, 0},  {-.707, .707, 0},
                                   {-1, 0, 0}, {-.707, -.707, 0}, {0, -1, 0}, {.707, -.707, 0}};
        double left = (r.leftBound - r.w * .5) / r.focal;
        double right = (std::min(r.w, r.rightBound) - r.w * .5) / r.focal;
        auto soil = t.color(x, y);
        for (const auto &root : roots) {
            double px = x + root.base.x, py = y + root.base.y;
            auto center = r.camera({px, py, r.eye.z});
            double h = root.height * fade * (.45 + unit() * .55);
            auto dir = dirs[int(unit() * 8)];
            double bend = h * (.09 + .15 * unit());
            double radius = .05 + bend;
            if (center.z < radius + .15 ||
                center.x - left * center.z < -radius * (1 + std::abs(left)) ||
                center.x - right * center.z > radius * (1 + std::abs(right)))
                continue;
            double z = t.height(px, py);
            if ((t.water > 0 && z + h <= t.water) || h < .03)
                continue;
            Vertex base{px, py, z - .03};
            Vertex mid = base + Vertex{0, 0, h * .65} + dir * (bend * .22);
            Vertex tip = base + Vertex{0, 0, h} + dir * bend;
            Vertex edge = Vertex{-dir.y, dir.x, 0} * std::min(.017, h * .019);
            auto a = r.camera(base - edge), b = r.camera(base + edge);
            auto c = r.camera(mid - edge * .6), d = r.camera(mid + edge * .6);
            Triangle blade{};
            // Blend the stem toward the soil in patches with painted roots.
            // The upper segment keeps its colour from the stock atlas.
            blade.color = root.color - ((root.color >> 3) & 0x1f1f1f);
            if (low < 2)
                blade.color = ((blade.color >> 1) & 0x7f7f7f) + ((soil >> 1) & 0x7f7f7f);
            r.triangle(a, b, c, blade);
            r.triangle(b, c, d, blade);
            blade.color = root.color;
            r.triangle(c, d, r.camera(tip), blade);
        }
    }

    // Each retail mveg strip consists of pairs of triangles on vertical cards.
    // Preserve the model's staggered tops and repeating UVs along every edge.
    void build(const std::vector<Triangle> &mesh) {
        if (mesh.empty() || mesh.size() % 2 || mesh.size() > 64 || !mesh.front().texture)
            return;
        const auto &dds = *mesh.front().texture;
        if (dds.size() < 128 || dds[12] || dds[13] != 2 || dds[16] || dds[17] != 1)
            return;
        for (size_t i = 0; i < mesh.size(); i += 2) {
            const auto &t = mesh[i], &s = mesh[i + 1];
            Vertex points[]{t.a, t.b, t.c, s.a, s.b, s.c};
            Vertex uv[]{t.uv[0], t.uv[1], t.uv[2], s.uv[0], s.uv[1], s.uv[2]};
            int a = -1, b = -1;
            double top = 1, bottom = 0;
            for (int j = 0; j < 6; ++j) {
                top = std::min(top, uv[j].y);
                bottom = std::max(bottom, uv[j].y);
                if (points[j].y <= 0)
                    continue;
                if (a < 0)
                    a = j;
                else if (points[a].x != points[j].x || points[a].z != points[j].z)
                    b = j;
            }
            if (a < 0 || b < 0 || top < 0 || top >= bottom || bottom > 1)
                continue;
            auto edge = [&](int j) {
                return Edge{{points[j].x, points[j].z, 0}, points[j].y, uv[j].x};
            };
            cards.push_back({edge(a), edge(b), top, bottom});
        }
        // Decode the two stock 256 x 512 DXT5 atlases once, including their alpha test.
        texture.reserve(256 * 512);
        for (int y = 0; y < 512; ++y)
            for (int x = 0; x < 256; ++x)
                texture.push_back(texel(dds, (x + .5) / 256, (y + .5) / 512, true));
        findRoots();
    }

    void draw(Raster &r, const Terrain &t, double x, double y, double scale,
              bool enhanced = false) const {
        auto ground = t.color(x, y);
        for (const auto &card : cards) {
            auto point = [&](const Edge &e) {
                double a = x + e.base.x, b = y + e.base.y;
                return r.camera({a, b, t.height(a, b)});
            };
            Vertex a = point(card.a), b = point(card.b);
            if (std::max(a.z, b.z) <= .15)
                continue;
            auto screen = [&](Vertex v, Vertex other) {
                if (v.z < .15)
                    v = v + (other - v) * ((.15 - v.z) / (other.z - v.z));
                return std::clamp(r.project(v).x, 0., double(r.w));
            };
            double l = screen(a, b), h = screen(b, a);
            int first = std::max(r.leftBound, int(std::ceil(std::min(l, h))));
            int last = std::min(r.rightBound, int(std::ceil(std::max(l, h))));
            if (last <= first) continue;
            if (r.sink && r.sink->foliage(r, texture, a, b, {card.a.u, scale * card.a.height, 0},
                                         {card.b.u, scale * card.b.height, 0}, card.top,
                                         card.bottom, low, high, ground, enhanced))
                continue;
            // A vertical card has constant forward depth down each column.
            for (int i = first; i < last; ++i) {
                double ray = (i - .5 * r.w) / r.focal;
                double den = (b.x - a.x) - ray * (b.z - a.z);
                if (std::abs(den) < 1e-9)
                    continue;
                double u = std::clamp((ray * a.z - a.x) / den, 0., 1.);
                double z = a.z + u * (b.z - a.z);
                if (z < .15)
                    continue;
                double base = a.y + u * (b.y - a.y);
                // Near the lens a single cutout texel can span several
                // pixels. Lower those cards into the real blade geometry.
                double height = scale * (card.a.height + u * (card.b.height - card.a.height));
                if (enhanced && z < 3.) {
                    if (z <= 1.25)
                        continue;
                    double f = (z - 1.25) / 1.75;
                    height *= f * f * (3 - 2 * f);
                }
                double peak = base - height;
                double top = r.horizon + peak * r.focal / z;
                double bottom = r.horizon + (base + .115) * r.focal / z;
                int start = std::max(0, int(std::ceil(top)));
                int end = std::min(r.h, int(std::ceil(bottom)));
                double tu = card.a.u + u * (card.b.u - card.a.u);
                if (!std::isfinite(tu))
                    continue;
                int tx = int((tu - std::floor(tu)) * 256) & 255;
                for (int j = start; j < end; ++j) {
                    int n = j * r.w + i;
                    if (r.depth[n] >= 1 / z ||
                        (r.clipHeight > r.eye.z &&
                         r.horizon - j - .5 < (r.clipHeight - r.eye.z) * r.focal / z))
                        continue;
                    double v = (j - top) / (bottom - top);
                    int ty =
                        std::clamp(int(512 * (card.top + v * (card.bottom - card.top))), 0, 511);
                    uint32_t c = texture[ty * 256 + tx];
                    if (c == 0x1000000)
                        continue;
                    double mix = .5 * (high + (low - high) * v);
                    auto channel = [&](int shift) {
                        return uint32_t(((c >> shift) & 255) * mix +
                                        ((ground >> shift) & 255) * (1 - mix) + .5)
                               << shift;
                    };
                    uint32_t rgb = channel(16) | channel(8) | channel(0);
                    r.depth[n] = float(1 / z);
                    r.pixels[n] = r.lighting ? r.lighting->shade(rgb, z) : rgb;
                }
            }
        }
    }
};
} // namespace foliage

class Grass {
    Bytes map;
    bool savanna = false;
    std::array<int, 256> lookup{};
    std::vector<foliage::Patch> patches;

  public:
    void load(const std::filesystem::path &root, const Mission &m) {
        savanna = m.terrain == "dvdg1" || m.terrain == "dvdg1.trn";
        map.clear();
        patches.clear();
        lookup.fill(-1);
        auto read = [&](std::string name) {
            for (char &c : name)
                if (c >= 'A' && c <= 'Z')
                    c += 'a' - 'A';
            for (const char *path : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
                try {
                    return member(root / path, name);
                } catch (const std::runtime_error &) {
                }
            }
            return Bytes{};
        };
        auto data = read(m.terrain + (m.terrain.find('.') == std::string::npos ? ".trn" : ""));
        std::istringstream lines(std::string(data.begin(), data.end()));
        std::string line, name;
        std::vector<int> matches;
        foliage::Patch patch;
        bool inBlock = false;
        while (std::getline(lines, line)) {
            std::istringstream fields(line.substr(0, line.find(';')));
            std::string key;
            fields >> key;
            if (key == "polytrn_foliagemap") {
                std::string file;
                fields >> file;
                map = foliage::indices(read(file));
                if (map.empty())
                    return;
            }
            if (key == "foliage") {
                inBlock = true;
                patch = {};
                matches.clear();
                name.clear();
            }
            if (!inBlock)
                continue;
            if (key == "graphic")
                fields >> name;
            if (key == "color_lower")
                fields >> patch.low;
            if (key == "color_upper")
                fields >> patch.high;
            if (key == "attrib") {
                std::string flag;
                fields >> flag;
                patch.forceOn |= flag == "forceon";
            }
            if (key == "match") {
                int v;
                while (fields >> v)
                    if (v >= 0 && v < 256 && std::find(map.begin(), map.end(), v) != map.end())
                        matches.push_back(v);
            }
            if (key == "end") {
                inBlock = false;
                if (matches.empty() || name.empty() || patch.low < 0 || patch.low > 2 ||
                    patch.high < 0 || patch.high > 2)
                    continue;
                patch.build(modelMesh(root, name));
                if (patch.cards.empty())
                    continue;
                for (int v : matches)
                    lookup[v] = int(patches.size());
                patches.push_back(std::move(patch));
            }
        }
    }
    size_t size() const { return patches.size(); }
    void draw(const Terrain &t, Raster &r, bool enhanced = false) const {
        if (patches.empty())
            return;
        constexpr int range = 48;
        int cx = int(std::floor(r.eye.x / 4)) * 4, cy = int(std::floor(r.eye.y / 4)) * 4;
        double left = (r.leftBound - r.w * .5) / r.focal,
               right = (std::min(r.w, r.rightBound) - r.w * .5) / r.focal;
        double radius = enhanced ? 4. : 3.2;
        double nl = radius * std::hypot(1., left), nr = radius * std::hypot(1., right);
        for (int y = cy - range; y <= cy + range; y += 4)
            for (int x = cx - range; x <= cx + range; x += 4) {
                Vertex p = r.camera({x + 2., y + 2., r.eye.z});
                if (p.z < (enhanced ? -4 : -3) || p.x - left * p.z < -nl || p.x - right * p.z > nr)
                    continue;
                double d2 = p.x * p.x + p.z * p.z;
                if (d2 >= range * range)
                    continue;
                int k = t.index(x + 2, -y - 2);
                if (k < 0)
                    continue;
                int slot = lookup[map[(k / 4096) * 256 + (k % 1024) / 4]];
                if (slot < 0)
                    continue;
                double z = t.height(x + 2, y + 2);
                if (z < t.water - 3.2 || std::abs(z - r.eye.z) > range)
                    continue;
                // The same 3.12 m mveg strip represents reeds at the water
                // and much shorter grass on dry dvdg1 slopes. Approximate
                // the height and fade seen along the BH01 convoy route.
                bool dry = savanna && !patches[slot].forceOn && z >= t.water + 1.5;
                double distance = std::sqrt(d2);
                double limit = dry ? 28. : range;
                if (distance >= limit)
                    continue;
                if (!patches[slot].forceOn) {
                    double relief = std::max(
                        {std::abs(t.height(x, y) - z), std::abs(t.height(x + 4, y) - z),
                         std::abs(t.height(x, y + 4) - z), std::abs(t.height(x + 4, y + 4) - z)});
                    if (relief < .125 || (dry && relief > 1.5) ||
                        foliage::painted(t.tiles, x + 2, y + 2))
                        continue;
                }
                double height = dry ? .4 : 1.;
                patches[slot].draw(r, t, x + 2, y + 2,
                                   height * std::min(1., (limit - distance) / 12.), enhanced);
                if (enhanced && distance < 12.)
                    patches[slot].blades(r, t, x + 2, y + 2,
                                         height * std::min(1., (12. - distance) / 4.));
            }
    }
};
} // namespace bhd
