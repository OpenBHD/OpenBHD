#pragma once
#include "runtime.hpp"
#include <array>
#include <cmath>
#include <stdexcept>
#include <unordered_map>

namespace bhd {
// Sparse world coordinates. Repeated sectors in a retail TRN must not repeat
// a user edit made to one hill, road or shoreline.
struct TerrainEdits {
    static constexpr size_t tileBytes = 128 * 128 * 3;
    static constexpr size_t maxSize = 12 + 3 * (4 + tileBytes) + 16 * 262144;
    struct Cell { int height, color; uint32_t layers = 0; };
    struct Tile {
        int repeat = 0;
        Bytes rgb;
        template<class Mix>
        uint32_t sample(double x, double y, Mix mix) const {
            double u = x * 128 / repeat - .5, v = -y * 128 / repeat - .5;
            int i = int(std::floor(u)), j = int(std::floor(v));
            auto pixel = [&](int a, int b) {
                auto p = 3 * ((a & 127) + (b & 127) * 128);
                return uint32_t((rgb[p] << 16) | (rgb[p+1] << 8) | rgb[p+2]);
            };
            auto row = [&](int b) {
                return mix(pixel(i,b), pixel(i+1,b), unsigned((u-i)*256));
            };
            return mix(row(j), row(j+1), unsigned((v-j)*256));
        }
    };
    std::array<Tile,3> tiles;
    std::unordered_map<uint32_t, Cell> cells;
    int water = -1;

    const Cell *at(int x, int y) const {
        if (cells.empty() || x < -32768 || x > 32767 || y < -32768 || y > 32767)
            return nullptr;
        auto it = cells.find(uint16_t(x) | uint32_t(uint16_t(y)) << 16);
        return it == cells.end() ? nullptr : &it->second;
    }
    void load(const Bytes &bytes) {
        *this = TerrainEdits{};
        if (bytes.empty()) return;
        auto check = [](bool valid) {
            if (!valid) throw std::runtime_error("Invalid terrain edit file");
        };
        check(bytes.size() >= 12 && bytes.size() <= maxSize);
        std::string magic(bytes.begin(), bytes.begin()+8);
        bool layered = magic == "BHDTERR2";
        check(layered || magic == "BHDTERR1");
        auto word = [&](size_t i) {
            check(i+4 <= bytes.size());
            return uint32_t(bytes[i]) | uint32_t(bytes[i+1]) << 8 |
                   uint32_t(bytes[i+2]) << 16 | uint32_t(bytes[i+3]) << 24;
        };
        water = int32_t(word(8));
        check(water >= -1 && water <= 65535);
        size_t offset = 12, stride = layered ? 16 : 12;
        unsigned mask = 0;
        if (layered) {
            for (unsigned k=0; k<tiles.size(); ++k) {
                unsigned repeat = word(offset);
                offset += 4;
                if (!repeat) continue;
                check(repeat <= 128 && offset + tileBytes <= bytes.size());
                tiles[k].repeat = int(repeat);
                tiles[k].rgb.assign(bytes.begin()+offset, bytes.begin()+offset+tileBytes);
                offset += tileBytes;
                mask |= 255u << (8*k);
            }
        }
        check((bytes.size()-offset)%stride == 0 && (bytes.size()-offset)/stride <= 262144);
        for (size_t i = offset; i < bytes.size(); i += stride) {
            Cell c{int32_t(word(i+4)), int32_t(word(i+8)), layered ? word(i+12) : 0};
            check(c.height >= -1 && c.height <= 65535 && c.color >= -1 && c.color <= 0xffffff);
            check(!(c.layers & ~mask));
            check(cells.emplace(word(i), c).second);
        }
    }
};
} // namespace bhd
