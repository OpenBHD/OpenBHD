#pragma once
#include "carriage.hpp"

namespace bhd {
class Emplacements {
    struct Mount {
        Socket socket;
        Vertex stand{}, bullet{};
        std::vector<Triangle> mesh;
    };
    Mount jeep, helicopter, humvee, pickup;

    const Mount *find(const Instance &v) const {
        const Mount *m = armedHumvee(v.type) ? &humvee
                         : v.type == 1255    ? &pickup
                         : v.type == 6207    ? &jeep
                         : v.type == 6284    ? &helicopter
                                             : nullptr;
        return m && !m->mesh.empty() ? m : nullptr;
    }

    static void prepare(Mount &m, const std::filesystem::path &root, const std::string &vehicle,
                        const std::string &socket, const std::string &weapon) {
        auto control = [](const auto &points, const std::string &name) {
            for (const auto &pt : points)
                if (pt.name == name)
                    return pt;
            throw std::runtime_error("Missing emplacement control " + name);
        };
        m.socket = control(sockets(root, vehicle), socket);
        auto points = sockets(root, weapon);
        m.bullet = control(points, "bullet").position;
        // UseGun is a handle, not a floor marker. Align the standing eye
        // with the authored sight height rather than the roof of the jeep.
        m.stand = control(points, "usegun").position;
        m.stand.y = control(points, "camera").position.y - 1.68;
        m.mesh = modelMesh(root, weapon);
        if (m.mesh.empty())
            throw std::runtime_error("Missing emplacement " + weapon);
    }

    // Heading is absolute in mission space. Apply only the difference from
    // the vehicle yaw so its pitch and roll still affect the gun.
    static Socket aimed(const Instance &v, const Mount &m, double heading) {
        double a = heading * .017453292519943295 - std::atan2(v.s, v.c);
        return {{}, m.socket.position, {std::sin(a), 0, std::cos(a)}};
    }

  public:
    void load(const std::filesystem::path &root, const World &world) {
        humvee = {};
        jeep = {};
        pickup = {};
        helicopter = {};
        for (const auto &v : world.objects) {
            if (armedHumvee(v.type) && humvee.mesh.empty())
                prepare(humvee, root, "fhum50.3di", "ewep01", "h50cal.3di");
            if (v.type == 1255 && pickup.mesh.empty())
                prepare(pickup, root, "etek1p.3di", "ewep01", "e50etek.3di");
            if (v.type == 6207 && jeep.mesh.empty())
                prepare(jeep, root, "vbl01.3di", "vbltur", "vbltur.3di");
            if (v.type == 6284 && helicopter.mesh.empty())
                prepare(helicopter, root, "mh53.3di", "ewep01", "minigun.3di");
        }
    }

    Vertex feet(const Instance &v) const {
        auto m = find(v);
        return m ? v.point(Carriage::gunPoint(m->socket, m->stand)) : v.position;
    }
    Vertex feet(const Instance &v, double heading) const {
        auto m = find(v);
        return m ? v.point(Carriage::gunPoint(aimed(v, *m, heading), m->stand)) : v.position;
    }
    Vertex muzzle(const Instance &v, double heading) const {
        auto m = find(v);
        return m ? v.point(Carriage::gunPoint(aimed(v, *m, heading), m->bullet)) : v.position;
    }

    // A Humvee gunner starts at turret height. Ground soldiers standing
    // beside the truck and passengers on the bench must not claim it.
    bool onTurret(const Instance &v, Vertex marker, bool convoy) const {
        if (!armedHumvee(v.type) || !find(v))
            return false;
        // The Team Sabre convoy places the crew on the centreline
        // one metre above the hull origin. Exclude side seats.
        auto at = v.local(marker - v.position);
        if (convoy && std::abs(at.x) < .1 && std::abs(at.z) < .75 && std::abs(at.y - 1.) < .05)
            return true;
        auto d = v.local(marker - v.point(humvee.socket.position));
        return std::abs(d.x) < .25 && std::abs(d.z) < 1. && d.y > .5 && d.y < 1.2;
    }
    int nearest(const World &world, Vertex position, size_t destination = SIZE_MAX) const {
        double best = INFINITY;
        int result = -1;
        for (size_t i = 0; i < world.objects.size(); ++i) {
            const auto &v = world.objects[i];
            if (!v.visible || armedHumvee(v.type) || !find(v))
                continue;
            if (destination != SIZE_MAX) {
                if (size_t(v.object) != destination || v.type != 1255)
                    continue;
                // Arrival is beside the front wheel, not on the gun platform.
                auto delta = v.local(position - v.position);
                return std::hypot(delta.x, delta.z) < 4 && std::abs(delta.y) <= 1.4 ? int(i) : -1;
            }
            if (v.type == 1255)
                continue;
            auto d = v.local(position - feet(v));
            // TS06: the four gunner markers lie within 0.45 m horizontally.
            // SSN 753 starts 1.26 m above standing height, inside the turret.
            if (std::hypot(d.x, d.z) > 1. || std::abs(d.y) > 1.4)
                continue;
            double distance = dot(d, d);
            if (distance < best) {
                best = distance;
                result = int(i);
            } else if (distance == best)
                result = -1;
        }
        return result;
    }

    void draw(Raster &r, const Instance &v, double heading) const {
        auto m = find(v);
        if (!v.visible || !m || !std::isfinite(heading))
            return;
        auto gun = aimed(v, *m, heading);
        auto d = gun.direction;
        std::array<Vertex, 3> basis{r.direction(v.direction({d.z, 0, -d.x})),
                                    r.direction(v.direction({0, 1, 0})),
                                    r.direction(v.direction(d))};
        auto point = [&](Vertex p) { return r.camera(v.point(Carriage::gunPoint(gun, p))); };
        for (const auto &tri : m->mesh)
            r.triangle(point(tri.a), point(tri.b), point(tri.c), tri, &basis);
    }
};
} // namespace bhd
