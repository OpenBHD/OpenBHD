#pragma once
#include "runtime.hpp"
#include <memory>
#include <cmath>
namespace bhd {
struct Vertex {
    double x, y, z;
};
// Both retail vertex formats use (0,0,0) where an authored normal
// is absent. Preserve that sentinel for the face normal fallback.
inline Vertex unitNormal(Vertex n) {
    double q = n.x * n.x + n.y * n.y + n.z * n.z;
    if (!(q > 1.e-12) || !std::isfinite(q))
        return {};
    double f = 1. / std::sqrt(q);
    return {n.x * f, n.y * f, n.z * f};
}
inline Vertex operator-(Vertex a, Vertex b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vertex operator+(Vertex a, Vertex b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vertex operator*(Vertex a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double dot(Vertex a, Vertex b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vertex cross(Vertex a, Vertex b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
struct Surface;
struct Triangle {
    Vertex a, b, c;
    uint32_t color;
    int object;
    std::array<Vertex, 3> uv{};
    std::shared_ptr<const Bytes> texture{};
    bool cutout = false;
    uint16_t joint = 0; // one-based index, zero for rigid triangles
    std::array<Vertex, 3> normals{};
    std::shared_ptr<const Surface> surface{};
    bool vehicleGlass = false;
    bool head = false;
};
uint32_t texel(const Bytes &, double, double, bool cutout = false);
struct Joint {
    enum Kind { mainRotor, tailRotor, wheel, cargoRamp, door } kind;
    Vertex pivot;
    bool steering;
    // Tail rotor axes can be canted. Other spins use +X or +Y.
    double axisX, axisY;
    Vertex x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
    double travel = 0; // signed hinge travel in radians
    Vertex rotate(Vertex v) const {
        return {x.x * v.x + y.x * v.y + z.x * v.z, x.y * v.x + y.y * v.y + z.y * v.z,
                x.z * v.x + y.z * v.y + z.z * v.z};
    }
    Vertex apply(Vertex v) const {
        double a = v.x - pivot.x, b = v.y - pivot.y, c = v.z - pivot.z;
        return {pivot.x + x.x * a + y.x * b + z.x * c, pivot.y + x.y * a + y.y * b + z.y * c,
                pivot.z + x.z * a + y.z * b + z.z * c};
    }
};
// GPM volumes have their own geometry, independent of visible roof details.
using Footprint = std::vector<std::vector<std::array<Vertex, 3>>>;
Footprint buildingFootprint(const Bytes &b, size_t firstLod);
inline bool mapBuilding(int type) {
    // The two slum huts have no radar footprint. Armory 01 has
    // a dedicated A marker in place of its footprint.
    if (type == 1111 || type == 1112 || type == 1125)
        return false;
    return (type >= 1085 && type <= 1098) || (type >= 1104 && type <= 1143) ||
           type == 1162 || type == 1181 || type == 1188 || type == 4206 || type == 1081 ||
           type == 1083;
}
class Curvature;
struct Instance {
    int object, type;
    Vertex position;
    double c, s, radius;
    std::shared_ptr<const std::vector<Triangle>> mesh;
    std::vector<Joint> joints{};
    bool visible = true;
    // Roll about local forward, then pitch about local right. Cache the
    // rotation once per boat tick for rendering, passengers and ray tests.
    double cr = 1, sr = 0, cp = 1, sp = 0;
    std::shared_ptr<const Curvature> curvature{};
    std::shared_ptr<const Footprint> footprint{};
    // Keep the installed mesh for collision, seating and animation controls.
    std::shared_ptr<const std::vector<Triangle>> visual{};
    double visualRadius = 0;
    bool animated() const { return !joints.empty(); }
    bool helicopter() const { return animated() && joints.front().kind == Joint::mainRotor; }
    // Absolute angles in radians, relative to the GPM bind pose.
    void pose(double mainAngle, double tailAngle, double wheelAngle, double steerAngle);
    void ramp(double fraction);
    Vertex point(Vertex v, const Triangle &t) const {
        return point(t.joint ? joints[t.joint - 1].apply(v) : v);
    }
    Vertex normal(Vertex n, const Triangle &t) const {
        return direction(t.joint ? joints[t.joint - 1].rotate(n) : n);
    }
    Triangle posed(Triangle t) const {
        if (t.joint) {
            const auto &j = joints[t.joint - 1];
            t.a = j.apply(t.a);
            t.b = j.apply(t.b);
            t.c = j.apply(t.c);
            for (auto &n : t.normals)
                n = j.rotate(n);
            t.joint = 0;
        }
        return t;
    }
    Vertex direction(Vertex v) const {
        if (sr || sp) {
            double up = sr * v.x + cr * v.y;
            v = {cr * v.x - sr * v.y, cp * up + sp * v.z, cp * v.z - sp * up};
        }
        return {c * v.x + s * v.z, -s * v.x + c * v.z, v.y};
    }
    Vertex point(Vertex v) const {
        auto d = direction(v);
        return {position.x + d.x, position.y + d.y, position.z + d.z};
    }
    Vertex local(Vertex v) const {
        double right = c * v.x - s * v.y, forward = s * v.x + c * v.y;
        double up = cp * v.z - sp * forward;
        return {cr * right + sr * up, cr * up - sr * right, sp * v.z + cp * forward};
    }
};
struct World {
    std::vector<Instance> objects;
    size_t triangles = 0;
};
std::vector<Triangle> modelMesh(const std::filesystem::path &root, const std::string &filename);
World loadWorld(const std::filesystem::path &root, const Mission &mission);
} // namespace bhd
