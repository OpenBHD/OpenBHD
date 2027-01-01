#include "coop.hpp"
#include "harbor_route.hpp"
#include "replay_combat.hpp"
#include <iostream>
#include <thread>

using namespace bhd;
using namespace bhd::coop;
using namespace bhd::qa::harbor;

namespace {
// Follow the solo course, regroup at the starboard rail before boarding
// and take a wider turn around the rock on the extraction ridge.
class Harbor {
    std::vector<Step> course{std::begin(route), std::end(route)};
    size_t leg = 0;
    int frames = 0;
    bool jump = false;

  public:
    Harbor() { course.insert(course.begin() + 131, Step{-1056, -237}); }

    Input controls(Match &game) {
        Input c;
        auto &s = game.players[game.local];
        const auto &p = s.player;
        auto action = [&](Action a) { game.actions |= 1u << int(a); };
        if (game.tick < 1050) {
            if (game.tick == 660)
                action(Action::Board);
            c.heading = 36;
            c.f = game.tick >= 660 && game.tick < 697;
            return c;
        }
        if (jump)
            action(Action::Jump);
        while (leg < course.size()) {
            auto [x, y, kind] = course[leg];
            if (kind == Exit) {
                require(p.carrier == 67, "Missed the harbor pickup");
                action(Action::Board);
                ++leg;
                frames = 0;
                continue;
            }
            if (kind == Plant || kind == Detonate) {
                if (!game.local) {
                    action(kind == Plant ? Action::Charge : Action::Detonator);
                    action(Action::Use);
                }
                c.heading = y;
                c.pitch = -8;
                ++leg;
                frames = 0;
                return c;
            }
            bool run = kind == Walk;
            if (run ? p.carrier || std::hypot(x - p.x, y - p.y) <= .8 : frames >= y) {
                ++leg;
                frames = 0;
                continue;
            }
            if (leg == 42 && game.tick < 3220) {
                c.heading = 270;
                return c;
            }
            double yaw = std::atan2(x - p.x, y - p.y) * 57.2957795;
            double range = p.y > -315 ? 70. : (leg >= 28 && leg < 54 ? 58. : 160.);
            auto aim = qa::combatFrame(s, game.map.actorStart, yaw, run, true, range);
            c.f = aim.forward;
            c.s = aim.right;
            c.held = aim.held;
            c.sight = aim.sight;
            c.heading = aim.heading;
            c.pitch = aim.held ? aim.pitch : 0;
            if (leg < 3 || leg >= 138) {
                c = {};
                c.f = 1;
                c.heading = yaw;
            }
            if (leg >= 63 && game.tick % 2)
                c.held = false;
            if (!s.rifle.magazine || (!c.held && s.rifle.magazine < 10))
                action(Action::Reload);
            if (!frames && leg && (course[leg - 1].leg == Plant || course[leg - 1].leg == Detonate))
                action(Action::Primary);
            ++frames;
            return c;
        }
        return c;
    }
    void moved(const Player &p, const Player &before) {
        jump = leg >= 115 && std::hypot(p.x - before.x, p.y - before.y) < .035;
    }
};
} // namespace

int main(int argc, char **argv) try {
    if ((argc != 5 && (argc != 6 || std::string(argv[5]) != "TS01")) ||
        (std::string(argv[2]) != "host" && std::string(argv[2]) != "join"))
        return 2;
    bool host = std::string(argv[2]) == "host";
    std::filesystem::path root = argv[1];
    require(std::filesystem::exists(root / "CampaignCoop/LAN/ccts01.bms"), "Install Campaign Co-op");
    using Paths = std::vector<std::filesystem::path>;
    Match game(root, host, host ? Paths{"TS01", argv[3], argv[4]} : Paths{"127.0.0.1", argv[4]}, true);
    std::cout << "loading " << game.local << std::endl;
    auto terrain = loadTerrain(root, game.map);
    game.begin(root, terrain);
    auto &me = game.players[game.local];
    auto &events = me.scene.missionEvents();
    Harbor controller;
    unsigned passage = 0;
    for (unsigned i = 0; i < game.count; ++i)
        require(game.players[i].player.carrier == 69, "Missing insertion passenger");
    while (game.tick < 8000 && events.result == EventRuntime::Result::Running) {
        auto before = me.player;
        auto input = controller.controls(game);
        bool fired = false;
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        double dt = .1;
        while (!game.update(terrain, dt, input, fired)) {
            require(std::chrono::steady_clock::now() < limit, "TS01 synchronization timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::microseconds(150));
        }
        controller.moved(me.player, before);
        bool aboard = true;
        for (unsigned i = 0; i < game.count; ++i) {
            auto &p = game.players[i].player;
            require(p.alive, "Lost a human player");
            if (game.tick == 697)
                require(!p.carrier, "Insertion dismount failed");
            aboard &= p.carrier == 67;
        }
        if (!aboard)
            continue;
        ++passage;
        for (unsigned i = 0; i < game.count; ++i) {
            const auto &a = game.players[i].player;
            for (unsigned j = 0; j < i; ++j) {
                const auto &b = game.players[j].player;
                require(std::hypot(a.x - b.x, a.y - b.y) > .65, "Overlapping boat passengers");
            }
        }
    }
    require(passage >= 300, "Incomplete shared boat passage");
    require(events.result == EventRuntime::Result::BlueWin, "TS01 did not end in victory");
    for (int i = 0; i < 6; ++i)
        require(events.completed[i] && !events.failed[i], "Missing TS01 objective");
    for (int id : {4, 10, 11, 12, 15, 26, 27, 46})
        require(events.triggered.at(id), "Missing TS01 event");
    require(!events.triggered.at(61) && !me.scene.health(65) && !me.scene.health(66),
            "Invalid demolition outcome");
    std::cout << "TS01 " << game.count << " players " << game.tick << " ticks, 6 objectives, "
              << passage << " ticks aboard, squad";
    for (int id : {32, 33, 34})
        std::cout << ' ' << events.life.alive(id);
    std::cout << ", players";
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &s = game.players[i];
        const auto &p = s.player;
        require(!p.carrier && std::hypot(p.x + 1096.55, p.y + 227.5) < 18., "Player outside pickup vicinity");
        std::cout << ' ' << p.health << ',' << s.rifle.ammoText() << ',' << std::lround(p.x * 100)
                  << ',' << std::lround(p.y * 100);
    }
    std::cout << ", events";
    for (size_t i = 0; i < events.triggered.size(); ++i)
        if (events.triggered[i])
            std::cout << ' ' << i;
    std::cout << std::endl;
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
