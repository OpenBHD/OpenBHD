#pragma once
#include "raster.hpp"
#include "session.hpp"
#include <algorithm>

namespace bhd::qa {
inline bool clearShot(const World &world, size_t target, Vertex eye, Vertex ray, double range) {
    for (const auto &obj : world.objects) {
        if (!obj.visible || size_t(obj.object) == target || obj.type == 2304 ||
            (obj.type >= 2085 && obj.type <= 2100))
            continue;
        auto offset = eye - obj.position;
        auto closest = offset + ray * std::clamp(-dot(offset, ray), 0., range);
        if (dot(closest, closest) > obj.radius * obj.radius)
            continue;
        auto origin = obj.local(offset), dir = obj.local(ray);
        for (auto &tri : *obj.mesh)
            if (intersect(origin, dir, tri) < range)
                return false;
    }
    return true;
}

// Choose aim and movement together for the next 100 ms of gameplay.
inline Control combatFrame(const Session &session, size_t actors, double heading, bool run) {
    const auto &s = session.scene;
    const auto &p = session.player;
    const auto &rifle = session.rifle;
    constexpr double degrees = 57.2957795;
    Control c{};
    c.action = Action::Frame;
    c.heading = heading;
    c.dt = .1;
    // Each frame has one heading for both movement and aiming. Choose
    // the nearest WASD direction to keep moving along the escort route.
    c.forward = run;
    std::vector<std::pair<double, size_t>> candidates;
    auto &objects = s.positions();
    for (size_t i = actors; i < objects.size(); ++i) {
        auto &f = objects[i];
        if (f.team != 2 || !s.missionEvents().life.alive(f.id))
            continue;
        double dist = std::hypot(f.x - p.x, f.y - p.y);
        if (dist < 90)
            candidates.emplace_back(dist - (f.type == 1698 ? 30 : 0), i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (auto candidate : candidates) {
        size_t i = candidate.second;
        auto &f = objects[i];
        Vertex eye{p.x, p.y, p.z + 1.68}, at{f.x, f.y, f.z + 1.25};
        auto ray = at - eye;
        double length = std::sqrt(dot(ray, ray));
        if (length < .01)
            continue;
        ray = ray * (1. / length);
        if (!clearShot(*s.world(), i, eye, ray, length))
            continue;
        double yaw = std::atan2(ray.x, ray.y) * degrees;
        if (run) {
            double relative = (c.heading - yaw) / degrees;
            c.forward = int(std::lround(std::cos(relative)));
            c.right = int(std::lround(std::sin(relative)));
        }
        // A shot resolves after this tick's movement. Estimate the new
        // eye using the normal movement code on a local copy.
        for (int n = 0; run && n < 2; ++n) {
            auto predicted = p;
            predicted.heading = yaw;
            predicted.step(.1, c.forward, c.right, 0);
            ray = unitNormal(at - Vertex{predicted.x, predicted.y, predicted.z + 1.68});
            yaw = std::atan2(ray.x, ray.y) * degrees;
        }
        c.held = c.sight = true;
        c.heading = yaw;
        c.pitch = std::clamp(std::asin(ray.z) * degrees - rifle.kick * std::exp(-.8), -45., 45.);
        break;
    }
    return c;
}
} // namespace bhd::qa
