#pragma once
#include "geometry.hpp"
#include "raster.hpp"
#include <cstring>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace bhd {
// Device-independent word offsets match the std430 array in native_mesh.frag.
// Keep references alive until reset so recycled pointers cannot alias
// materials.
class VulkanMeshes final : public MeshSink {
    obhd::Geometry pipeline;
    std::vector<obhd::MeshVertex> vertices;
    std::vector<uint32_t> words{0};
    std::unordered_map<std::shared_ptr<const Surface>, uint32_t> materials;
    std::unordered_map<std::shared_ptr<const Bytes>, uint32_t> images;
    std::array<uint32_t, size_t(Finish::Count)> grains{};
    uint64_t revision = 1;
    struct Full {};
    static constexpr size_t budget = obhd::Geometry::maxWords;

    uint32_t allocate(size_t count) {
        if (count > budget - words.size())
            throw Full{};
        auto offset = uint32_t(words.size());
        words.resize(words.size() + count);
        ++revision;
        return offset;
    }

    static uint32_t bits(float f) {
        uint32_t value;
        std::memcpy(&value, &f, sizeof value);
        return value;
    }

    uint32_t tile(Finish kind) {
        auto &offset = grains.at(size_t(kind));
        if (offset)
            return offset;
        offset = allocate(128 * 128 * 4);
        for (unsigned i = 0; i < 128 * 128; ++i) {
            auto &g = grain(kind, i % 128, i / 128);
            uint32_t p = offset + i * 4;
            words[p] = bits(g.dx);
            words[p + 1] = bits(g.dy);
            words[p + 2] = bits(g.tint);
            words[p + 3] = bits(g.rough);
        }
        return offset;
    }

    uint32_t image(const std::shared_ptr<const Bytes> &source) {
        if (!source)
            return 0;
        auto it = images.find(source);
        if (it != images.end())
            return it->second;
        const auto &data = *source;
        auto read = [&](size_t at) {
            uint32_t v;
            std::memcpy(&v, data.data() + at, 4);
            return v;
        };
        const bool raw = data.size() >= 16 && read(0) == 0x41424752;
        const bool dds = data.size() >= 128 && read(0) == 0x20534444;
        unsigned w = raw ? read(4) : dds ? read(16) : 1;
        unsigned h = raw ? read(8) : dds ? read(12) : 1;
        if (!w || !h || w > 4096 || h > 4096 || (raw && data.size() != 12 + size_t(w) * h * 4))
            w = h = 1;
        auto header = allocate(13 + size_t(w) * h);
        words[header] = 1;
        words[header + 1] = UINT32_MAX;
        words[header + 10] = w;
        words[header + 11] = h;
        words[header + 12] = header + 13;
        auto *dst = words.data() + header + 13;
        if (raw && data.size() == 12 + size_t(w) * h * 4) {
            std::memcpy(dst, data.data() + 12, size_t(w) * h * 4);
        } else {
            // Use the original BC decoder once. Retain RGB under masked pixels
            // because one texture may serve both opaque and cutout faces.
            RenderPool::instance().split(h, 32, [&](int y0, int y1) {
                for (int y = y0; y < y1; ++y)
                    for (unsigned x = 0; x < w; ++x) {
                        double u = (x + .5) / w, v = (y + .5) / h;
                        auto c = texel(data, u, v, true);
                        dst[y * w + x] = c == 0x1000000 ? texel(data, u, v) : c | 0xff000000u;
                    }
            });
        }
        images.emplace(source, header);
        return header;
    }

    uint32_t material(const Triangle &tri) {
        if (!tri.texture)
            return 0;
        auto &s = tri.surface;
        if (!s || s->levels.empty())
            return image(tri.texture);
        auto it = materials.find(s);
        if (it != materials.end())
            return it->second;
        const auto header = allocate(10 + 3 * s->levels.size());
        words[header] = uint32_t(s->levels.size());
        words[header + 1] = uint32_t(s->kind);
        words[header + 2] = uint32_t(s->sourceLevel);
        words[header + 3] = bits(s->metalFactor);
        words[header + 4] = bits(s->roughFactor);
        words[header + 5] = image(s->normalMap);
        words[header + 6] = image(s->ormMap);
        words[header + 7] = image(s->occlusionMap);
        if (!s->relief.empty()) {
            const auto &m = s->levels.at(size_t(s->sourceLevel));
            if (s->relief.size() != m.rgba.size())
                throw std::runtime_error("Invalid relief dimensions");
            auto p = allocate(s->relief.size());
            words[header + 8] = p;
            for (auto v : s->relief)
                words[p++] =
                    uint8_t(v.x) | (uint32_t(uint8_t(v.y)) << 8) | (uint32_t(uint8_t(v.rough)) << 16);
        }
        words[header + 9] = tile(s->kind);
        auto p = header + 10;
        for (auto &m : s->levels) {
            if (m.width <= 0 || m.height <= 0 || size_t(m.width) * m.height != m.rgba.size())
                throw std::runtime_error("Invalid GPU texture dimensions");
            auto offset = allocate(m.rgba.size());
            words[p++] = m.width;
            words[p++] = m.height;
            words[p++] = offset;
            std::copy(m.rgba.begin(), m.rgba.end(), words.begin() + offset);
        }
        materials.emplace(s, header);
        return header;
    }

  public:
    uint64_t draws = 0, triangles = 0;
    explicit VulkanMeshes(SDL_GPUDevice *device) : pipeline(device) {}
    void reset() {
        vertices.clear();
        images.clear();
        materials.clear();
        words.resize(1);
        grains.fill(0);
        ++revision;
    }
    void submit(const Raster &r, const Triangle &tri, Vertex a, Vertex b, Vertex c, Vertex na, Vertex nb,
                Vertex nc) override {
        if (vertices.size() >= 3 * 262144)
            flush(r);
        uint32_t handle;
        try {
            handle = material(tri);
        } catch (Full &) {
            flush(r);
            reset();
            try {
                handle = material(tri);
            } catch (Full &) {
                throw std::runtime_error("Material exceeds Vulkan buffer budget");
            }
        }
        if (tri.cutout)
            handle |= 0x80000000u;
        auto emit = [&](Vertex v, Vertex uv, Vertex n) {
            vertices.push_back({{float(v.x), float(v.y), float(v.z)},
                                {float(uv.x), float(uv.y)},
                                {float(n.x), float(n.y), float(n.z)},
                                tri.color,
                                handle});
        };
        emit(a, tri.uv[0], na);
        emit(b, tri.uv[1], nb);
        emit(c, tri.uv[2], nc);
    }
    void flush(const Raster &r) override {
        if (vertices.empty())
            return;
        obhd::Camera camera{{float(r.w), float(r.h), float(r.focal), float(r.horizon)},
                            {1, 1, 1, 0},
                            {0, 0, 0, -1},
                            {float(r.sun.x), float(r.sun.y), float(r.sun.z), float(r.sunlight)}};
        if (r.lighting) {
            for (int i = 0; i < 3; i++) {
                camera.gain[i] = float(r.lighting->gain[i]);
                camera.haze[i] = float(r.lighting->haze[i]);
            }
            camera.gain[3] = float(r.lighting->density);
        }
        if (r.clipHeight > r.eye.z)
            camera.haze[3] = float(r.clipHeight - r.eye.z);
        pipeline.draw(r.pixels, r.depth, r.w, r.h, camera, vertices, words, revision);
        ++draws;
        triangles += vertices.size() / 3;
        vertices.clear();
    }
};
} // namespace bhd
