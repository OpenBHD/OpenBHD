#include "coop.hpp"
#include "raster.hpp"
#include <iostream>
#include <thread>

using namespace bhd;
using namespace bhd::coop;

// Port the road and sight decisions from qa::Mile (mile_replay.hpp) to
// network input. The controller can only look, move, shoot and reload.
class Escort {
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
    Escort(const Mission &m, const Scene &s) : actors(m.actorStart) {
        for (auto &o : s.positions())
            if (o.type == 6005 && o.route == 1 && size_t(o.waypoint) < road.size())
                road[o.waypoint] = &o;
        for (auto o : road)
            if (!o)
                throw std::runtime_error("Missing BH19 road marker");
    }
    Input controls(Match &game) {
        const int tick = int(game.tick);
        const auto &session = game.players[game.local];
        const auto &s = session.scene;
        const auto &p = session.player;
        const auto &rifle = session.rifle;
        Input c;
        if (session.ended()) return c;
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
            else if (next <= 15) {
                // Keep the solo regroup timing for the lead player. Follow
                // at 1.5 second intervals to avoid bunching at the turn.
                int departure = 2050 + 15 * int(game.local);
                run = next != 13 || (tick >= 1300 && (p.y >= 1669 || tick >= departure));
            } else if (next <= 17)
                dx += 3;
            else if (next <= 21)
                dy -= 3;
            else if (next <= 26)
                dx += 3;
            else if (next <= 29)
                dy += 3;
            else
                dx += 3;
            c.heading = std::atan2(dx, dy) * degrees;
            if (std::hypot(dx, dy) < 1.2)
                ++next;
        }

        // LAN input has one heading for both movement and aiming. Choose
        // the nearest WASD direction to keep moving along the escort route.
        c.f = run;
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
            if (!clear(*s.world(), i, eye, ray, length))
                continue;
            double yaw = std::atan2(ray.x, ray.y) * degrees;
            if (run) {
                double relative = (c.heading - yaw) / degrees;
                c.f = int(std::lround(std::cos(relative)));
                c.s = int(std::lround(std::sin(relative)));
            }
            // A shot resolves after this tick's movement. Estimate the new
            // eye using the normal movement code on a local copy.
            for (int n = 0; run && n < 2; ++n) {
                auto predicted = p;
                predicted.heading = yaw;
                predicted.step(.1, c.f, c.s, 0);
                ray = unitNormal(at - Vertex{predicted.x, predicted.y, predicted.z + 1.68});
                yaw = std::atan2(ray.x, ray.y) * degrees;
            }
            c.held = c.sight = true;
            c.heading = yaw;
            c.pitch = std::clamp(std::asin(ray.z) * degrees - rifle.kick * std::exp(-.8), -45., 45.);
            break;
        }
        if (!rifle.magazine || (!c.held && rifle.magazine < 12))
            game.actions |= 1u << int(Action::Reload);
        return c;
    }
    size_t marker() const { return next; }
};

int main(int argc, char **argv) try {
    if (argc != 5 || (std::string(argv[2]) != "host" && std::string(argv[2]) != "join")) return 2;
    bool host = std::string(argv[2]) == "host";
    std::filesystem::path root = argv[1];
    using Paths = std::vector<std::filesystem::path>;
    Match game(root, host, host ? Paths{"BH19", argv[3], argv[4]} : Paths{"127.0.0.1", argv[4]}, true);
    std::cout << "loading " << game.local << std::endl;
    auto terrain = loadTerrain(root, game.map);
    game.begin(root, terrain);
    const auto &scene = game.players[game.local].scene;
    const auto &ev = scene.missionEvents();
    Escort controller(game.map, scene);
    using Result = EventRuntime::Result;
    auto &me = game.players[game.local];
    bool live = true;
    while (game.tick <= 4500 && ev.result == Result::Running && live) {
        bool wasAlive = me.player.alive;
        Input c = controller.controls(game);
        double dt = .1;
        bool fired = false;
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (!game.update(terrain, dt, c, fired)) {
            require(std::chrono::steady_clock::now() < limit, "BH19 synchronization timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::microseconds(150));
        }
        if (wasAlive && !me.player.alive) {
            std::cout << "Player " << game.local + 1 << " died on tick " << game.tick;
            for (const auto &o : scene.shots())
                if (o.type == -1)
                    std::cout << " blast distance "
                              << std::hypot(o.x - me.player.x, o.y - me.player.y, o.z - me.player.z);
            std::cout << std::endl;
        }
        live = false;
        for (unsigned i = 0; i < game.count; ++i) live |= game.players[i].player.alive;
        if (game.tick % 300 == 0)
            std::cout << "tick " << game.tick << " road " << controller.marker() << " position "
                      << me.player.x << " " << me.player.y << " health " << me.player.health
                      << " ammo " << me.rifle.ammoText() << " events " << ev.fired << std::endl;
    }
    bool passed = ev.result == Result::BlueWin && !ev.triggered.at(34);
    std::cout << "BH19 " << game.count << " players " << game.tick << " ticks "
              << (ev.result == Result::BlueWin ? "victory" : ev.result == Result::RedWin
                        ? "defeat" : !live ? "team lost" : "timeout") << " objectives";
    for (int i = 0; i < 3; ++i) {
        passed &= ev.completed[i] && !ev.failed[i];
        std::cout << ' ' << (ev.completed[i] ? "done" : ev.failed[i] ? "failed" : "open");
    }
    std::cout << " vehicles";
    for (int id : {171, 156, 158, 159, 170}) {
        passed &= scene.health(id) > 0;
        std::cout << ' ' << id << '=' << scene.health(id);
    }
    std::cout << " players";
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &s = game.players[i];
        std::cout << ' ' << s.player.health << ',' << s.rifle.ammoText();
    }
    std::cout << " events";
    for (size_t i = 0; i < ev.triggered.size(); ++i)
        if (ev.triggered[i]) std::cout << ' ' << i;
    std::cout << std::endl;
    for (int i : {3, 4, 7, 8, 35, 42, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 57})
        passed &= ev.triggered.at(i);
    return passed ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
