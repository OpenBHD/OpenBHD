#pragma once
#include "ground_tiles.hpp"
#include "terrain_detail.hpp"
#include "terrain_edits.hpp"
#include "runtime.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <memory>
#include <stdexcept>

namespace bhd {
struct Terrain {
    bool hasHeight = false, hasColor = false;
    int side = 0, originX = 0, originY = 0;
    bool wrapX = false, wrapY = false;
    std::vector<int> sectors;
    int detailSize = 0;
    std::vector<uint8_t> detail;
    double water = 0;
    double detailMean = 0;
    double detailRepeat = 12;
    double surface(double x, double y) const { return std::max(water, height(x, y)); }
    std::vector<uint16_t> depths;
    std::vector<uint32_t> colors;
    GroundTiles tiles;
    TerrainEdits edits;
    // Keep the original detail map and the enhanced relief separate.
    // Build only the requested pyramid and reuse it between cameras.
    mutable std::shared_ptr<const TerrainDetail> material, classic;
    std::shared_ptr<const TerrainDetail> detailMaterial(bool enhanced = true) const {
        auto *cache = enhanced ? &material : &classic;
        auto ready = std::atomic_load(cache);
        if (ready || !detailSize)
            return ready;
        auto data = std::make_shared<TerrainDetail>();
        if (enhanced)
            data->build(detail, detailSize, detailMean);
        else
            data->buildClassic(detail, detailSize, detailMean);
        ready = data;
        std::atomic_store(cache, ready);
        return ready;
    }

    // BMS north is positive Y. The CPT starts in the northwest. TRN sectors
    // select one of four 512 m quadrants, numbered down each column.
    int index(int x, int y) const {
        if (!side)
            return -1;
        auto cell = [this](int i, bool wrap) {
            if (wrap)
                return (i % side + side) % side;
            return std::clamp(i, 0, side - 1);
        };
        int col = cell((x >> 9) - originX, wrapX);
        int row = cell((y >> 9) - originY, wrapY);
        int q = sectors[row * side + col] - 1;
        if (q < 0)
            return -1;
        return ((y & 511) + 512 * (q % 2)) * 1024 + (x & 511) + 512 * (q / 2);
    }

    double height(double x, double y) const {
        if (!hasHeight)
            return 0;
        int i = int(std::floor(x)), j = int(std::floor(-y));
        double u = x - i, v = -y - j;
        auto sample = [&](int a, int b) {
            if (!edits.cells.empty())
                if (auto cell = edits.at(a, -b); cell && cell->height >= 0)
                    return cell->height / 256.0;
            int k = index(a, b);
            return k < 0 ? 0.0 : depths[k] / 256.0;
        };
        double north = (1 - u) * sample(i, j) + u * sample(i + 1, j);
        double south = (1 - u) * sample(i, j + 1) + u * sample(i + 1, j + 1);
        return (1 - v) * north + v * south;
    }

    uint32_t color(double x, double y) const {
        if (!hasColor)
            return 0;
        int i = int(std::floor(x)), j = int(std::floor(-y));
        auto sample = [&](int a, int b) {
            int k = index(a, b);
            return k < 0 ? 0x345663u : colors[k];
        };
        auto mix = [](uint32_t a, uint32_t b, unsigned f) {
            auto pair = [&](uint32_t mask) {
                return (((a & mask) * (256 - f) + (b & mask) * f) >> 8) & mask;
            };
            return pair(0xff00ff) | pair(0xff00);
        };
        auto row = [&](int k) {
            return mix(sample(i, k), sample(i + 1, k), unsigned((x - i) * 256));
        };
        auto base = mix(row(j), row(j + 1), unsigned((-y - j) * 256));
        auto tiled = tiles.color(x, y, base);
        if (edits.cells.empty()) return tiled;
        const TerrainEdits::Cell *corners[] = {
            edits.at(i,-j), edits.at(i+1,-j), edits.at(i,-j-1), edits.at(i+1,-j-1)
        };
        unsigned u = unsigned((x-i)*256), v = unsigned((-y-j)*256);
        auto blend = [&](auto sample) {
            return mix(mix(sample(corners[0]), sample(corners[1]), u),
                       mix(sample(corners[2]), sample(corners[3]), u), v);
        };
        auto ground = blend([&](auto cell) {
            return cell && cell->color >= 0 ? uint32_t(cell->color) : tiled;
        });
        // Each byte is a separate opacity. Blend low slots first, like the editor.
        unsigned active = 0;
        for (auto c : corners) if (c) active |= c->layers;
        if (!active) return ground;
        unsigned opacity = blend([](auto cell) { return cell ? cell->layers : 0u; });
        for (const auto &tile : edits.tiles) {
            unsigned amount = opacity & 255;
            if (amount) ground = mix(ground, tile.sample(x,y,mix), amount*256/255);
            opacity >>= 8;
        }
        return ground;
    }
};

// Both BMS water_level and TRN water_height use half metres. BH02 and
// BH03 share a TRN but place their boats at different mission waterlines.
inline double waterHeight(int missionLevel, double terrainDefault) {
    double level = missionLevel ? missionLevel : terrainDefault;
    return level >= 0 && level < 512 ? level * .5 : 0;
}

inline Terrain loadTerrain(const std::filesystem::path &root, const Mission &mission) {
    auto read = [&](std::string name) -> Bytes {
        for (auto &c : name)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        for (const char *archive : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
            try {
                return member(root / archive, name);
            } catch (const std::runtime_error &) {
            }
        }
        throw std::runtime_error("Cannot read terrain member " + name);
    };
    std::string name = mission.terrain;
    if (name.find('.') == std::string::npos)
        name += ".trn";
    auto text = read(name);
    std::istringstream lines(std::string(text.begin(), text.end()));
    Terrain t;
    double defaultWater = 0;
    std::string line, cpt, tga, detail;
    while (std::getline(lines, line)) {
        std::istringstream fields(line.substr(0, line.find(';')));
        std::string key;
        fields >> key;
        if (key == "polytrn_detailmap")
            fields >> detail;
        if (key == "polytrn_detaildensity") {
            int density = 0;
            if (fields >> density && density > 0 && density <= 1024)
                t.detailRepeat = 1024. / density;
        }
        if (key == "water_height")
            fields >> defaultWater;
        if (key == "polytrn_polydata")
            fields >> cpt;
        if (key == "polytrn_colormap")
            fields >> tga;
        if (key == "polytrn_origin")
            fields >> t.originX >> t.originY;
        if (key == "polytrn_wrapx")
            fields >> t.wrapX;
        if (key == "polytrn_wrapy")
            fields >> t.wrapY;
        if (key == "polytrn_sectorcount")
            fields >> t.side;
        if (key == "polytrn_sectors") {
            int value;
            while (fields >> value) {
                if (value < 0 || value > 4)
                    throw std::runtime_error("Invalid TRN quadrant");
                t.sectors.push_back(value);
            }
        }
    }
    if (t.side < 1 || t.side > 64 || t.sectors.size() != size_t(t.side * t.side) ||
        t.originX < -64 || t.originX > 64 || t.originY < -64 || t.originY > 64 || cpt.empty() ||
        tga.empty())
        throw std::runtime_error("Invalid terrain descriptor " + name);

    constexpr size_t pixels = 1024 * 1024;
    auto data = read(cpt);
    if (data.size() < 168 + 2 * pixels || std::string(data.begin(), data.begin() + 4) != "CPT1" ||
        data[4] != 0 || data[5] != 4 ||
        !std::equal(data.begin() + 160, data.begin() + 164, "DPTH") ||
        !std::equal(data.begin() + 164 + 2 * pixels, data.begin() + 168 + 2 * pixels, "POLY"))
        throw std::runtime_error("Unsupported terrain depth grid " + cpt);
    t.depths.resize(pixels);
    for (size_t i = 0; i < pixels; ++i)
        t.depths[i] = uint16_t(data[164 + 2 * i] | (data[165 + 2 * i] << 8));
    t.hasHeight = true;
    data = read(tga);
    if (data.size() < 18 || data[1] || data[2] != 2 || data[12] || data[13] != 4 || data[14] ||
        data[15] != 4 || (data[16] != 24 && data[16] != 32) || (data[17] & 0xd0) ||
        data.size() < 18 + data[0] + pixels * (data[16] / 8))
        throw std::runtime_error("Unsupported terrain colormap " + tga);
    t.colors.resize(pixels);
    const auto *p = data.data() + 18 + data[0];
    for (size_t i = 0; i < pixels; ++i, p += data[16] / 8) {
        size_t dest = (data[17] & 32) ? i : i ^ (1023u << 10);
        t.colors[dest] = p[0] | (p[1] << 8) | (p[2] << 16);
    }
    t.hasColor = true;
    if (!mission.tileAtlas.empty() &&
        (mission.code.rfind("dm", 0) == 0 || mission.code.rfind("tdm", 0) == 0)) {
        // Tequila Sunset and Oil Island ship with a tile atlas name but
        // no per-mission overlay. Keep the original TRN colormap there.
        if (mission.terrain != "rmp02b" && mission.terrain != "tkhr_04") {
            auto overlay = read(mission.code + ".til");
            if (mission.code == "dmm_01h" || mission.code == "dmk_01a") {
                // Each of these lists contains one reference to tile 71,
                // outside its atlas. Suppress just that cell.
                t.tiles = GroundTiles::load(overlay, read(mission.tileAtlas + ".tga"), true);
            } else
                t.tiles = GroundTiles::load(overlay, read(mission.tileAtlas + ".tga"));
        }
    } else if (!mission.tileAtlas.empty() && mission.code.size() == 4) {
        // The BMS overrides the generic tilestrip in the TRN. In BH06
        // these are trntile10 and trntile1, with different atlas widths.
        auto stem =
            (mission.code.substr(0, 2) == "TS" ? "tsbhd_" : "spbhd_") + mission.code.substr(2);
        t.tiles = GroundTiles::load(read(stem + ".til"), read(mission.tileAtlas + ".tga"));
    }
    t.edits.load(mission.terrainEdits);
    t.water = t.edits.water < 0 ? waterHeight(mission.waterLevel, defaultWater) : t.edits.water/256.;
    if (!detail.empty()) {
        try {
            data = read(detail);
        } catch (const std::runtime_error &) {
            data.clear();
        }
        if (data.size() >= 18 && !data[1] && data[2] == 2 && !(data[17] & 0xd0)) {
            int w = data[12] + 256 * data[13], h = data[14] + 256 * data[15], stride = data[16] / 8;
            size_t off = 18 + data[0];
            if (w == h && w > 0 && w <= 2048 && !(w & (w - 1)) &&
                (data[16] == 24 || data[16] == 32) && off + size_t(w) * h * stride <= data.size()) {
                t.detailSize = w;
                t.detail.resize(std::size_t(w) * h);
                for (int j = 0; j < h; ++j)
                    for (int i = 0; i < w; ++i) {
                        auto value = (data[off] + 2 * data[off + 1] + data[off + 2]) / 4;
                        t.detail[(data[17] & 32 ? j : h - 1 - j) * w + i] = value;
                        t.detailMean += value;
                        off += stride;
                    }
                t.detailMean /= w * h;
            }
        }
    }
    return t;
}
} // namespace bhd
