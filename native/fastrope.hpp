#pragma once
#include "raster.hpp"

namespace bhd {
class FastRope {
    std::shared_ptr<const Bytes> texture;
    std::shared_ptr<const Surface> surface;

  public:
    void load(const std::filesystem::path &root) {
        texture.reset();
        surface.reset();
        try {
            auto raw = member(root / "resource.pff", "lropefst.dds");
            if (raw.size() >= 128 && !std::memcmp(raw.data(), "DDS ", 4))
                texture = std::make_shared<Bytes>(std::move(raw));
        } catch (const std::runtime_error &) {
            // A missing texture should not hide a deployed line.
        }
        surface = MaterialLoad::get(texture, Finish::Fabric);
    }

    static Vertex anchor(const Instance &v) {
        // fblkhawf.3di Attach, below VEHICLE_SPECIAL1 on the starboard boom.
        // GPM control axes are forward, left, up in 16.16 fixed point.
        return v.point({124298. / 65536, -65087. / 65536, 13801. / 65536});
    }

    void draw(Raster &r, Vertex anchor, Vertex end, double elapsed) const {
        auto delta = end - anchor;
        double length = std::sqrt(dot(delta, delta));
        if (!(length > .001 && length < 1000) || !std::isfinite(elapsed))
            return;
        auto axis = delta * (1. / length);
        auto side =
            unitNormal(cross(axis, std::abs(axis.y) < .95 ? Vertex{0, 1, 0} : Vertex{1, 0, 0}));
        auto back = cross(axis, side);
        // Continue the six-sided stub in the retail mesh (93 by 80 mm).
        std::array<Vertex, 6> normal{
            side,      side * .5 + back * .8660254,  side * -.5 + back * .8660254,
            side * -1, side * -.5 - back * .8660254, side * .5 - back * .8660254};
        std::array<Vertex, 3> basis{r.direction({1, 0, 0}), r.direction({0, 1, 0}),
                                    r.direction({0, 0, 1})};
        Triangle tri{{}, {}, {}, 0x403c35, -1};
        tri.texture = texture;
        tri.surface = surface;

        // Small lateral vibration under rotor wash, fixed at both ends.
        int steps = std::clamp(int(std::ceil(length)), 1, 32);
        double sway = std::min(.035, .004 * length) * std::sin(elapsed * 3.);
        std::array<Vertex, 6> prev{}, next{};
        double v = 0;
        for (int j = 0; j <= steps; ++j) {
            double t = double(j) / steps;
            auto center = anchor + delta * t + side * (4 * t * (1 - t) * sway);
            for (int k = 0; k < 6; ++k)
                next[k] = r.camera(center + normal[k] * .0465);
            // Tile along physical distance to avoid stretching during payout.
            double w = t * length * 5.;
            if (j) {
                for (int k = 0; k < 6; ++k) {
                    int h = (k + 1) % 6;
                    double a = k / 3., b = (k + 1) / 3.;
                    tri.uv = {Vertex{a, v, 0}, Vertex{b, v, 0}, Vertex{a, w, 0}};
                    tri.normals = {normal[k], normal[h], normal[k]};
                    r.triangle(prev[k], prev[h], next[k], tri, &basis);
                    tri.uv = {Vertex{b, v, 0}, Vertex{b, w, 0}, Vertex{a, w, 0}};
                    tri.normals = {normal[h], normal[h], normal[k]};
                    r.triangle(prev[h], next[h], next[k], tri, &basis);
                }
            }
            v = w;
            prev = next;
        }
    }
};
} // namespace bhd
