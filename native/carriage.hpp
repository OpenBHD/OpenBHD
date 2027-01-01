#pragma once
#include "actors.hpp"
#include "raster.hpp"
#include <cstring>

namespace bhd {
// 3DI control coordinates use forward, left, up. The mesh uses right, up,
// forward. Both positions and directions have 16 fractional bits.
struct Socket {
    std::string name;
    Vertex position, direction;
};
inline std::vector<Socket> sockets(const std::filesystem::path &root, const std::string &file) {
    Bytes b;
    for (auto archive : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
        try {
            b = member(root / archive, file);
            break;
        } catch (const std::runtime_error &) {
        }
    }
    if (b.size() < 236 || std::memcmp(b.data(), "GPM\2", 4))
        return {};
    auto word = [&](size_t offset) {
        int32_t n;
        std::memcpy(&n, b.data() + offset, 4);
        return n;
    };
    auto vector = [&](size_t p) {
        return Vertex{-double(word(p + 4)) / 65536., word(p + 8) / 65536., word(p) / 65536.};
    };
    size_t count = uint32_t(word(176));
    if (count > (b.size() - 236) / 48)
        throw std::runtime_error("Truncated vehicle controls");
    std::vector<Socket> result;
    for (size_t i = 0; i < count; ++i) {
        size_t p = 236 + 48 * i;
        std::string name;
        for (size_t j = p + 32; j < p + 40 && b[j]; ++j) {
            char c = char(b[j]);
            name += c >= 'A' && c <= 'Z' ? char(c + 32) : c;
        }
        result.push_back({name, vector(p), vector(p + 12)});
    }
    return result;
}

struct Carriage {
    int index = -1, ssn = 0;
    Vertex feet{}, mount{}, camera{}, handle{};
    double eyeHeight = 1.68, yaw = 0;
    std::string weapon;
    bool seated = false;
    bool pickup = false;
    double hipHeight = 0;
    bool active() const { return index >= 0; }
    bool armed() const { return active() && !weapon.empty(); }
    struct Door {
        Socket socket;
        Vertex grip;
        std::vector<int> occupants;
        double angle() const {
            return std::atan2(socket.direction.x, socket.direction.z) * 180 / 3.141592653589793;
        }
        void passenger(int id, Vertex local, double facing) {
            auto d = local - grip;
            if (std::hypot(d.x, d.z) < 1. && std::abs(d.y) <= 1.2 &&
                std::abs(std::remainder(facing - angle(), 360.)) <= 30)
                occupants.push_back(id);
        }
    };
    std::vector<Door> doors;
    size_t selected = 0;
    bool inReach = false;
    double passengerYaw = 0;
    bool hasMinigun() const { return active() && !doors.empty(); }
    void selectDoor() {
        inReach = false;
        double best = INFINITY;
        for (size_t i = 0; i < doors.size(); ++i) {
            const auto &door = doors[i];
            auto d = door.grip - feet;
            // BH10's starboard handle is 2.42 m from the passenger start.
            // Both are in range once empty. Prefer the one in view.
            if (!door.occupants.empty() || std::abs(d.y) > 1.2 || std::hypot(d.x, d.z) > 2.5)
                continue;
            double bearing = std::atan2(d.x, d.z) * 180 / 3.141592653589793;
            double turn = std::abs(std::remainder(bearing - passengerYaw, 360.));
            if (turn >= best)
                continue;
            best = turn;
            selected = i;
            handle = door.grip;
            mount = door.socket.position;
            yaw = door.angle();
            inReach = true;
        }
    }
    void passengerExit(int id) {
        bool freed = false;
        for (auto &door : doors) {
            auto &ids = door.occupants;
            auto end = std::remove(ids.begin(), ids.end(), id);
            freed |= end != ids.end();
            ids.erase(end, ids.end());
        }
        if (freed && !armed())
            selectDoor();
    }
    bool canUseMinigun(const Player &p) const {
        return hasMinigun() && inReach && p.alive && p.carrier == ssn;
    }
    bool toggleMinigun(Player &p, double heading) {
        if (!canUseMinigun(p))
            return false;
        if (armed()) {
            weapon.clear();
            selectDoor();
        } else {
            passengerYaw = std::remainder(p.heading - heading, 360.);
            weapon = "minigun";
        }
        p.usingGun = armed();
        p.heading = std::fmod(heading + (armed() ? yaw : passengerYaw) + 720., 360.);
        return true;
    }
    // Both the external mesh and UseGun marker are relative to the EWeP
    // socket's local forward axis, not the aircraft's travel direction.
    static Vertex gunPoint(const Socket &pt, Vertex v) {
        auto d = pt.direction;
        return pt.position + Vertex{v.x * d.z + v.z * d.x, v.y, v.z * d.z - v.x * d.x};
    }
    void externalMinigun(const Instance &obj, Raster &r, const std::vector<Triangle> &mesh) const {
        if (!hasMinigun())
            return;
        auto draw = [&](const Socket &socket) {
            auto point = [&](Vertex v) { return r.camera(obj.point(gunPoint(socket, v))); };
            for (const auto &tri : mesh)
                r.triangle(point(tri.a), point(tri.b), point(tri.c), tri);
        };
        for (size_t i = 0; i < doors.size(); ++i)
            if (!armed() || selected != i)
                draw(doors[i].socket);
    }
    static double deckSurface(const Instance &obj, Vertex local) {
        // Use the actual horizontal cabin deck beneath the BMS marker. Some
        // starts have their feet above the deck, others start just below it.
        double surface = -INFINITY;
        for (const auto &tri : *obj.mesh) {
            auto n = cross(tri.b - tri.a, tri.c - tri.a);
            if (n.y * n.y < .94 * dot(n, n))
                continue;
            double y = local.y + .32 - intersect(local + Vertex{0, .32, 0}, {0, -1, 0}, tri);
            surface = std::max(surface, y);
        }
        return surface;
    }
    static double deck(const Instance &obj, Vertex local) {
        double surface = deckSurface(obj, local);
        return std::isfinite(surface) ? surface : local.y;
    }

    // Campaign co-op starts can share the gunner's elevation. The seated
    // animation pivots at the hips, while simulation positions use the floor.
    void passenger(const Instance &obj, Vertex local, bool walking) {
        feet = local;
        if (walking) return;
        if (obj.type == 1276) {
            // The rear marker is over the sloped luggage cover. Move it
            // into the rear row, beside the central turret.
            if (local.y > 2.05) {
                if (std::abs(local.x) < .4) {
                    local.x = .65;
                    local.z = -.78;
                } else {
                    // Stock maps without co-op markers use a second rank
                    // behind the turret. Reserve both front seats for it.
                    local.x = std::clamp(local.x, -.69, .69);
                    local.z = std::clamp(local.z, .25, .62);
                }
                local.y = 1.;
            }
            hipHeight = .48;
        } else if (obj.type == 1269 || obj.type == 1272 || obj.type == 1287 ||
                   obj.type == 6284) {
            hipHeight = .61;
        } else {
            seated = true;
            return;
        }
        feet = local;
        feet.y = deck(obj, local);
        eyeHeight = hipHeight + .89;
    }

    void board(const std::filesystem::path &root, const Mission &m, const World &w, int object) {
        if (object < 0)
            return;
        auto it = std::find_if(w.objects.begin(), w.objects.end(),
                               [&](auto &obj) { return obj.object == object; });
        if (it == w.objects.end())
            return;
        const auto &carrier = m.objects.at(object);
        const auto &start = m.start;
        auto local = it->local(Vertex{start.x, start.y, start.z} - it->position);
        // Reject the wrong SSN or a distant replacement in a custom mission.
        if (std::hypot(local.x, local.z) > 6 || std::abs(local.y) > 5)
            return;
        std::string model;
        switch (carrier.type) {
        case 1272:
        case 1287:
            model = "fblkhawd";
            break;
        case 1269:
            model = "fblkhawk";
            break;
        case 1236:
            model = "fah6b";
            break;
        case 6284:
            model = "mh53";
            break;
        case 1288:
            model = "etek6";
            break;
        case 1276:
            model = "fhum50";
            break;
        case 6214:
            model = "rhib";
            break;
        case 1256:
            model = "eboat01";
            break;
        default:
            return;
        }
        auto points = sockets(root, model + ".3di");
        auto nearest = [&](const std::string &prefix) {
            const Socket *best = nullptr;
            double distance = INFINITY;
            for (const auto &pt : points) {
                if (pt.name.rfind(prefix, 0) != 0)
                    continue;
                double d = std::hypot(pt.position.x - local.x, pt.position.z - local.z);
                if (d < distance) {
                    best = &pt;
                    distance = d;
                }
            }
            return best;
        };
        feet = local;
        feet.y = deck(*it, local);
        if (model == "fah6b") {
            if (auto pt = nearest("s")) {
                feet = pt->position;
                seated = true;
                // Seat sockets are already at hip height. Look past the
                // shoulder along the outside bench, clear of the rotor.
                eyeHeight = .59;
            }
        } else if (nearest("ewep") &&
                   (start.stance == 2 ||
                    (start.stance == 0 && (model == "fblkhawd" || model == "fblkhawk")))) {
            const auto &point = *nearest("ewep");
            mount = point.position;
            yaw = std::atan2(point.direction.x, point.direction.z) * 180 / 3.141592653589793;
            weapon = model == "fhum50" ? "h50cal" : model == "rhib" ? "ug50cal" : "minigun";
            auto controls = sockets(root, weapon + ".3di");
            auto cam = std::find_if(controls.begin(), controls.end(),
                                    [](const auto &c) { return c.name == "camera"; });
            if (cam == controls.end())
                throw std::runtime_error("Missing gun camera");
            camera = cam->position;
            if (weapon == "minigun") {
                auto use = std::find_if(controls.begin(), controls.end(),
                                        [](const auto &c) { return c.name == "usegun"; });
                if (use == controls.end())
                    throw std::runtime_error("Missing minigun use point");
                passengerYaw = std::remainder(start.heading - carrier.heading, 360.);
                for (const auto &pt : points)
                    if (pt.name.rfind("ewep", 0) == 0)
                        doors.push_back({pt, gunPoint(pt, use->position), {}});
                for (size_t i = m.actorStart; i < m.objects.size(); ++i) {
                    const auto &unit = m.objects[i];
                    if (!unit.alive || initialCarrier(m, unit) != carrier.id)
                        continue;
                    auto at = it->local(Vertex{unit.x, unit.y, unit.z} - it->position);
                    for (auto &door : doors)
                        door.passenger(unit.id, at, unit.heading - carrier.heading);
                }
                selectDoor();
                if (start.stance != 2 || !inReach)
                    weapon.clear();
            }
        }
        if (!seated && weapon.empty()) {
            // River Raid marks the player crouched, but the retail camera
            // looks over the pilot seat back at standing eye height.
            bool riverCabin = m.code == "BH03" && carrier.id == 87 && model == "fblkhawd";
            if (start.stance == 1 && !riverCabin)
                eyeHeight = 1.1;
            double clearance = INFINITY;
            for (const auto &tri : *it->mesh)
                clearance =
                    std::min(clearance, intersect(feet + Vertex{0, .04, 0}, {0, 1, 0}, tri) + .04);
            if (clearance > .8)
                eyeHeight = std::min(eyeHeight, clearance - .18);
        }
        index = int(it - w.objects.begin());
        ssn = carrier.id;
    }
    Vertex eye(const Instance &obj, const Player &p) const {
        if (seated)
            return obj.point(feet + Vertex{-std::copysign(.21, feet.x), eyeHeight, -.28});
        if (!armed())
            return obj.point(feet + Vertex{0, eyeHeight, 0});
        double a = p.heading * .017453292519943295;
        return obj.point(mount) + Vertex{camera.x * std::cos(a) + camera.z * std::sin(a),
                                         camera.z * std::cos(a) - camera.x * std::sin(a), camera.y};
    }
};
} // namespace bhd
