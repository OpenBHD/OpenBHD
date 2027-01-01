#pragma once
#include "environment.hpp"
#include "brdf.hpp"
#include <algorithm>
#include <cmath>

namespace bhd {
inline double intersect(Vertex o, Vertex d, const Triangle &t) {
    Vertex u = t.b - t.a, v = t.c - t.a, s = o - t.a;
    auto h = cross(d, v);
    double det = dot(u, h);
    if (std::abs(det) < 1e-10)
        return INFINITY;
    double a = dot(s, h) / det;
    if (a < 0 || a > 1)
        return INFINITY;
    auto q = cross(s, u);
    double b = dot(d, q) / det;
    if (b < 0 || b + a > 1)
        return INFINITY;
    double z = dot(v, q) / det;
    return z > .0001 ? z : INFINITY;
}
struct Raster;
// A hardware pass consumes camera-space triangles before CPU clipping.
// The destination is shared with terrain, water and the post effects.
struct Sky;
class TerrainDetail;
struct GroundPixel {
    uint32_t colorFlags;
    float distance, footprint;
    uint32_t slopeShadow;
};
struct WaterPixel {
    float z, x, y, ripple, fresnel;
    uint32_t bed, foam, white;
};
struct Billboard {
    const uint32_t *pixels;
    int width, height;
    float x, y, z, cs, sn, size, opacity, softness;
    uint32_t tint;
    bool additive;
};
struct MeshSink {
    virtual ~MeshSink() = default;
    virtual void submit(const Raster &, const Triangle &, Vertex, Vertex, Vertex,
                        Vertex, Vertex, Vertex) = 0;
    virtual void flush(const Raster &) = 0;
    // Software consumers explicitly request the last color and depth.
    virtual void resolve() {}
    virtual void foreground() {}
    virtual bool shade(const Raster &) { return false; }
    virtual bool onDevice() const { return false; }
    virtual bool foliage(const Raster &, const std::vector<uint32_t> &, Vertex, Vertex, Vertex,
                         Vertex, double, double, int, int, uint32_t, bool) { return false; }
    virtual void sprite(const Billboard &) {}
    virtual GroundPixel *landscape(const Sky *, int, int, const Player &, double, double,
                                  const WacRuntime::Weather &, double) { return nullptr; }
    virtual void terrain(const Lighting &, const Lighting &, double, double, double, double,
                         double, double, const std::shared_ptr<const TerrainDetail> &) {}
    virtual void submerge(const Raster &, float, uint32_t, const float *) {}
    virtual void night(bool) {}
    virtual void pushCamera() {}
    virtual void roll(const Raster &, uint32_t *, float *, int, int, double) {}
    virtual void rememberSight() {}
    virtual void optic(const Raster *, int, int, float, float) {}
    virtual bool beginMirror() { return false; }
    virtual void endMirror(const Raster &, const WaterPixel *) {}
    virtual void light(const Raster &, Vertex, double, double, double, double, uint32_t, Vertex) {}
    virtual void finishEffects() {}
    virtual bool direct() const { return false; }
};

struct Raster {
    int w, h;
    double focal, horizon;
    uint32_t *pixels;
    float *depth;
    Vertex eye, right, forward;
    const Lighting *lighting = nullptr;
    double clipHeight = -INFINITY;
    int leftBound = 0, rightBound = 2147483647;
    const Instance *instance = nullptr;
    Vertex sun{};
    double sunlight = 0;
    MeshSink *sink = nullptr;
    MeshSink *pending = nullptr;
    float receiverGain = 1.f;
    void spritePixel(int x, int y, double z, uint32_t rgb, float alpha = 1) const {
        static constexpr uint32_t white = 0xffffffffu;
        pending->sprite({&white, 1, 1, float(x), float(y), float(z), 1, 0, 1, alpha, 0, rgb, false});
    }
    void resolve() const { if (pending) pending->resolve(); }
    Vertex direction(Vertex n) const { return {dot(n, right), -n.z, dot(n, forward)}; }
    Vertex camera(Vertex v) const {
        auto r = v - eye;
        return {dot(r, right), -r.z, dot(r, forward)};
    }
    Vertex project(Vertex v) const {
        return {w * .5 + v.x * focal / v.z, horizon + v.y * focal / v.z, 1. / v.z};
    }
    void fill(Vertex a, Vertex b, Vertex c, const Triangle &tri, Vertex ta, Vertex tb, Vertex tc,
              Vertex na = {}, Vertex nb = {}, Vertex nc = {}) {
        double left = std::max(double(leftBound), std::min({a.x, b.x, c.x}));
        double rightEdge = std::min(std::min(w, rightBound) - 1., std::max({a.x, b.x, c.x}));
        double top = std::max(0., std::min({a.y, b.y, c.y}));
        double bottom = std::min(h - 1., std::max({a.y, b.y, c.y}));
        if (left > rightEdge || top > bottom)
            return;
        Vertex u = b - a, v = c - a;
        double det = u.x * v.y - u.y * v.x;
        if (std::abs(det) < 1e-8)
            return;
        Facet facet;
        auto surface = lighting ? tri.surface.get() : nullptr;
        if (surface) {
            facet.normal[0] = na;
            facet.normal[1] = nb;
            facet.normal[2] = nc;
            facet.setup(a, b, c, ta, tb, tc, *surface, focal, horizon, w * .5, sun, sunlight);
        }
        for (int y = int(std::ceil(top)); y <= bottom; ++y) {
            for (int x = int(std::ceil(left)); x <= rightEdge; ++x) {
                double i = ((x - a.x) * v.y - (y - a.y) * v.x) / det;
                double j = ((y - a.y) * u.x - (x - a.x) * u.y) / det;
                if (i < 0 || j < 0 || i + j > 1)
                    continue;
                double z = a.z + i * u.z + j * v.z;
                int n = y * w + x;
                if (z > depth[n]) {
                    if (clipHeight > eye.z && horizon - (y + .5) < (clipHeight - eye.z) * focal * z)
                        continue;
                    uint32_t color = tri.color;
                    if (tri.texture && (pixels || tri.cutout)) {
                        auto uv =
                            (ta * ((1 - i - j) * a.z) + tb * (i * b.z) + tc * (j * c.z)) * (1. / z);
                        color = surface ? surface->sample(uv.x, uv.y, tri.cutout, facet.mip)
                                        : texel(*tri.texture, uv.x, uv.y, tri.cutout);
                        if (color == 0x1000000)
                            continue;
                        if (surface) {
                            Vertex weights{(1 - i - j) * a.z, i * b.z, j * c.z};
                            auto view = unitNormal({w * .5 - x, horizon - y, -focal});
                            color = facet.shade(color, uv, weights, view, *surface, lighting->haze);
                        }
                    }
                    depth[n] = float(z);
                    if (pixels) pixels[n] = lighting ? lighting->shade(color, 1. / z) : color;
                }
            }
        }
    }
    // Clip against the eye plane before projecting any part of a primitive.
    void triangle(Vertex a, Vertex b, Vertex c, const Triangle &tri,
                  const std::array<Vertex, 3> *basis = nullptr) {
        constexpr double nearZ = .035;
        // Reject entire primitives outside this worker's horizontal strip
        // before transforming normals or doing near-plane interpolation.
        if (std::max({a.z, b.z, c.z}) < nearZ)
            return;
        double lo = (leftBound - w * .5) / focal, hi = (std::min(w, rightBound) - w * .5) / focal;
        if ((a.x < lo * a.z && b.x < lo * b.z && c.x < lo * c.z) ||
            (a.x > hi * a.z && b.x > hi * b.z && c.x > hi * c.z))
            return;
        double upper = -horizon / focal, lower = (h - horizon) / focal;
        if ((a.y < upper * a.z && b.y < upper * b.z && c.y < upper * c.z) ||
            (a.y > lower * a.z && b.y > lower * b.z && c.y > lower * c.z))
            return;
        Vertex clipped[4], uv[4], prev = c, last = tri.uv[2];
        auto normal = [&](int i) {
            if (basis && tri.surface) {
                auto n = tri.normals[i];
                return (*basis)[0] * n.x + (*basis)[1] * n.y + (*basis)[2] * n.z;
            }
            return instance && tri.surface ? direction(instance->normal(tri.normals[i], tri))
                                           : Vertex{};
        };
        // Enhanced mip selection uses the UV area of each clipped triangle.
        // Hardware clipping alone would interpolate the original affine UVs
        // across the eye plane and blur walls that extend behind the camera.
        if (sink && (!tri.surface || std::min({a.z, b.z, c.z}) >= nearZ)) {
            sink->submit(*this, tri, a, b, c, normal(0), normal(1), normal(2));
            return;
        }
        auto prepare = [&](Vertex position) { return sink ? position : project(position); };
        Vertex normals[4], previous = normal(2);
        int count = 0, k = 0;
        for (auto next : {a, b, c}) {
            auto nextNormal = normal(k);
            Vertex curr = tri.uv[k++];
            if ((prev.z >= nearZ) != (next.z >= nearZ)) {
                double fraction = (nearZ - prev.z) / (next.z - prev.z);
                normals[count] = previous + (nextNormal - previous) * fraction;
                uv[count] = last + (curr - last) * fraction;
                clipped[count++] = prepare(prev + (next - prev) * fraction);
            }
            if (next.z >= nearZ) {
                normals[count] = nextNormal;
                uv[count] = curr;
                clipped[count++] = prepare(next);
            }
            previous = nextNormal;
            prev = next;
            last = curr;
        }
        if (sink) {
            auto part = tri;
            for (int i = 2; i < count; ++i) {
                part.uv = {uv[0], uv[i - 1], uv[i]};
                sink->submit(*this, part, clipped[0], clipped[i - 1], clipped[i],
                             normals[0], normals[i - 1], normals[i]);
            }
            return;
        }
        for (int i = 2; i < count; ++i)
            fill(clipped[0], clipped[i - 1], clipped[i], tri, uv[0], uv[i - 1], uv[i], normals[0],
                 normals[i - 1], normals[i]);
    }
    void draw(const Triangle &t) { triangle(camera(t.a), camera(t.b), camera(t.c), t); }
};
} // namespace bhd
