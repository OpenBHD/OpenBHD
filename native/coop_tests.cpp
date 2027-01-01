#include "coop.hpp"
#include "coop_arrest.hpp"
#include "coop_alley.hpp"
#include "coop_valiant.hpp"
#include "coop_kharq.hpp"
#include <iostream>
#include <thread>

using namespace bhd;
using namespace bhd::coop;

static void areaChecks() {
    Mission m;
    m.areas.push_back({5, -65536, 65536, -65536, 65536, 0, 0, 0});
    m.events = {{{{0, 1, 10, 1, 5, -1, -1, 0}}, {{0, 35, 0, 1, 1, -1, -1, 0}}}};
    m.script = "if area 5 then\nset seatbelt 1\nendif\n";
    for (bool alive : {false, true}) {
        Player host(m.start), guest(m.start);
        host.x = 10;
        guest.alive = alive;
        EventRuntime events(m);
        events.members = {&host, &guest};
        events.step(.01, host);
        WacRuntime wac(m);
        wac.step(.01, host, events);
        require(events.latched(0) == alive && (wac.seatbelt == 1) == alive,
                "BMS or WAC did not respect guest area membership");
    }
}

// Deliberately edit both peers' local fixtures at identical host ticks.
// No network message can request forced damage or move a casualty.
static void casualtyTest(Match &game, const Terrain &terrain, bool enabled) {
    require(game.count == 2 && game.revive == enabled, "Lobby revive rule mismatch");
    auto &host = game.players[0];
    auto &guest = game.players[1];
    auto kill = [](Session &s) {
        s.player.health = 0;
        s.player.alive = false;
        s.rifle.held = s.rifle.pressed = true;
    };
    auto next = [&](bool help) {
        Input c;
        c.help = help;
        double dt = 1. / 30.;
        bool fired = false;
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!game.update(terrain, dt, c, fired)) {
            require(std::chrono::steady_clock::now() < limit, "Revive fixture timed out");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require(!fired, "Unexpected shot after revive");
        host.scene.participant(game.camera());
    };
    for (int i = 0; i < 12; ++i) next(false);
    kill(guest);
    auto original = guest.player.x;
    guest.player.x += 10;
    next(true);
    require(!game.aid[0].target && game.camera() == 0, "Distant revive or wrong spectator");
    guest.player.x = original;
    guest.player.carrier = 99;
    next(true);
    require(!game.aid[0].target, "Vehicle revive");
    guest.player.carrier = 0;
    for (int i = 0; i < 30; ++i) next(true);
    require(game.aid[0].target == (enabled ? 2u : 0u) && !guest.player.alive,
            "Nearby casualty not identified correctly");
    std::vector<uint32_t> pixels(320 * 240);
    host.scene.draw(terrain, host.player, 0., 1., 320, 240, pixels.data());
    next(false);
    require(!game.aid[0].time, "Release must cancel aid");
    for (int i = 0; i < 89; ++i) next(true);
    require(!guest.player.alive && game.camera() == 0, "Revived too soon");
    next(true);
    if (enabled) {
        require(guest.player.alive && guest.player.health == 40 && game.camera() == game.local &&
                    !guest.rifle.held && !guest.rifle.pressed, "Guest recovery failed");
        kill(host);
        next(true);
        require(game.camera() == 1 && game.aid[1].target == 1, "Host spectator failed");
        for (int i = 0; i < 89; ++i) next(true);
        require(host.player.alive && host.player.health == 40 && game.camera() == game.local,
                "Guest could not revive the host");
    } else
        require(!guest.player.alive && !game.aid[0].target && game.camera() == 0,
                "Revives must be opt-in");
    std::cout << "casualty " << enabled << " " << host.player.health << " "
              << guest.player.health << std::endl;
}

// Exercise actual movement, weapon cooldown, world collision, player damage
// and round termination on every peer. No forced damage or teleports.
static void duel(Match &game, const Terrain &terrain) {
    bool fired = false;
    auto until = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (!game.arena.finished) {
        require(std::chrono::steady_clock::now() < until, "Deathmatch timed out");
        Input c;
        auto &p = game.players[game.local].player;
        c.heading = p.heading;
        if (!game.local && game.tick > 6) {
            auto &target = game.players[1].player;
            double dx = target.x - p.x, dy = target.y - p.y;
            c.heading = std::atan2(dx, dy) * 57.295779513;
            c.pitch = std::atan2(target.z - p.z - .55, std::hypot(dx, dy)) * 57.295779513;
            c.held = target.alive;
        }
        if (!game.update(terrain, .025, c, fired))
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    auto &a = game.arena;
    require(a.winner == 1 && a.frags[0] == int(a.fragLimit) &&
            a.deaths[1] == int(a.fragLimit) && !game.players[1].player.alive,
            "Deathmatch score disagreed");
    std::cout << "arena " << a.mode << " " << game.count << " " << a.winner << " "
              << a.frags[0] << " " << a.deaths[1] << std::endl;
}

// Reproduce BH18's final timers on an isolated range fixture. The win
// comes at one second and objective five is due at four seconds.
static void closingTest(Match &game, const Terrain &terrain) {
    const auto &session = game.players[game.local];
    const auto &events = session.scene.missionEvents();
    const auto start = session.player;
    const int rounds = session.rifle.magazine;
    // The first batch runs at retail ticks 80 and 272. At 10 Hz the
    // first frames at or after those boundaries are frames 13 and 44.
    const unsigned victory = game.map.batchedStartup ? 13 : 10;
    const unsigned credit = game.map.batchedStartup ? 44 : 40;
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (game.tick < 50) {
        Input input;
        if (game.tick >= victory) {
            input.held = true;
            input.f = 1;
            input.heading = 75;
        }
        bool fired = false;
        double dt = .1;
        while (!game.update(terrain, dt, input, fired)) {
            require(std::chrono::steady_clock::now() < limit, "Closing frame timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        require((events.result == EventRuntime::Result::BlueWin) == (game.tick >= victory),
                "Unexpected victory time");
        require(events.completed[4] == (game.tick >= credit), "Incorrect final objective time");
        require(events.fired == size_t(game.tick >= victory) + size_t(game.tick >= credit),
                "Unexpected closing event count");
        require(!fired && session.rifle.magazine == rounds && session.player.x == start.x &&
                    session.player.y == start.y, "Gameplay continued during debrief");
    }
    std::cout << "closing " << game.count << " " << game.tick << " " << events.fired << std::endl;
}

// Start the TS04 flight on each peer. The wire test compares the
// acquisition, destruction and credit ticks across independent processes.
static void ambushTest(Match &game, const Terrain &terrain) {
    const auto &scene = game.players[game.local].scene;
    const auto &events = scene.missionEvents();
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    unsigned ordered = 0, down = 0;
    while (game.tick < 700 && !events.completed[1]) {
        bool fired = false;
        double dt = .1;
        while (!game.update(terrain, dt, Input{}, fired)) {
            require(std::chrono::steady_clock::now() < limit, "Ambush frame timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!ordered && events.triggered[0])
            ordered = game.tick;
        if (!down && !scene.health(1449))
            down = game.tick;
    }
    require(ordered && down > ordered && events.triggered[43] && events.completed[1] &&
            game.tick >= down + 39, "Missing or premature ambush credit");
    std::cout << "ambush " << game.count << " " << ordered << " " << down << " "
              << game.tick << std::endl;
}

// Exercise the unmodified insertion. Everyone asks to leave on the
// same frame, both during the approach and after touchdown.
static void landingTest(Match &game, const Terrain &terrain) {
    const auto &events = game.players[game.local].scene.missionEvents();
    std::array<unsigned, 4> exit{};
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(75);
    while (game.tick < 2100) {
        if (game.tick % 5 == 0 && game.players[game.local].player.carrier)
            game.actions = 1u << int(Action::Board);
        bool fired = false;
        double dt = .1;
        while (!game.update(terrain, dt, Input{}, fired)) {
            require(std::chrono::steady_clock::now() < limit, "Landing frame timeout");
            dt = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        bool settled = true;
        for (unsigned i = 0; i < game.count; ++i) {
            const auto &p = game.players[i].player;
            require(p.alive, "Passenger died");
            if (!p.carrier && !exit[i]) {
                require(events.triggered[1], "Left before landing");
                exit[i] = game.tick;
            }
            if (!exit[i] || game.tick < exit[i] + 12)
                settled = false;
        }
        if (settled)
            break;
    }
    std::cout << "landing " << game.count;
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &p = game.players[i].player;
        std::cout << " " << exit[i] << " " << p.x << " " << p.y << " " << p.z << std::flush;
        require(exit[i] && !p.carrier && std::abs(p.z - terrain.height(p.x, p.y)) < .7,
                "Passenger failed to reach the ground");
        for (unsigned j = 0; j < i; ++j) {
            const auto &other = game.players[j].player;
            require(std::hypot(p.x - other.x, p.y - other.y) >= .7, "Overlapping exits");
        }
    }
    std::cout << std::endl;
}

int main(int argc, char **argv) try {
    areaChecks();
    if (argc < 5) return 2;
    std::filesystem::path root = argv[1];
    bool host = std::string(argv[2]) == "host";
    std::vector<std::filesystem::path> args;
    for (int i = 3; i < argc; ++i) args.emplace_back(argv[i]);
    bool fixture = args.back() == "--casualty-on" || args.back() == "--casualty-off";
    bool enabled = args.back() == "--casualty-on";
    bool legacy = args.back() == "--closing-legacy";
    bool closing = legacy || args.back() == "--closing";
    bool ambush = args.back() == "--ambush";
    bool landing = args.back() == "--landing";
    bool rescue = args.back() == "--rescue";
    bool valiant = args.back() == "--valiant";
    bool kharq = args.back() == "--kharq";
    bool alley = args.back() == "--alley";
    if (fixture || closing || ambush || landing || rescue || valiant || kharq || alley) args.pop_back();
    if (host && enabled) args.emplace_back("--revive");
    Match game(root, host, args, true);
    std::cout << "loading " << game.local << std::endl;
    auto terrain = loadTerrain(root, game.map);
    if (closing) {
        constexpr int second = 64 * 65536;
        require(game.map.batchedStartup, "Compiled co-op map lost its timer schedule");
        game.map.batchedStartup = !legacy;
        game.map.script.clear();
        game.map.events = {{{}, {{0, 14, 0, 5, -1, -1, -1, 0}}, 0, 0, 4 * second},
                           {{}, {{0, 8, 0, -1, -1, -1, -1, 0}}, 0, 0, second}};
    }
    if (ambush) {
        require(game.map.code == "TS04", "Expected Attempted Arrest");
        game.map.events.at(46).triggers.clear();
        game.map.events[46].delay = 0;
    }
    game.begin(root, terrain);
    if (alley) {
        require(game.generatedStarts && game.map.code == "BH04", "Install Campaign Co-op BH04");
        qa::alleyFinish(game, terrain, root);
        return 0;
    }
    if (kharq) {
        require(game.generatedStarts && game.map.code == "TS06", "Install Campaign Co-op TS06");
        qa::kharq::insertion(game, terrain, root);
        qa::kharq::assault(game, terrain);
        return 0;
    }
    if (valiant) {
        qa::valiantFinish(game, terrain);
        return 0;
    }
    if (rescue) {
        qa::arrestRescue(game, terrain);
        return 0;
    }
    if (landing) {
        landingTest(game, terrain);
        return 0;
    }
    if (ambush) {
        ambushTest(game, terrain);
        return 0;
    }
    if (game.generatedStarts && game.map.code == "BH18" && game.count >= 3) {
        const auto &leader = game.players[0];
        for (const auto &o : game.map.objects) {
            if (o.type != 6001 || o.id != 9998) continue;
            Player marker(o);
            if (std::abs(std::hypot(marker.x - leader.player.x, marker.y - leader.player.y) - 1.35) >= .001)
                continue;
            require(!leader.scene.clearFormation(leader.player, marker), "Expected wall across third start");
            require(leader.scene.clearFormation(leader.player, game.players[2].player),
                    "Blocked third start in Last Stand");
        }
    }
    if (closing) {
        closingTest(game, terrain);
        return 0;
    }
    if (game.arena.enabled() && game.arena.name.empty()) {
        duel(game, terrain);
        return 0;
    }
    if (fixture) {
        casualtyTest(game, terrain, enabled);
        return 0;
    }
    auto &player = game.players[game.local];
    auto before = player.player;
    bool fired = false;
    int shots = 0;
    uint32_t submitted = UINT32_MAX;
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (game.tick < 90) {
        require(std::chrono::steady_clock::now() < limit, "Test timed out");
        Input c;
        c.heading = 75 * game.local;
        c.pitch = 4;
        c.f = game.tick < 45;
        c.pressed = game.tick == 15;
        c.held = game.tick >= 15 && game.tick < 22;
        if (game.tick == 28) game.actions = 1u << int(Action::Reload);
        bool first = submitted != game.tick;
        submitted = game.tick;
        if (!game.update(terrain, first ? 1. / 30. : 0., c, fired)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        shots += fired;
        if (game.tick == 32) {
            std::vector<uint32_t> pixels(320 * 240);
            player.scene.draw(terrain, player.player, player.pitch, 1., 320, 240, pixels.data());
        }
    }
    require(shots > 0 || player.ended(), "Weapon never fired");
    require(player.player.carrier || std::hypot(before.x - player.player.x, before.y - player.player.y) > .1, "No movement");
    std::cout.precision(16);
    std::cout << game.map.code << " " << game.count << " " << game.tick << " " << player.scene.missionEvents().fired;
    for (unsigned i = 0; i < game.count; ++i) {
        const auto &s = game.players[i];
        std::cout << " " << s.player.x << " " << s.player.y << " " << s.player.health
                  << " " << s.rifle.magazine << " " << s.rifle.reserve;
    }
    std::cout << std::endl;
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
