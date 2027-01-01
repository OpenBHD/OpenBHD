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

// Probe the visible body at several heights. A clear line above a crouched
// soldier or through a gap in cover does not mean the shot will hit.
inline bool exposedBody(const World &world, size_t index, Vertex eye, Vertex &aim, double feet,
                        bool highAim = false) {
    for (const auto &obj : world.objects) {
        if (!obj.visible || size_t(obj.object) != index)
            continue;
        auto origin = obj.local(eye - obj.position);
        constexpr double center[] = {1.23, 1.5, .98, .74, .4, .23};
        constexpr double upper[] = {1.55, 1.45, 1.23, .98, .74, .4, .23};
        const auto count = highAim ? std::size(upper) : std::size(center);
        for (size_t i = 0; i < count; ++i) {
            double height = highAim ? upper[i] : center[i];
            aim.z = feet + height;
            auto delta = aim - eye;
            if (dot(delta, delta) < .0001)
                continue;
            auto ray = unitNormal(delta);
            auto local = obj.local(ray);
            double hit = 400;
            for (const auto &tri : *obj.mesh)
                hit = std::min(hit, intersect(origin, local, tri));
            if (hit < 400 && clearShot(world, index, eye, ray, hit))
                return true;
        }
        break;
    }
    return false;
}

// Choose aim and movement together for the next 100 ms of gameplay.
inline Control combatFrame(const Session &session, size_t actors, double heading, bool run,
                           bool checkBody = false, double range = 160.,
                           const Terrain *terrain = nullptr, bool highAim = false,
                           const std::vector<Vertex> *previous = nullptr) {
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
        if (dist < (checkBody ? range : 90))
            candidates.emplace_back(dist - (f.type == 1698 ? 30 : 0), i);
    }
    std::sort(candidates.begin(), candidates.end());
    for (auto candidate : candidates) {
        size_t i = candidate.second;
        auto &f = objects[i];
        Vertex eye{p.x, p.y, p.z + 1.68}, at{f.x, f.y, f.z + 1.25};
        if (checkBody && !exposedBody(*s.world(), i, eye, at, f.z, highAim))
            continue;
        // The simulation moves the target before it resolves the shot.
        // Use one frame of observed motion and ignore teleports.
        if (previous && previous->size() == objects.size()) {
            auto step = Vertex{f.x, f.y, f.z} - (*previous)[i];
            if (dot(step, step) < 1.)
                at = at + step;
        }
        auto ray = at - eye;
        double length = std::sqrt(dot(ray, ray));
        // At the foot of a building the closest rooftop target can be
        // above the rifle's 45 degree elevation limit.
        if (highAim && std::abs(ray.z) > std::hypot(ray.x, ray.y))
            continue;
        if (length < .01)
            continue;
        ray = ray * (1. / length);
        if (terrain) {
            bool blocked = false;
            for (double h = .1; h < length; h += .2) {
                auto point = eye + ray * h;
                if (point.z <= terrain->surface(point.x, point.y)) {
                    blocked = true;
                    break;
                }
            }
            if (blocked)
                continue;
        }
        if (!checkBody && !clearShot(*s.world(), i, eye, ray, length))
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
