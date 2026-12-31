#pragma once
#include "geometry.hpp"
#include "raster.hpp"
#include "scene_passes.hpp"
#include "vulkan_landscape.hpp"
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
    VulkanLandscape landPass;
    obhd::Sprites sprites;
    obhd::Lights lights;
    obhd::Bank bank;
    obhd::Optic opticPass;
    obhd::Water water;
    obhd::Submerged submerged;
    obhd::Night goggles;
    bool nightActive = false;
    std::vector<obhd::Light> sources;
    float lightFocal = 0, lightHorizon = 0;
    SDL_GPUTexture *sight = nullptr;
    std::vector<obhd::Sprite> particles;
    std::vector<obhd::MeshVertex> vertices;
    // Patch atlases belong to the scene. Map changes clear these offsets.
    std::unordered_map<const uint32_t *, uint32_t> patches;
    std::vector<uint32_t> words{0};
    std::unordered_map<std::shared_ptr<const Surface>, uint32_t> materials;
    std::unordered_map<std::shared_ptr<const Bytes>, uint32_t> images;
    std::array<uint32_t, size_t(Finish::Count)> grains{};
    uint64_t revision = 1;
    using Step = obhd::Geometry::Step;
    Step next = Step::Start;
    bool presentDirect = false;
    uint32_t *color = nullptr;
    float *depth = nullptr;
    int width = 0, height = 0;
    void clearCache() {
        vertices.clear();
        images.clear();
        materials.clear();
        patches.clear();
        words.resize(1);
        grains.fill(0);
        ++revision;
    }
    struct CameraTarget {
        uint32_t *pixels;
        float *depth;
        int width, height;
        Step next;
    };
    std::vector<CameraTarget> cameras;
    SDL_GPUTexture *restore(const Raster &r) {
        finishEffects();
        if (!color) {
            // Terrain-only cameras still provide a valid source image.
            pipeline.record(r.pixels, r.depth, r.w, r.h, {}, {}, words, revision, Step::Start);
            ++uploads;
        }
        auto image = pipeline.popCamera();
        auto parent = cameras.back();
        cameras.pop_back();
        color = parent.pixels;
        depth = parent.depth;
        width = parent.width;
        height = parent.height;
        next = parent.next;
        return image;
    }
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
    explicit VulkanMeshes(SDL_GPUDevice *device)
        : pipeline(device), landPass(device), sprites(device), lights(device), bank(device), opticPass(device),
          water(device), submerged(device), goggles(device) {}
    uint64_t readbacks = 0, uploads = 0, shaded = 0;
    void reset() {
        clearCache();
        begin(false);
    }
    void begin(bool directOutput) {
        if (!cameras.empty())
            throw std::logic_error("Unbalanced camera passes");
        particles.clear();
        sources.clear();
        sight = nullptr;
        presentDirect = directOutput;
        next = Step::Start;
        color = nullptr;
        vertices.clear();
    }
    bool direct() const override { return presentDirect; }
    SDL_GPUTexture *image() const { return color ? pipeline.image() : nullptr; }
    bool onDevice() const override { return color != nullptr; }
    GroundPixel *landscape(const Sky *sky, int w, int h, const Player &p, double horizon,
                           double focal, const WacRuntime::Weather &weather, double elapsed) override {
        pipeline.prepare(w, h);
        next = Step::Landscape;
        return landPass.start(pipeline.image(), sky, w, h, p, horizon, focal, weather, elapsed);
    }
    void terrain(const Lighting &light, const Lighting &land, double repeat, double focal, double x,
                 double y, double east, double north, const std::shared_ptr<const TerrainDetail> &m) override {
        landPass.draw(pipeline.image(), light, land, repeat, focal, x, y, east, north, m);
    }
    void submerge(const Raster &r, float amount, uint32_t fog, const float *wave) override {
        auto src = pipeline.image();
        auto dst = pipeline.alternate();
        submerged.draw(dst, src, pipeline.visibility(), width, height,
                       float(r.horizon), float(r.focal), amount, fog, wave);
    }
    void night(bool start) override {
        nightActive = start;
        if (start) {
            goggles.remember(pipeline.visibility(), width, height);
        } else {
            auto src = pipeline.image();
            auto dst = pipeline.alternate();
            goggles.draw(dst, src, pipeline.visibility(), width, height);
        }
    }
    void pushCamera() override {
        finishEffects();
        cameras.push_back({color, depth, width, height, next});
        pipeline.pushCamera();
        color = nullptr;
        next = Step::Start;
    }
    bool beginMirror() override {
        if (!onDevice())
            return false;
        pushCamera();
        return true;
    }
    void endMirror(const Raster &mirror, const WaterPixel *field) override {
        auto reflection = restore(mirror);
        auto src = pipeline.image();
        auto dst = pipeline.alternate();
        water.draw(dst, src, pipeline.visibility(), reflection, width, height, field);
    }
    void rememberSight() override { sight = pipeline.snapshot(); }
    void optic(const Raster *lens, int x, int y, float radius, float dot) override {
        if (lens && nightActive) goggles.lens(pipeline.visibility(), x, y, radius);
        auto texture = lens ? restore(*lens) : sight;
        opticPass.draw(pipeline.image(), texture, x, y, radius, dot);
    }
    void roll(const Raster &src, uint32_t *out, float *z, int w, int h, double angle) override {
        auto srcDepth = pipeline.visibility();
        auto srcColor = restore(src);
        pipeline.prepare(w, h);
        bank.draw(pipeline.image(), pipeline.visibility(), srcColor, srcDepth, w, h, angle);
        color = out;
        depth = z;
        width = w;
        height = h;
        next = Step::Continue;
    }
    void light(const Raster &r, Vertex p, double radius, double power, double extent, double high,
               uint32_t rgb, Vertex axis) override {
        if (!particles.empty())
            finishEffects();
        lightFocal = float(r.focal);
        lightHorizon = float(r.horizon);
        sources.push_back({float(p.x), float(p.y), float(p.z), float(radius), float(power),
                           float(extent), float(high), rgb, float(axis.x), float(axis.y),
                           float(axis.z)});
    }
    void sprite(const Billboard &b) override {
        particles.push_back({b.pixels, b.width, b.height, b.x, b.y, b.z, b.cs, b.sn, b.size, b.opacity,
                             b.softness, b.tint, b.additive});
        if (particles.size() == 4096)
            finishEffects();
    }
    void finishEffects() override {
        if (!sources.empty()) {
            lights.draw(pipeline.image(), pipeline.visibility(), width, height, lightFocal, lightHorizon,
                        sources);
            sources.clear();
        }
        if (particles.empty())
            return;
        sprites.draw(pipeline.image(), pipeline.visibility(), width, height, particles);
        particles.clear();
    }
    void resolve() override {
        finishEffects();
        if (!color)
            return;
        pipeline.read(color, depth, width, height);
        ++readbacks;
        color = nullptr;
        next = Step::Start;
    }
    void foreground() override {
        if (color)
            next = Step::Foreground;
    }
    bool shade(const Raster &r) override {
        if (!color || r.w < 4 || r.h < 4)
            return false;
        pipeline.shade(float(r.focal), float(r.horizon));
        ++shaded;
        return true;
    }
    bool foliage(const Raster &r, const std::vector<uint32_t> &texture, Vertex a, Vertex b,
                 Vertex left, Vertex right, double top, double bottom, int low, int high,
                 uint32_t ground, bool enhanced) override {
        if (texture.size() != 256 * 512) throw std::invalid_argument("Invalid foliage atlas");
        if (vertices.size() >= 3 * 262144) flush(r);
        auto key = texture.data();
        if (!patches.count(key)) {
            if (budget - words.size() < texture.size()) {
                flush(r);
                clearCache();
            }
            auto offset = allocate(texture.size());
            std::copy(texture.begin(), texture.end(), words.begin() + offset);
            patches.emplace(key, offset);
        }
        // A blade card spans two vertical edges. Interpolate height in
        // metres so the fragment stage can sink it near the camera.
        uint32_t handle = patches.at(key) | 0x40000000u | (uint32_t(enhanced) << 31);
        auto emit = [&](Vertex v, Vertex edge, bool upper) {
            float y = upper ? float(edge.y) : -.115f;
            uint32_t tint = (ground & 0xffffffu) | (uint32_t(low & 15) << 24) |
                            (uint32_t(high & 15) << 28);
            vertices.push_back({{float(v.x), float(v.y)-y, float(v.z)},
                                {float(edge.x), y}, {float(edge.y), float(top), float(bottom)},
                                tint, handle});
        };
        emit(a, left, true);
        emit(a, left, false);
        emit(b, right, false);
        emit(a, left, true);
        emit(b, right, false);
        emit(b, right, true);
        return true;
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
            clearCache();
            try {
                handle = material(tri);
            } catch (Full &) {
                throw std::runtime_error("Material exceeds Vulkan buffer budget");
            }
        }
        if (tri.cutout)
            handle |= 0x80000000u;
        // The mounted .50 uses per-face light gain in Classic mode.
        uint32_t tint = tri.color & 0xffffffu;
        if (r.receiverGain != 1.f)
            tint |= uint32_t(std::clamp(r.receiverGain * 160.f + .5f, 1.f, 255.f)) << 24;
        auto emit = [&](Vertex v, Vertex uv, Vertex n) {
            vertices.push_back({{float(v.x), float(v.y), float(v.z)},
                                {float(uv.x), float(uv.y)},
                                {float(n.x), float(n.y), float(n.z)},
                                tint,
                                handle});
        };
        emit(a, tri.uv[0], na);
        emit(b, tri.uv[1], nb);
        emit(c, tri.uv[2], nc);
    }
    void flush(const Raster &r) override {
        if (vertices.empty() && color)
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
        if (color && (color != r.pixels || depth != r.depth || width != r.w || height != r.h))
            throw std::logic_error("Unresolved secondary camera");
        if (next == Step::Start || next == Step::Landscape)
            ++uploads;
        pipeline.record(r.pixels, r.depth, r.w, r.h, camera, vertices, words, revision, next);
        next = Step::Continue;
        color = r.pixels;
        depth = r.depth;
        width = r.w;
        height = r.h;
        ++draws;
        triangles += vertices.size() / 3;
        vertices.clear();
    }
};
} // namespace bhd
