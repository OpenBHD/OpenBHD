#pragma once
#include "world.hpp"
#include "../weapons/irons.hpp"
#include "../weapons/optics.hpp"
#include <algorithm>
#include <map>
#include <string_view>
#include <tuple>
#include <unordered_map>

namespace bhd {
// Render-only refinement of low-sided rounds. A geometric edge is the
// unit of subdivision. Its two uses keep separate UVs and hard normals.
class Rigid {
    using Mesh = std::vector<Triangle>;
    std::unordered_map<const Mesh *, Mesh> close;

    static bool protectedEdge(Vertex a, Vertex b, std::string_view file) {
        auto intersects = [&](Vertex eye, Vertex axis, double radius) {
            axis = unitNormal(axis);
            auto radial = [&](Vertex p) { return p - axis * dot(p, axis); };
            Vertex r = radial(a - eye), span = radial(b - a);
            double t = std::clamp(-dot(r, span) / std::max(1.e-20, dot(span, span)), 0., 1.);
            auto nearest = r + span * t;
            return dot(nearest, nearest) < radius * radius;
        };
        for (auto &o : oculars)
            if ((file.empty() || file == o.name) &&
                intersects({o.x, o.y, o.z}, {o.ax, o.ay, o.az}, o.radius + .006))
                return true;
        for (auto &i : irons)
            if ((file.empty() || file == i.file) &&
                intersects({i.x * .001, i.y * .001, i.z * .001},
                           {i.fx - i.x, i.fy - i.y, i.fz - i.z}, .009))
                return true;
        return false;
    }

    struct Split {
        int other = -1;
        Vertex midpoint{};
        bool cap = false;
    };
    struct Side {
        Vertex a, b, na, nb, face;
        bool reverse;
        Side(const Triangle &t, int k) {
            const Vertex p[] = {t.a, t.b, t.c};
            a = p[k];
            b = p[(k + 1) % 3];
            na = t.normals[k];
            nb = t.normals[(k + 1) % 3];
            face = unitNormal(cross(t.b - t.a, t.c - t.a));
            reverse = std::tie(a.x, a.y, a.z) > std::tie(b.x, b.y, b.z);
            if (reverse) {
                std::swap(a, b);
                std::swap(na, nb);
            }
        }
        bool flat() const { return dot(na, nb) > .9999 && std::abs(dot(face, na)) > .999; }
    };

    static void candidate(const Mesh &source, std::vector<Split> &split, int i, int j,
                          bool weapon, std::string_view file) {
        const auto &a = source[i / 3], &b = source[j / 3];
        if (a.cutout || b.cutout || a.joint != b.joint || a.object != b.object)
            return;
        Side x(a, i % 3), y(b, j % 3);
        if (x.reverse == y.reverse)
            return;
        if (x.flat()) {
            std::swap(x, y);
            std::swap(i, j);
        }
        double cosine = dot(x.na, x.nb);
        if (cosine < .38 || cosine > .995 || dot(x.na, x.face) * dot(x.nb, x.face) < .55)
            return;
        Vertex direction = unitNormal(x.na + x.nb);
        if (std::abs(dot(direction, x.face)) < .93)
            return;
        // A flat end plate can follow its adjoining rim in its own plane.
        // All other seams need matching smooth normals on both sides.
        bool cap = y.flat();
        if (cap) {
            double tilt = dot(direction, y.face);
            if (std::abs(tilt) > .12)
                return;
            direction = unitNormal(direction - y.face * tilt);
        } else if (dot(x.na, y.na) < .999 || dot(x.nb, y.nb) < .999 ||
                   std::abs(dot(y.face, direction)) < .93)
            return;
        // Solve the circular sagitta from chord and endpoint normals.
        // The axial component of a cylinder's diagonal cancels here.
        Vertex e = x.b - x.a;
        double span = dot(e, x.nb - x.na);
        if (span <= 0 || std::abs(dot(e, x.nb + x.na)) > .65 * span)
            return;
        double rise = span / (4 * (1 + std::sqrt(.5 + .5 * cosine)));
        if (rise < (weapon ? .00005 : .0005) || rise > (weapon ? .0025 : .042) ||
            (weapon && protectedEdge(x.a, x.b, file)))
            return;
        Vertex mid = (x.a + x.b) * .5 + direction * rise;
        split[i] = {j, mid, false};
        split[j] = {i, mid, cap};
    }

    // Indices 0..2 are the original vertices, 3..5 are AB, BC and CA.
    template <class Emit> static void children(int mask, Emit emit) {
        if (mask == 7) {
            emit(0, 3, 5);
            emit(1, 4, 3);
            emit(2, 5, 4);
            emit(3, 4, 5);
            return;
        }
        for (int i = 0; i < 3; ++i) {
            int j = (i + 1) % 3, k = (i + 2) % 3;
            if (!(mask & (1 << i)) || (mask & (1 << k)))
                continue;
            emit(i, i + 3, k);
            if (mask & (1 << j)) {
                emit(i + 3, j, j + 3);
                emit(i + 3, j + 3, k);
            } else {
                emit(i + 3, j, k);
            }
            return;
        }
    }

    static Mesh generate(const Mesh &source, bool weapon, std::string_view file) {
        if (source.empty() || source.size() > 24000)
            return {};
        std::vector<Split> split(source.size() * 3);
        std::map<std::array<double, 6>, std::array<int, 2>> edges;
        for (int i = 0; i < int(split.size()); ++i) {
            Side s(source[i / 3], i % 3);
            auto &pair = edges[{s.a.x, s.a.y, s.a.z, s.b.x, s.b.y, s.b.z}];
            // One-based indices. Open and non-manifold edges stay fixed.
            if (!pair[0])
                pair[0] = i + 1;
            else
                pair[1] = pair[1] ? -1 : i + 1;
        }
        for (auto &entry : edges) {
            auto pair = entry.second;
            if (pair[1] > 0)
                candidate(source, split, pair[0] - 1, pair[1] - 1, weapon, file);
        }
        auto maskAt = [&](int i) {
            return int(split[i].other >= 0) | (int(split[i + 1].other >= 0) << 1) |
                   (int(split[i + 2].other >= 0) << 2);
        };
        std::vector<int> pending;
        for (int i = 0; i < int(split.size()); i += 3)
            if (maskAt(i))
                pending.push_back(i);
        // Reject isolated bumps and any foldover. Propagate the decision
        // across both uses of an edge so rejection cannot leave a crack.
        while (!pending.empty()) {
            int i = pending.back();
            pending.pop_back();
            int mask = maskAt(i);
            if (!mask)
                continue;
            auto &t = source[i / 3];
            Vertex p[] = {t.a, t.b, t.c, split[i].midpoint, split[i + 1].midpoint,
                          split[i + 2].midpoint};
            Vertex n = cross(t.b - t.a, t.c - t.a);
            bool valid = (mask & (mask - 1)) || split[i].cap || split[i + 1].cap || split[i + 2].cap;
            children(mask, [&](int a, int b, int c) {
                Vertex m = cross(p[b] - p[a], p[c] - p[a]);
                double d = dot(n, m);
                if (d <= .04 * dot(n, n) || d * d < .5 * dot(n, n) * dot(m, m))
                    valid = false;
            });
            if (!valid)
                for (int k = i; k < i + 3; ++k) {
                    int other = split[k].other;
                    if (other < 0)
                        continue;
                    split[k] = split[other] = {};
                    pending.push_back(other - other % 3);
                }
        }
        size_t extra = std::count_if(split.begin(), split.end(), [](auto &s) { return s.other >= 0; });
        if (!extra)
            return {};
        Mesh result;
        result.reserve(source.size() + extra);
        for (int i = 0; i < int(split.size()); i += 3) {
            const auto &t = source[i / 3];
            int mask = maskAt(i);
            if (!mask) {
                result.push_back(t);
                continue;
            }
            Vertex p[] = {t.a, t.b, t.c, split[i].midpoint, split[i + 1].midpoint,
                          split[i + 2].midpoint};
            auto midpoint = [](const std::array<Vertex, 3> &v, int a, bool normal) {
                if (a < 3)
                    return v[a];
                Vertex m = (v[a - 3] + v[(a - 2) % 3]) * .5;
                return normal ? unitNormal(m) : m;
            };
            children(mask, [&](int a, int b, int c) {
                auto &out = result.emplace_back(t);
                out.a = p[a];
                out.b = p[b];
                out.c = p[c];
                int j = 0;
                for (int k : {a, b, c}) {
                    out.uv[j] = midpoint(t.uv, k, false);
                    out.normals[j++] = midpoint(t.normals, k, true);
                }
            });
        }
        return result;
    }

  public:
    // Call once before adding skinned actors. Bound extra memory and keep
    // the unmodified collision mesh for all instances at all distances.
    void prepare(const World &world) {
        close.clear();
        size_t budget = 32 * 1024 * 1024 / sizeof(Triangle);
        for (auto &obj : world.objects) {
            if (!obj.mesh || obj.mesh->size() > budget)
                continue;
            auto slot = close.try_emplace(obj.mesh.get());
            if (!slot.second)
                continue;
            auto detail = generate(*obj.mesh, false, {});
            if (detail.size() <= budget) {
                budget -= detail.size();
                slot.first->second = std::move(detail);
            }
        }
    }

    const Mesh &mesh(const Instance &obj, double distance) const {
        if (distance <= 28 && !close.empty()) {
            auto it = close.find(obj.mesh.get());
            if (it != close.end() && !it->second.empty())
                return it->second;
        }
        return *obj.mesh;
    }

    static void refine(Mesh &viewmodel, std::string_view file = {}) {
        auto detail = generate(viewmodel, true, file);
        if (!detail.empty())
            viewmodel = std::move(detail);
    }
};
} // namespace bhd
