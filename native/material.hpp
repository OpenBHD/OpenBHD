#pragma once
#include "world.hpp"
#include "tailoring.hpp"
#include "parallel.hpp"
#include <algorithm>
#include <cstring>
#include <map>
#include <string_view>

namespace bhd {
// Per-load opt-in. A scene owns its immutable maps through the mesh, so
// subsequent loads cannot replace a live texture in the renderer.
enum class Finish { Stone, Paint, Steel, Fabric, Skin, Scales, Leaf, Bark, Count };
inline Finish surfaceType(std::string name, std::string model, bool actor) {
    for (auto *s : {&name, &model})
        for (char &c : *s)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
    auto has = [](const std::string &s, std::initializer_list<const char *> list) {
        for (auto part : list)
            if (s.find(part) != std::string::npos)
                return true;
        return false;
    };
    if (name.rfind("a_c_", 0) == 0)
        return Finish::Scales;
    if (has(name, {"face", "fac0", "srgfac", "_somf", "_womf", "dlthd", "dlthh", "idltf", "irach",
                   "sashd", "smglrh", "_h.", "iaididf", "_pakfs", "cfac", "mcfac", "icivfh"}))
        return Finish::Skin;
    if (has(name, {"hand", "cnvs", "satch", "canvas"}))
        return Finish::Fabric;
    if (actor && name != "am203.dds" && name != "lrpggun.dds")
        return Finish::Fabric;
    if (has(model, {"_1st", "minigun", "50cal", "_3rd", "_gun"}) ||
        has(name, {"gun", "m203", "metal", "pipe", "gird", "fence"}))
        return Finish::Steel;
    if (has(name, {"bark", "trunk", "wood", "timbr"}))
        return Finish::Bark;
    if (has(model, {"palm", "bush", "tree", "mveg", "plant", "grass", "shrub"}) ||
        has(name, {"leaf", "palm", "bush", "tree", "grass", "fern"}))
        return Finish::Leaf;
    if (has(model, {"hum", "trk", "tank", "boat", "rhib", "ship", "hawk", "blkh", "fah6", "mh53",
                    "jeep", "car", "helo", "truck", "brad", "dc3", "landr", "hilux"}))
        return Finish::Paint;
    return Finish::Stone;
}
struct Surface {
    Finish kind;
    struct Mip {
        int width, height;
        std::vector<uint32_t> rgba;
        uint32_t at(int x, int y) const {
            return rgba[(y & (height - 1)) * width + (x & (width - 1))];
        }
    };
    std::vector<Mip> levels;
    float metalFactor = -1, roughFactor = 1;
    std::shared_ptr<const Bytes> normalMap{}, ormMap{}, occlusionMap{};
    struct Relief {
        int8_t x, y, rough;
    };
    std::vector<Relief> relief;
    // Bounded luminance slopes keep the painted seams in the retail UVs.
    // Ignore masked neighbors so transparent texels never bevel a cutout.
    void develop() {
        if (levels.empty() || levels[0].width > 512 || levels[0].height > 512)
            return;
        auto &m = levels[0];
        auto out = m.rgba;
        relief.reserve(out.size());
        auto luma = [](unsigned c) {
            return int((54 * ((c >> 16) & 255) + 183 * ((c >> 8) & 255) + 19 * (c & 255)) >> 8);
        };
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x) {
                auto c = m.at(x, y);
                int mid = luma(c);
                auto value = [&](int i, int j) {
                    auto a = m.at(i, j);
                    return (a >> 24) < 100 ? mid : luma(a);
                };
                int a = value(x - 1, y), b = value(x + 1, y), d = value(x, y - 1),
                    e = value(x, y + 1);
                int residual = 4 * mid - a - b - d - e;
                auto pack = [](int v) { return int8_t(std::clamp(v, -75, 75)); };
                relief.push_back({pack(a - b), pack(d - e), pack((120 - mid) / 2)});
                int edge = std::clamp(residual / 9, -12, 12);
                auto channel = [&](int shift) {
                    return unsigned(std::clamp(int((c >> shift) & 255) + edge, 0, 255)) << shift;
                };
                out[y * m.width + x] = (c & 0xff000000) | channel(16) | channel(8) | channel(0);
            }
        m.rgba.swap(out);
    }
    static unsigned lerp(unsigned a, unsigned b, unsigned f) {
        auto pair = [&](unsigned x, unsigned y) {
            return ((x * (256 - f) + y * f + 0x800080) >> 8) & 0xff00ff;
        };
        return pair(a & 0xff00ff, b & 0xff00ff) |
               (pair((a >> 8) & 0xff00ff, (b >> 8) & 0xff00ff) << 8);
    }
    uint32_t sample(double u, double v, bool cutout, int level) const {
        if (!std::isfinite(u) || !std::isfinite(v))
            return 0x998c75;
        const auto &m = levels[std::min(level, int(levels.size() - 1))];
        double x = (u - std::floor(u)) * m.width + .5, y = (v - std::floor(v)) * m.height + .5;
        int i = int(x), j = int(y);
        unsigned f = unsigned((x - i) * 256), g = unsigned((y - j) * 256);
        auto c = lerp(lerp(m.at(i - 1, j - 1), m.at(i, j - 1), f),
                      lerp(m.at(i - 1, j), m.at(i, j), f), g);
        return cutout && (c >> 24) < (level ? 94u : 128u) ? 0x1000000 : c & 0xffffff;
    }
    int sourceLevel = 0;
    void tailor(const Tailoring &pattern) {
        if (pattern.layout == Tailoring::None || levels.empty())
            return;
        int width = levels.front().width;
        if (width != levels.front().height || width < 128 || width > 512)
            return;
        // Generate only the extra levels. The authored levels take over as
        // soon as the pattern becomes smaller than one display pixel.
        Mip sheet{2048, 2048, {}};
        sheet.rgba.resize(2048 * 2048);
        RenderPool::instance().split(2048, 32, [&](int first, int last) {
            for (int y = first; y < last; ++y)
                for (int x = 0; x < 2048; x++) {
                    auto c = sample((x + .5) / 2048, (y + .5) / 2048, false, 0);
                    auto alpha = levels.front().at(x * width / 2048, y * width / 2048) & 0xff000000;
                    sheet.rgba[y * 2048 + x] = pattern.texel(c | alpha, x, y);
                }
        });
        std::vector<Mip> high;
        high.push_back(std::move(sheet));
        for (int size = 1024; size > width; size /= 2) {
            auto &prev = high.back();
            Mip next{size, size, {}};
            next.rgba.reserve(std::size_t(size) * size);
            for (int y = 0; y < size * 2; y += 2)
                for (int x = 0; x < size * 2; x += 2)
                    next.rgba.push_back(lerp(lerp(prev.at(x, y), prev.at(x + 1, y), 128),
                                             lerp(prev.at(x, y + 1), prev.at(x + 1, y + 1), 128),
                                             128));
            high.push_back(std::move(next));
        }
        sourceLevel = int(high.size());
        for (auto &m : levels)
            high.push_back(std::move(m));
        levels = std::move(high);
    }
    Surface(float metal, float rough, const Bytes &bgra)
        : kind(Finish::Paint), metalFactor(metal), roughFactor(rough) {
        unsigned w, h;
        std::memcpy(&w, bgra.data() + 4, 4);
        std::memcpy(&h, bgra.data() + 8, 4);
        // Surface sampling wraps with bit masks. Pad arbitrary PNG dimensions
        // to a power of two by resampling, leaving the classic texture intact.
        int width = 1, height = 1;
        while (unsigned(width) < w) width *= 2;
        while (unsigned(height) < h) height *= 2;
        Mip m{width, height, {}};
        m.rgba.resize(std::size_t(width) * height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                auto j = (2*y+1)*h/(2*height), i = (2*x+1)*w/(2*width);
                std::memcpy(&m.rgba[y*width+x], bgra.data()+12+(j*w+i)*4, 4);
            }
        levels.push_back(std::move(m));
        while (width > 1 || height > 1) {
            width = std::max(1, width/2);
            height = std::max(1, height/2);
            Mip next{width, height, {}};
            auto &prev = levels.back();
            next.rgba.reserve(std::size_t(width) * height);
            for (int y=0; y<height*2; y+=2)
                for (int x=0; x<width*2; x+=2)
                    next.rgba.push_back(lerp(lerp(prev.at(x,y),prev.at(x+1,y),128),
                                             lerp(prev.at(x,y+1),prev.at(x+1,y+1),128),128));
            levels.push_back(std::move(next));
        }
    }
    Surface(Finish finish, const Bytes &dds, const std::string &name = "") : kind(finish) {
        if (dds.size() < 128 || std::memcmp(dds.data(), "DDS ", 4) ||
            std::memcmp(dds.data() + 84, "DXT5", 4))
            return;
        auto read = [&](int p) {
            uint32_t v;
            std::memcpy(&v, dds.data() + p, 4);
            return v;
        };
        unsigned w = read(16), h = read(12);
        if (!w || !h || w > 2048 || h > 2048 || (w & (w - 1)) || (h & (h - 1)))
            return;
        size_t offset = 128;
        for (unsigned l = 0; l < std::clamp(read(28), 1u, 12u); ++l) {
            size_t bytes = ((std::size_t(w) + 3) / 4) * ((std::size_t(h) + 3) / 4) * 16;
            if (offset + bytes > dds.size())
                break;
            Bytes data(dds.begin(), dds.begin() + 128);
            data.insert(data.end(), dds.begin() + offset, dds.begin() + offset + bytes);
            std::memcpy(data.data() + 16, &w, 4);
            std::memcpy(data.data() + 12, &h, 4);
            Mip m{int(w), int(h), {}};
            m.rgba.reserve(std::size_t(w) * h);
            for (unsigned y = 0; y < h; y++)
                for (unsigned x = 0; x < w; x++) {
                    auto p = data.data() + 128 + 16 * ((y / 4) * ((w + 3) / 4) + x / 4);
                    uint64_t bits;
                    std::memcpy(&bits, p, 8);
                    unsigned a = p[0], b = p[1], d = a > b ? 7 : 5,
                             k = (bits >> (16 + 3 * ((y % 4) * 4 + x % 4))) & 7;
                    unsigned alpha = k == 0   ? a
                                     : k == 1 ? b
                                     : k > d  ? (k == 7 ? 255 : 0)
                                              : ((d + 1 - k) * a + (k - 1) * b) / d;
                    m.rgba.push_back(texel(data, (x + .5) / w, (y + .5) / h) | (alpha << 24));
                }
            levels.push_back(std::move(m));
            offset += bytes;
            if (w == 1 && h == 1)
                break;
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
        }
        develop();
        tailor(Tailoring(name));
    }
};
struct MaterialLoad {
    inline static thread_local MaterialLoad *current = nullptr;
    MaterialLoad *previous = current;
    std::map<std::pair<std::shared_ptr<const Bytes>, Finish>, std::shared_ptr<const Surface>> cache;
    // Several actor models share the very same uniform and face sheets.
    std::map<std::string, std::shared_ptr<const Surface>> wardrobe;
    explicit MaterialLoad(bool enabled) { current = enabled ? this : nullptr; }
    ~MaterialLoad() { current = previous; }
    MaterialLoad(const MaterialLoad &) = delete;
    static std::shared_ptr<const Surface> get(const std::shared_ptr<const Bytes> &data, Finish kind,
                                              const std::string &name = "") {
        if (!current || !data)
            return {};
        auto &slot = name.empty() ? current->cache[{data, kind}] : current->wardrobe[name];
        if (!slot) {
            auto p = std::make_shared<Surface>(kind, *data, name);
            if (!p->levels.empty())
                slot = p;
        }
        return slot;
    }
};
} // namespace bhd
