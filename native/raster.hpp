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
struct MeshSink {
    virtual ~MeshSink() = default;
    virtual void submit(const Raster &, const Triangle &, Vertex, Vertex, Vertex,
                        Vertex, Vertex, Vertex) = 0;
    virtual void flush(const Raster &) = 0;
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
                    if (tri.texture) {
                        auto uv =
                            (ta * ((1 - i - j) * a.z) + tb * (i * b.z) + tc * (j * c.z)) * (1. / z);
                        color = surface ? surface->sample(uv.x, uv.y, tri.cutout, facet.mip)
                                        : texel(*tri.texture, uv.x, uv.y, tri.cutout);
                        if (color == 0x1000000)
                            continue;
                        if (surface) {
                            Vertex weights{(1 - i - j) * a.z, i * b.z, j * c.z};
                            auto view = unitNormal({w * .5 - x, horizon - y, -focal});
                            color = facet.shade(color, uv, weights, view, *surface);
                        }
                    }
                    depth[n] = float(z);
                    pixels[n] = lighting ? lighting->shade(color, 1. / z) : color;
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
