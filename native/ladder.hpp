#pragma once
#include "raster.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace bhd {
// Rungs on the radio station are part of its collision mesh. Coordinates
// below stay in model space until we bind the route to a placed instance.
struct RoofLadder {
    size_t instance;
    Vertex foot, lip, roof, outward;

    static void collect(std::vector<RoofLadder> &out, size_t index, const Instance &obj) {
        if (obj.type != 1119 || !obj.mesh) return;
        struct Column {
            double x, z;
            std::vector<double> heights;
        };
        std::vector<Column> columns;
        for (auto &face : *obj.mesh) {
            auto a = face.a, b = face.b, c = face.c;
            auto lo = [](double x, double y, double z) { return std::min({x, y, z}); };
            auto hi = [](double x, double y, double z) { return std::max({x, y, z}); };
            double width = hi(a.x, b.x, c.x) - lo(a.x, b.x, c.x);
            if (width < .78 || width > .92 || hi(a.z, b.z, c.z) - lo(a.z, b.z, c.z) > .06 ||
                hi(a.y, b.y, c.y) - lo(a.y, b.y, c.y) > .11)
                continue;
            double x = lo(a.x, b.x, c.x) + width * .5;
            double z = (hi(a.z, b.z, c.z) + lo(a.z, b.z, c.z)) * .5;
            auto it = std::find_if(columns.begin(), columns.end(), [&](const Column &col) {
                return std::abs(col.x - x) < .06 && std::abs(col.z - z) < .06;
            });
            if (it == columns.end()) {
                columns.push_back({x, z, {}});
                it = columns.end() - 1;
            }
            it->heights.push_back(lo(a.y, b.y, c.y));
        }
        for (auto &col : columns) {
            auto &rungs = col.heights;
            std::sort(rungs.begin(), rungs.end());
            double last = rungs.front();
            int count = 1;
            for (double h : rungs) {
                if (h - last < .14) continue;
                if (h - last < .25 || h - last > .4) {
                    count = 0;
                    break;
                }
                ++count;
                last = h;
            }
            if (count < 8) continue;
            // Find support on the approach and beyond the lip, then
            // verify that the shaft is open all the way to the top.
            Vertex foot{col.x, rungs.front() + .4, col.z + .45};
            Vertex roof{col.x, last + .45, col.z - .95};
            auto drop = [&](Vertex &point) {
                double d = 1.;
                for (auto &face : *obj.mesh)
                    d = std::min(d, intersect(point, {0, -1, 0}, face));
                point.y -= d;
                return d < 1.;
            };
            if (!drop(foot) || !drop(roof)) continue;
            Vertex lip{foot.x, std::max(last + .18, roof.y + .2), foot.z};
            auto base = foot + Vertex{0, .05, 0};
            if (std::any_of(obj.mesh->begin(), obj.mesh->end(), [&](const Triangle &face) {
                    return intersect(base, {0, 1, 0}, face) < lip.y - base.y + 1.8;
                }))
                continue;
            out.push_back({index, obj.point(foot), obj.point(lip), obj.point(roof),
                           obj.direction({0, 0, 1})});
        }
    }
};

struct LadderGrip {
    size_t index = SIZE_MAX;
    double distance = 0;
    bool descending = false;
    Vertex start{};
    bool active() const { return index != SIZE_MAX; }
};
} // namespace bhd
