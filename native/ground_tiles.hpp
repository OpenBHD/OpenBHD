#pragma once
#include "runtime.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bhd {
// The mission's .til is a list of decals, independent of the repeating
// height field. A 64 texel square spans 16 m from its northwest corner.
// Keep file order within each bin so tracks can overlap dirt and tarmac.
class GroundTiles {
    struct Tile {
        int x, y, origin;
        unsigned flags;
    };
    int left = 0, top = 0, width = 0, height = 0, stride = 0;
    std::vector<std::vector<Tile>> bins;
    std::vector<uint32_t> atlas;
    size_t count = 0;

    static uint32_t blend(uint32_t a, uint32_t b, unsigned f) {
        auto pair = [&](uint32_t u, uint32_t v) {
            return ((u * (256 - f) + v * f + 0x800080) >> 8) & 0xff00ff;
        };
        return pair(a & 0xff00ff, b & 0xff00ff) |
               (pair((a >> 8) & 0xff00ff, (b >> 8) & 0xff00ff) << 8);
    }

    uint32_t sample(const Tile &tile, double u, double v) const {
        // Flags 0..3 mirror the source axes. The second set starts at
        // a quarter turn counterclockwise. E.g. BH06 tile 8, flags 4/7,
        // puts the two dark edges together along the northbound street.
        if (tile.flags & 4) {
            std::swap(u, v);
            u = 16. - u;
        }
        if (tile.flags & 1)
            u = 16. - u;
        if (tile.flags & 2)
            v = 16. - v;
        u = std::clamp(u * 4. - .5, 0., 63.);
        v = std::clamp(v * 4. - .5, 0., 63.);
        const auto *p = atlas.data() + tile.origin + int(v) * stride + int(u);
        int next = int(u) < 63;
        int row = int(v) < 63 ? stride : 0;
        unsigned f = unsigned((u - int(u)) * 256);
        return blend(blend(p[0], p[next], f), blend(p[row], p[row + next], f),
                     unsigned((v - int(v)) * 256));
    }

  public:
    size_t size() const { return count; }

    static GroundTiles load(const Bytes &data, const Bytes &image, bool skipMissing71 = false) {
        auto word = [](const Bytes &b, size_t i) { return b[i] | (int(b[i + 1]) << 8); };
        auto integer = [&](size_t i) {
            return word(data, i) | (uint32_t(word(data, i + 2)) << 16);
        };
        if (data.size() < 16 || !std::equal(data.begin(), data.begin() + 4, "0lit") ||
            integer(4) > 65536 || integer(8) != data.size() || data.size() != 16 + integer(4) * 12)
            throw std::runtime_error("Invalid mission terrain tile list");
        if (image.size() < 18 || image[1] || image[2] != 2 || image[16] != 32 || (image[17] & 0xd0))
            throw std::runtime_error("Unsupported terrain tile atlas");
        GroundTiles t;
        int w = word(image, 12), h = word(image, 14);
        if ((w != 256 && w != 512) || h != 512 || image.size() < 18 + size_t(image[0]) + std::size_t(w) * h * 4)
            throw std::runtime_error("Invalid terrain tile atlas dimensions");
        t.stride = w;
        t.atlas.resize(std::size_t(w) * h);
        auto p = image.data() + 18 + image[0];
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x, p += 4)
                t.atlas[((image[17] & 32) ? y : h - 1 - y) * w + x] =
                    p[0] | (p[1] << 8) | (p[2] << 16) | (uint32_t(p[3]) << 24);
        std::vector<Tile> tiles;
        int right = -32768, bottom = -32768;
        t.left = t.top = 32768;
        for (size_t i = 16; i < data.size(); i += 12) {
            int x = int16_t(word(data, i + 2)), y = -int(int16_t(word(data, i + 6)));
            int id = data[i + 8];
            if (skipMissing71 && id == 71 && !word(data, i) && !word(data, i + 4) && !data[i + 9])
                continue;
            if (word(data, i) || word(data, i + 4) || id >= w * h / 4096 || data[i + 9] > 7)
                throw std::runtime_error("Invalid terrain tile");
            tiles.push_back({x, y, (id / (w / 64) * w + id % (w / 64)) * 64, data[i + 9]});
            t.left = std::min(t.left, x);
            t.top = std::min(t.top, y);
            right = std::max(right, x + 16);
            bottom = std::max(bottom, y + 16);
        }
        if (tiles.empty())
            return {};
        t.width = (right - t.left + 15) / 16;
        t.height = (bottom - t.top + 15) / 16;
        if (t.width * t.height > 1024 * 1024)
            throw std::runtime_error("Terrain tile extent too large");
        t.bins.resize(std::size_t(t.width) * t.height);
        for (auto &tile : tiles) {
            int i = tile.x - t.left, j = tile.y - t.top;
            for (int y = j / 16; y <= (j + 15) / 16; ++y)
                for (int x = i / 16; x <= (i + 15) / 16; ++x)
                    t.bins[y * t.width + x].push_back(tile);
        }
        t.count = tiles.size();
        return t;
    }

    uint32_t color(double x, double y, uint32_t base) const {
        double i = x - left, j = -y - top;
        if (!(i >= 0 && j >= 0 && i < width * 16 && j < height * 16))
            return base;
        for (const auto &tile : bins[(int(j) / 16) * width + int(i) / 16]) {
            double u = x - tile.x, v = -y - tile.y;
            if (u < 0 || v < 0 || u >= 16 || v >= 16)
                continue;
            uint32_t c = sample(tile, u, v);
            unsigned a = c >> 24;
            if (a)
                base = blend(base, c, a + (a >> 7)) & 0xffffff;
        }
        return base;
    }
};
} // namespace bhd
