#pragma once
#include "wac.hpp"
#include "parallel.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace bhd {
namespace sky {
inline uint32_t mix(uint32_t a, uint32_t b, unsigned f) {
    auto blend = [&](uint32_t mask) {
        return ((((a & mask) * (256 - f)) + ((b & mask) * f)) >> 8) & mask;
    };
    return blend(0xff00ff) | blend(0xff00);
}

// Retail clouds use 256 square, 8-bit PCX planes. Most are indexed,
// but dusk3b stores separate R, G and B scanlines without a palette.
struct Layer {
    std::array<std::vector<uint32_t>, 9> mip;
    bool empty() const { return mip[0].empty(); }

    void decode(const Bytes &data) {
        auto word = [&](size_t n) { return data[n] + 256 * data[n + 1]; };
        if (data.size() < 128 || data[0] != 10 || data[2] != 1 || data[3] != 8 ||
            word(8) - word(4) != 255 || word(10) - word(6) != 255 ||
            (data[65] != 1 && data[65] != 3) || word(66) != 256)
            throw std::runtime_error("Unsupported cloud PCX");
        const bool indexed = data[65] == 1;
        if (indexed && (data.size() < 128 + 769 || data[data.size() - 769] != 12))
            throw std::runtime_error("Missing cloud PCX palette");
        size_t end = data.size() - (indexed ? 769 : 0), pos = 128;
        auto next = [&]() {
            if (pos >= end)
                throw std::runtime_error("Truncated cloud PCX");
            return data[pos++];
        };
        std::array<uint8_t, 768> row{};
        mip[0].resize(256 * 256);
        for (int y = 0; y < 256; ++y) {
            const int stride = 256 * data[65];
            for (int x = 0; x < stride;) {
                auto tag = next();
                int count = tag >= 192 ? tag & 63 : 1;
                if (!count || count > stride - x)
                    throw std::runtime_error("Invalid cloud PCX run");
                std::fill_n(row.begin() + x, count, tag >= 192 ? next() : tag);
                x += count;
            }
            for (int x = 0; x < 256; ++x) {
                const uint8_t *p = indexed ? data.data() + end + 1 + row[x] * 3 : row.data() + x;
                int step = indexed ? 1 : 256;
                mip[0][y * 256 + x] = (p[0] << 16) | (p[step] << 8) | p[step * 2];
            }
        }
        for (int level = 1, size = 128; size; ++level, size /= 2) {
            const auto &src = mip[level - 1];
            auto &dst = mip[level];
            dst.resize(std::size_t(size) * size);
            for (int i = 0; i < size * size; ++i) {
                int a = (i / size) * size * 4 + (i % size) * 2, b = a + 2 * size;
                dst[i] = mix(mix(src[a], src[a + 1], 128), mix(src[b], src[b + 1], 128), 128);
            }
        }
    }

    // A fixed-point texture step is constant across a row of a horizontal
    // cloud plane. Unsigned wrap keeps negative coordinates continuous.
    struct Row {
        const uint32_t *pixels;
        uint32_t mask, width, u, v, du, dv;
        uint32_t next() {
            unsigned x = (u >> 16) & mask, y = (v >> 16) & mask, x1 = (x + 1) & mask;
            const uint32_t *a = pixels + y * width, *b = pixels + ((y + 1) & mask) * width;
            unsigned fx = (u >> 8) & 255, fy = (v >> 8) & 255;
            u += du;
            v += dv;
            return mix(mix(a[x], a[x1], fx), mix(b[x], b[x1], fx), fy);
        }
    };
    Row row(double x, double y, double dx, double dy, double footprint) const {
        int level = std::clamp(int(std::floor(std::log2(std::max(1., footprint)) + .5)), 0, 8);
        unsigned size = 256u >> level;
        auto fixed = [level](double n) {
            return uint32_t(std::llround(std::fmod(n, 256.) * (65536 >> level)));
        };
        return {mip[level].data(), size - 1, size, fixed(x), fixed(y), fixed(dx), fixed(dy)};
    }
};
} // namespace sky

struct Sky {
    sky::Layer high, low;

    void load(const std::filesystem::path &root, const std::string &map1, const std::string &map2) {
        Sky parsed;
        if (!map1.empty())
            parsed.high.decode(member(root / "resource.pff", map1));
        if (!map2.empty())
            parsed.low.decode(member(root / "resource.pff", map2));
        *this = std::move(parsed);
    }

    // The software rasterizer and Vulkan shader use identical per-row
    // projection, fog and fixed-point sampling parameters.
    template<class Emit>
    void rows(int w, int h, const Player &p, double horizon, double focal,
              const WacRuntime::Weather &weather, double elapsed, Emit emit) const {
        if ((high.empty() && low.empty()) || w <= 0 || h <= 0 || focal <= 0)
            return;
        double heading = std::remainder(p.heading, 360.) * .017453292519943295;
        double east = std::sin(heading), north = std::cos(heading);
        double height = weather.skyHeight > 0 ? weather.skyHeight : 120.;
        double eye = p.z + p.eyeHeight();
        // The Day5 texture aligns across BH00, BH01 and BH13 when centred
        // on the eye. The PCX column runs south, the row runs east. Scale
        // and drift are fitted to the 1024 by 768 neutral opening captures.
        double distance = .56 * std::max(20., height - eye * .85);
        double drift = elapsed * weather.skySpeed * .03;
        // Night1 starts black, then BH08 raises its sky channels to four.
        bool dark = weather.sky[0] >= 0 &&
                    *std::max_element(weather.sky.begin(), weather.sky.end()) <= 4;
        auto rgb = [](const WacRuntime::Color &color) {
            uint32_t result = 0;
            for (auto channel : color)
                result = result * 256 + unsigned(std::clamp(channel, 0., 255.));
            return result;
        };
        uint32_t haze = rgb(weather.fog);
        uint32_t band = weather.skyFog[0] >= 0 && weather.fogType >= 2 ? rgb(weather.skyFog) : haze;
        unsigned tint[3];
        for (int i = 0; i < 3; ++i)
            tint[i] = weather.cloud[i] < 0 ? 128 : unsigned(std::clamp(weather.cloud[i], 0., 255.));
        RenderPool::instance().split(h, 24, [&](int first, int last) {
            for (int y = first; y < last; ++y) {
                double rise = horizon - y - .5;
                if (rise <= 0)
                    break;
                double fade = std::min(1., rise / (focal * (dark ? .92 : .40)));
                unsigned alpha = unsigned(244 * fade * fade * (3 - 2 * fade));
                // Visibility to a horizontal cloud plane varies with elevation.
                // A short view distance hides the horizon first, leaving a
                // cap of sky visible overhead in the Day4 haze.
                unsigned obscured = 0;
                uint32_t fog = 0;
                if (weather.fogDistance > 0 && weather.fog[0] >= 0) {
                    double altitude = std::max(20., height - eye);
                    double path = altitude * std::hypot(focal, rise) / rise;
                    double fraction = path / weather.fogDistance;
                    if (weather.fogType == 3)
                        fraction = fraction * fraction;
                    obscured = unsigned(256 * std::clamp(fraction, 0., 1.));
                    // The sky fog band fades into the same haze as the terrain.
                    double edge = std::clamp(2 * fraction - 1, 0., 1.);
                    fog = sky::mix(band, haze, unsigned(256 * edge));
                    if (obscured == 256) {
                        emit(y, sky::Layer::Row{}, sky::Layer::Row{}, 0, fog, obscured, tint);
                        continue;
                    }
                }
                if (!alpha)
                    continue;
                // The apparent plane flattens near the horizon. Express
                // the correction as an angle to preserve it at other sizes.
                double slope = rise + focal * distance / 1344.;
                double step = distance / slope;
                double left = (.5 - w * .5) * step;
                auto project = [&](const sky::Layer &layer, double wind) {
                    return layer.row(wind + left * east - north * step * focal,
                                     wind + left * north + east * step * focal,
                                     step * east, step * north,
                                     std::max(step, step * focal / slope));
                };
                emit(y, project(high, drift), project(low, drift * 1.25), alpha, fog, obscured, tint);
            }
        });
    }

    // Composite onto the existing fog gradient before drawing the ground.
    void draw(uint32_t *dst, int w, int h, const Player &p, double horizon, double focal,
              const WacRuntime::Weather &weather, double elapsed) const {
        rows(w, h, p, horizon, focal, weather, elapsed,
             [&](int y, sky::Layer::Row upper, sky::Layer::Row lower, unsigned alpha,
                 uint32_t fog, unsigned obscured, const unsigned *tint) {
            if (obscured == 256) {
                std::fill_n(dst + size_t(y) * w, w, fog);
                return;
            }
            bool neutral = tint[0] == 128 && tint[1] == 128 && tint[2] == 128;
            auto line = dst + size_t(y) * w;
            for (int x = 0; x < w; ++x) {
                auto c = high.empty() ? line[x] : upper.next();
                // ENV layers modulate each other with middle grey as unity.
                // Dawn5 uses a dark lower plane to attenuate its bright
                // upper texture. Apply the WAC tint before saturating.
                if (!low.empty() || !neutral) {
                    auto d = low.empty() ? 0x808080u : lower.next();
                    auto channel = [&](unsigned i) {
                        int shift = 16 - 8 * i;
                        int detail = int((d >> shift) & 255);
                        int base = int((c >> shift) & 255);
                        int value = (base * detail * int(tint[i])) / (128 * 128);
                        return uint32_t(std::clamp(value, 0, 255)) << shift;
                    };
                    c = channel(0) | channel(1) | channel(2);
                }
                auto cloud = sky::mix(line[x], c, alpha);
                line[x] = obscured ? sky::mix(cloud, fog, obscured) : cloud;
            }
        });
    }
};

namespace sky {
// Four uint4 records per scanline, followed by the two mip chains.
// The renderer uploads only the rows when the cloud textures are unchanged.
inline void prepare(std::vector<uint32_t> &words, const Sky *map, int w, int h, const Player &p,
                    double horizon, double focal, const WacRuntime::Weather &weather, double elapsed) {
    if (w < 1 || h < 1 || w > 16384 || h > 16384)
        throw std::invalid_argument("Invalid sky dimensions");
    auto color = [](const WacRuntime::Color &c, uint32_t fallback) {
        if (c[0] < 0) return fallback;
        return (uint32_t(c[0]) << 16) | (uint32_t(c[1]) << 8) | uint32_t(c[2]);
    };
    uint32_t haze = color(weather.fog, 0xe4d9c2), sky = color(weather.sky, 0x658aa5);
    uint32_t band = color(weather.skyFog, haze);
    size_t count = size_t(h) * 16;
    words.assign(count, 0);
    for (int y = 0; y < h; ++y) {
        // landscape.cpp rounds each gradient channel, unlike sky::mix.
        double f = std::clamp(1. - (horizon - y) / (h * .65), 0., 1.);
        auto channel = [&](int shift) {
            return uint32_t(((sky >> shift) & 255) * (1 - f) +
                            ((band >> shift) & 255) * f + .5) << shift;
        };
        words[16 * y] = y + .5 >= horizon && weather.fogDistance > 0 && weather.fog[0] >= 0
                            ? haze : channel(16) | channel(8) | channel(0);
    }
    if (!map) return;
    auto pack = [&](const Layer &layer) {
        uint32_t offset = uint32_t(words.size() - count);
        if (!layer.empty()) {
            unsigned size = 256;
            for (const auto &mip : layer.mip) {
                if (mip.size() != size * size) throw std::invalid_argument("Incomplete sky mip");
                words.insert(words.end(), mip.begin(), mip.end());
                size /= 2;
            }
        }
        return offset;
    };
    auto upper = pack(map->high), lower = pack(map->low);
    map->rows(w, h, p, horizon, focal, weather, elapsed,
              [&](int y, Layer::Row a, Layer::Row b, unsigned alpha, uint32_t fog,
                  unsigned obscured, const unsigned *tint) {
        auto row = words.data() + y * 16;
        row[1] = alpha;
        row[2] = obscured;
        row[3] = fog;
        row[4] = (tint[0] << 16) | (tint[1] << 8) | tint[2];
        if (!alpha) return;
        row[5] = a.width;
        // Sum of all larger levels of the square mip chain.
        auto offset = (256u * 256u - a.width * a.width) * 4 / 3;
        row[6] = a.pixels ? upper + offset + 1 : 0;
        row[7] = b.pixels ? lower + offset + 1 : 0;
        row[8] = a.u;
        row[9] = a.v;
        row[10] = a.du;
        row[11] = a.dv;
        row[12] = b.u;
        row[13] = b.v;
        row[14] = b.du;
        row[15] = b.dv;
    });
}
} // namespace sky
} // namespace bhd
