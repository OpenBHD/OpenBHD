#pragma once
#include "gameplay.hpp"
#include "raster.hpp"
#include "scene.hpp"
#include <algorithm>

namespace bhd::qa {
// Test controller only. Reads the road markers and prioritizes visible RPG
// soldiers. Movement, ballistics, ammo and damage go through the live scene.
class Mile {
    std::array<const Object *, 32> road{};
    size_t next = 0, actors;
    static bool clear(const World &world, size_t target, Vertex eye, Vertex ray, double range) {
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

  public:
    int rounds = 0;
    double pitch = 0;
    Mile(const Mission &m, const Scene &s) : actors(m.actorStart) {
        for (auto &o : s.positions())
            if (o.type == 6005 && o.route == 1 && size_t(o.waypoint) < road.size())
                road[o.waypoint] = &o;
        for (auto o : road)
            if (!o)
                throw std::runtime_error("Missing BH19 road marker");
    }
    void step(int tick, Scene &s, const Terrain &t, Player &p, Rifle &rifle) {
        constexpr double degrees = 57.2957795;
        bool run = next < road.size();
        if (run) {
            auto &g = *road[next];
            double dx = g.x - p.x, dy = g.y - p.y;
            // Stay to one side of the vehicles and regroup at the first turn south.
            if (next < 3)
                dy -= 3;
            else if (next < 13)
                dx -= 3;
            else if (next <= 15)
                // Give the first pair of passes time to finish before
                // entering the volume that redirects the aircraft.
                run = next != 13 || (tick >= 1300 && (p.y >= 1669 || tick >= 2050));
            else if (next <= 17)
                dx += 3;
            else if (next <= 21)
                dy -= 3;
            else if (next <= 26)
                dx += 3;
            else if (next <= 29)
                dy += 3;
            else
                dx += 3;
            p.heading = std::atan2(dx, dy) * degrees;
            if (std::hypot(dx, dy) < 1.2)
                ++next;
        }
        s.move(p, t, .1, run, 0, 0);
        if (!p.alive || s.missionEvents().result != EventRuntime::Result::Running)
            return;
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
        rifle.held = false;
        pitch = 0;
        for (auto candidate : candidates) {
            size_t i = candidate.second;
            auto &f = objects[i];
            Vertex eye{p.x, p.y, p.z + 1.68}, at{f.x, f.y, f.z + 1.25};
            auto ray = at - eye;
            double length = std::sqrt(dot(ray, ray));
            if (length < .01)
                continue;
            ray = ray * (1. / length);
            if (!clear(*s.world(), i, eye, ray, length))
                continue;
            rifle.held = rifle.sight = true;
            p.heading = std::atan2(ray.x, ray.y) * degrees;
            pitch = std::asin(ray.z) * degrees;
            break;
        }
        if (!rifle.magazine || (!rifle.held && rifle.magazine < 12))
            rifle.startReload();
        rifle.tick(.1, pitch - rifle.kick * std::exp(-.8), [&](double angle) {
            ++rounds;
            return s.fire(t, p, angle);
        });
    }
};
} // namespace bhd::qa
