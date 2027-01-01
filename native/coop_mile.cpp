#include "areas.hpp"
#include "coop_last_stand.hpp"
#include "coop_radio.hpp"
#include "coop.hpp"
#include "replay_combat.hpp"
#include <iostream>
#include <thread>

using namespace bhd;
using namespace bhd::coop;

// Port the road and sight decisions from qa::Mile (mile_replay.hpp) to
// network input. The controller can only look, move, shoot and reload.
class Escort {
    std::array<const Object *, 32> road{};
    size_t next = 0, actors;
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

        auto frame = qa::combatFrame(session, actors, c.heading, run);
        c.heading = frame.heading;
        c.pitch = frame.pitch;
        c.f = frame.forward;
        c.s = frame.right;
        c.held = frame.held;
        c.sight = frame.sight;
        if (!rifle.magazine || (!c.held && rifle.magazine < 12))
            game.actions |= 1u << int(Action::Reload);
        return c;
    }
    size_t marker() const { return next; }
};

int main(int argc, char **argv) try {
    if ((argc != 5 && argc != 6) || (std::string(argv[2]) != "host" && std::string(argv[2]) != "join")) return 2;
    bool host = std::string(argv[2]) == "host";
    std::filesystem::path root = argv[1];
    using Paths = std::vector<std::filesystem::path>;
    std::string code = argc == 6 ? argv[5] : "BH19";
    bool last = code == "BH18";
    bool radio = code == "BH08";
    bool mile = code == "BH19";
    require(last || radio || mile, "Unsupported route");
    Match game(root, host, host ? Paths{code, argv[3], argv[4]} : Paths{"127.0.0.1", argv[4]}, true);
    std::cout << "loading " << game.local << std::endl;
    require(game.map.code == code, "Unexpected host mission");
    auto terrain = loadTerrain(root, game.map);
    game.begin(root, terrain);
    const auto &scene = game.players[game.local].scene;
    const auto &ev = scene.missionEvents();
    std::optional<Escort> escort;
    if (mile) escort.emplace(game.map, scene);
    qa::LastStandPeer stand;
    qa::RadioPeer station;
    auto marker = [&] {
        if (radio) return station.marker();
        return last ? stand.marker() : escort->marker();
    };
    using Result = EventRuntime::Result;
    auto &me = game.players[game.local];
    bool live = true;
    auto running = [&] {
        return ev.result == Result::Running ||
               (last && ev.result == Result::BlueWin && !ev.completed[4]);
    };
    int shots = 0;
    auto roof = std::find_if(game.map.areas.begin(), game.map.areas.end(),
                             [](const auto &area) { return area[0] == 26; });
    require(!radio || roof != game.map.areas.end(), "Missing rooftop area");
    bool reachedRoof = false;
    while (game.tick <= (mile ? 4500 : 3200) && running() && live) {
        bool wasAlive = me.player.alive;
        Input c = radio ? station.controls(game) : last ? stand.controls(game) : escort->controls(game);
        double dt = .1;
        bool fired = false;
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (!game.update(terrain, dt, c, fired)) {
            require(std::chrono::steady_clock::now() < limit, "Co-op synchronization timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::microseconds(150));
        }
        shots += fired;
        if (radio && contains(*roof, me.player)) reachedRoof = true;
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
            std::cout << "tick " << game.tick << " marker " << marker() << " position "
                      << me.player.x << " " << me.player.y << " health " << me.player.health
                      << " ammo " << me.rifle.ammoText() << " events " << ev.fired << std::endl;
    }
    bool passed = ev.result == Result::BlueWin;
    if (mile) {
        passed &= !ev.triggered.at(34);
        for (int i : {3, 4, 7, 8, 35, 42, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 57})
            passed &= ev.triggered.at(i);
    } else {
        passed &= shots > 0 && marker() > 2;
        passed &= radio ? qa::radio::complete(scene) : qa::last_stand::complete(scene);
        if (radio) passed &= me.player.alive && reachedRoof;
        int id = radio ? 30 : 8;
        auto &areas = game.map.areas;
        auto pickup = std::find_if(areas.begin(), areas.end(), [id](const auto &a) { return a[0] == id; });
        require(pickup != areas.end(), "Missing pickup zone");
        passed &= !me.player.alive || contains(*pickup, me.player);
    }
    if (!passed)
        std::cout << "Player " << game.local + 1 << " marker " << marker()
                  << " firing frames " << shots << std::endl;
    std::cout << code << " " << game.count << " players " << game.tick << " ticks "
              << (ev.result == Result::BlueWin ? "victory" : ev.result == Result::RedWin
                        ? "defeat" : !live ? "team lost" : "timeout") << " objectives";
    for (int i = 0; i < (mile ? 3 : 5); ++i) {
        passed &= ev.completed[i] && !ev.failed[i];
        std::cout << ' ' << (ev.completed[i] ? "done" : ev.failed[i] ? "failed" : "open");
    }
    if (radio) {
        std::cout << " generator " << scene.health(1) << " mast " << scene.health(618);
    } else if (last) {
        std::cout << " mortars " << scene.health(3157) << ' ' << scene.health(3161);
    } else {
        std::cout << " vehicles";
        for (int id : {171, 156, 158, 159, 170}) {
            passed &= scene.health(id) > 0;
            std::cout << ' ' << id << '=' << scene.health(id);
        }
    }
    std::cout << " players";
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &s = game.players[i];
        std::cout << ' ' << s.player.health << ',' << s.rifle.ammoText() << ',' << s.player.x << ',' << s.player.y;
    }
    std::cout << " events";
    for (size_t i = 0; i < ev.triggered.size(); ++i)
        if (ev.triggered[i]) std::cout << ' ' << i;
    std::cout << std::endl;
    return passed ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
