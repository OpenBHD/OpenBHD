#pragma once
#include "material.hpp"
#include <array>
#include <map>

namespace bhd {
// One subdivision step on smooth interior edges only. Index boundaries
// include texture seams, split normals and independent bone palettes.
// Keep them straight, including the unsplit edges of adjacent triangles.
class Curvature {
    struct Edge {
        size_t face;
        int corner;
    };
    struct Pair {
        Edge a, b;
    };
    std::vector<Pair> edges;
    std::vector<std::array<size_t, 3>> faces;
    double limit;
    static Vertex point(const Triangle &t, int i) { return i == 0 ? t.a : (i == 1 ? t.b : t.c); }
    // The cubic PN edge at t = 1/2, minus its linear midpoint. Evaluate
    // after skinning, so even the curved edge follows the current pose.
    static Vertex offset(Vertex v, Vertex a, Vertex b) {
        return (b * dot(v, b) - a * dot(v, a)) * .125;
    }

  public:
    Curvature(const std::vector<Triangle> &bind,
              const std::vector<std::array<uint32_t, 3>> &indices, double maxShift)
        : faces(bind.size()), limit(maxShift) {
        struct Link {
            Edge first{}, second{};
            size_t count = 0;
        };
        std::map<std::pair<uint32_t, uint32_t>, Link> links;
        if (bind.size() != indices.size())
            return;
        for (size_t i = 0; i < bind.size(); ++i)
            for (int j = 0; j < 3; ++j) {
                auto &l = links[std::minmax(indices[i][j], indices[i][(j + 1) % 3])];
                if (l.count++ == 0)
                    l.first = {i, j};
                else
                    l.second = {i, j};
            }
        for (auto &[key, link] : links) {
            if (link.count != 2)
                continue;
            auto [i, j] = link.first;
            auto [k, l] = link.second;
            if (i == k || indices[i][j] != indices[k][(l + 1) % 3])
                continue;
            const auto &t = bind[i], &u = bind[k];
            if (t.cutout || u.cutout || t.texture != u.texture ||
                (t.surface && t.surface->kind == Finish::Steel))
                continue;
            int next = (j + 1) % 3;
            auto a = t.normals[j], b = t.normals[next], v = point(t, next) - point(t, j);
            auto bend = offset(v, a, b);
            if (dot(a, b) < .25 || dot(bend, bend) < 1.e-7)
                continue;
            auto f = unitNormal(cross(t.b - t.a, t.c - t.a)),
                 g = unitNormal(cross(u.b - u.a, u.c - u.a));
            if (dot(f, g) < .5)
                continue;
            edges.push_back({link.first, link.second});
            faces[i][j] = faces[k][l] = edges.size();
        }
    }
    size_t size() const { return edges.size(); }
    void refine(const std::vector<Triangle> &mesh, std::vector<Triangle> &out,
                double amount = 1.) const {
        if (mesh.size() != faces.size() || !size() || amount <= 0) {
            out = mesh;
            return;
        }
        struct Mid {
            Vertex position, normal;
        };
        std::vector<Mid> points(edges.size() + 1);
        size_t n = 0;
        for (auto edge : edges) {
            auto [i, j] = edge.a;
            const auto &t = mesh[i];
            int k = (j + 1) % 3;
            auto a = point(t, j), b = point(t, k), v = b - a;
            auto na = t.normals[j], nb = t.normals[k];
            auto d = offset(v, na, nb);
            // Keep narrow strips and folded joints stable. Limit the
            // displacement to a fraction of either incident face altitude.
            auto clearance = [&](Vertex other) {
                auto normal = cross(v, other - a);
                double longest = std::max(
                    {dot(v, v), dot(other - a, other - a), dot(other - b, other - b), 1.e-15});
                return dot(normal, normal) / longest;
            };
            double safe = std::min(clearance(point(t, (j + 2) % 3)),
                                   clearance(point(mesh[edge.b.face], (edge.b.corner + 2) % 3)));
            double bound = std::min(limit * limit, .0064 * safe);
            double len = dot(d, d);
            if (len > bound)
                d = d * std::sqrt(bound / len);
            points[++n] = {(a + b) * .5 + d * amount, unitNormal(na + nb)};
        }
        out.clear();
        out.reserve(mesh.size() + 2 * edges.size());
        for (size_t i = 0; i < mesh.size(); i++) {
            const auto &t = mesh[i];
            auto ids = faces[i];
            int mask = (ids[0] ? 1 : 0) | (ids[1] ? 2 : 0) | (ids[2] ? 4 : 0);
            if (!mask) {
                out.push_back(t);
                continue;
            }
            struct Corner {
                Vertex p, n, uv;
            };
            Corner c[6];
            for (int j = 0; j < 3; j++) {
                c[j] = {point(t, j), t.normals[j], t.uv[j]};
                if (ids[j]) {
                    auto &m = points[ids[j]];
                    c[3 + j] = {m.position, m.normal, (t.uv[j] + t.uv[(j + 1) % 3]) * .5};
                }
            }
            auto emit = [&](int a, int b, int d) {
                auto &s = out.emplace_back(t);
                s.a = c[a].p;
                s.b = c[b].p;
                s.c = c[d].p;
                s.normals = {c[a].n, c[b].n, c[d].n};
                s.uv = {c[a].uv, c[b].uv, c[d].uv};
            };
            if (mask == 7) {
                emit(0, 3, 5);
                emit(3, 1, 4);
                emit(5, 4, 2);
                emit(3, 4, 5);
            } else {
                int a = mask == 1 || mask == 3 ? 0 : mask == 2 || mask == 6 ? 1 : 2;
                int b = (a + 1) % 3, d = (a + 2) % 3;
                if (ids[b]) {
                    emit(a, 3 + a, 3 + b);
                    emit(3 + a, b, 3 + b);
                    emit(a, 3 + b, d);
                } else {
                    emit(a, 3 + a, d);
                    emit(3 + a, b, d);
                }
            }
        }
    }
};

// Render-only detail. Never replace the simulation's shared meshes:
// queries, movement and damage continue to use the original GPP faces.
class SmoothActors {
    struct Entry {
        size_t index;
        int object;
        double distance;
        std::vector<Triangle> mesh;
    };
    std::array<Entry, 6> entries{};
    size_t used = 0;

  public:
    void prepare(const World &world, Vertex eye) {
        used = 0;
        for (const auto &o : world.objects) {
            if (!o.visible || !o.curvature || !o.mesh || !o.curvature->size())
                continue;
            auto v = o.position - eye;
            double d = dot(v, v);
            if (d >= 144)
                continue;
            size_t at = 0;
            while (at < used && entries[at].distance <= d)
                ++at;
            if (at == entries.size())
                continue;
            used = std::min(entries.size(), used + 1);
            for (size_t i = used - 1; i > at; --i) {
                entries[i].index = entries[i - 1].index;
                entries[i].distance = entries[i - 1].distance;
            }
            entries[at].index = &o - world.objects.data();
            entries[at].distance = d;
        }
        for (size_t i = 0; i < used; ++i) {
            auto &e = entries[i];
            auto &o = world.objects[e.index];
            o.curvature->refine(*o.mesh, e.mesh, std::min(1., (12. - std::sqrt(e.distance)) * .25));
            e.object = o.object;
        }
    }
    const std::vector<Triangle> &mesh(const Instance &o) const {
        if (o.curvature)
            for (size_t i = 0; i < used; i++)
                if (entries[i].object == o.object)
                    return entries[i].mesh;
        return *o.mesh;
    }
};
} // namespace bhd
