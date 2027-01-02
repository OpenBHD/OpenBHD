#include "checkpoint.hpp"
#include "save_file.hpp"
#include "transport_replay.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
namespace fs = std::filesystem;
namespace cp = bhd::checkpoint;

template<class F> void reject(F fn) {
    try { fn(); }
    catch (const std::runtime_error &) { return; }
    assert(false);
}

// Resuming an earlier build must preserve its movement through another save.
void previousMovement(const fs::path &root, const Mission &map, const Terrain &terrain,
                      SimulationProfile expectedProfile) {
    auto prior = map;
    prior.profile = expectedProfile;
    prior.legacyDamage = true;
    if (expectedProfile == SimulationProfile::Current)
        prior.batchedStartup = false;
    Session original;
    original.begin(root, prior, terrain, false);
    cp::Journal journal;
    for (int cycle = 0; cycle < 2; ++cycle) {
        const int frames = expectedProfile == SimulationProfile::Departure ? 300 : 50;
        for (int i = 0; i < frames; ++i) {
            auto input = original.input(Action::Frame, .05);
            journal.record(input);
            original.apply(terrain, input);
        }
        auto payload = cp::save(original, journal, map, root);
        auto expected = cp::stateDigest(original);
        bool legacy = false;
        original = cp::restore(payload, journal, root, map, terrain, false,
                               [&](const Session &, const Control &, SimulationProfile profile) {
                                   legacy |= profile == expectedProfile;
                               });
        assert(legacy && cp::stateDigest(original) == expected);
        assert(cp::save(original, journal, map, root) == payload);
    }
    std::cout << map.code << " earlier movement resumed and saved twice" << std::endl;
}

void previousVehiclePaths(const fs::path &root, const Terrain &flat, bool boat) {
    Mission map;
    map.code = "BH01";
    map.primary = "WPN_CAR15AUTO";
    map.actorStart = 4;
    map.objects = {{1276, 19, 20, 0, 0, 0, "G_Jeep", 12},
                   {6005, 10, 20, 40, 0, 0, "", 0, 5},
                   {6005, 11, 35, 70, 0, 0, "", 0, 5},
                   {6005, 12, 52, 15, 0, 0, "", 0, 5}};
    for (int i = 0; i < 3; ++i)
        map.objects[i + 1].vehiclePoint = i;
    map.events = {{{}, {{0, 1, 0, 12, 5, 0, -1, 0}}}};
    if (boat) {
        map.code = "TS06";
        map.objects[0].type = 6330;
        map.objects[0].model = "wmg_f";
        map.events[0].actions = {{0, 19, 0, 19, 5, 0, -1, 0}, {0, 21, 30, 19, 75, -1, -1, 0}};
    }
    for (bool legacy : {false, true}) {
        auto rules = map;
        if (boat)
            rules.legacyPatrolBoats = legacy;
        else
            rules.legacyVehiclePaths = legacy;
        Session session;
        session.begin(root, rules, flat, false);
        cp::Journal journal;
        for (int cycle = 0; cycle < 2; ++cycle) {
            for (int i = 0; i < 20; ++i) {
                auto input = session.input(Action::Frame, .05);
                journal.record(input);
                session.apply(flat, input);
            }
            assert(session.scene.missionEvents().triggered.at(0) == !legacy);
            assert((session.scene.positions().at(0).y > 1.) == !legacy);
            auto payload = cp::save(session, journal, map, root);
            session = cp::restore(payload, journal, root, map, flat, false);
            assert(cp::save(session, journal, map, root) == payload);
        }
    }
}

// Synthetic BH01 encounter. An older launcher kills a blind NPC before
// the new rules allow the first shot. The player remains outside the fight.
void previousLauncher(const fs::path &root) {
    Mission m;
    m.code = "BH01";
    m.primary = "WPN_CAR15AUTO";
    m.objects = {{1698, 60, 0, 15, 0, 0, "", 40}, {1696, 20, 0, 25, 0, 0, "", 4}};
    m.objects[0].team = 2;
    m.objects[1].team = 1;
    m.objects[1].attributes = 1;
    m.objects[0].attackDistance = 80;
    m.objects[0].fov = 90;
    Terrain flat;
    flat.hasHeight = true;
    flat.side = 1;
    flat.originY = -1;
    flat.sectors = {1};
    flat.depths.resize(1024 * 1024);
    previousVehiclePaths(root, flat, false);
    // A shot through an ally in an older journal never cost that ally health.
    Mission ally;
    ally.code = "BH01";
    ally.primary = "WPN_CAR15AUTO";
    ally.objects = {{1752, 9, 0, 5, 0, 180, "", 0}};
    ally.objects[0].team = 1;
    for (int expected : {449, 66, 100}) {
        auto rules = ally;
        rules.legacyDamage = expected == 66;
        rules.legacyAllyProtection = expected == 100;
        Session shooter;
        shooter.begin(root, rules, flat, false);
        cp::Journal shots;
        auto frame = shooter.input(Action::Frame, .05);
        frame.pitch = -5;
        frame.pressed = true;
        shots.record(frame);
        assert(shooter.apply(flat, frame));
        assert(shooter.scene.health(9) == expected);
        auto payload = cp::save(shooter, shots, ally, root);
        shooter = cp::restore(payload, shots, root, ally, flat, false);
        assert(shooter.scene.health(9) == expected);
        assert(cp::save(shooter, shots, ally, root) == payload);
    }
    // Exercise both generations of the roster rules on the same map.
    Mission squad = m;
    squad.events = {{{}, {{0, 17, 0, 4, 1, -1, -1, 0}}}};
    previousMovement(root, squad, flat, SimulationProfile::Approach);
    Session current;
    current.begin(root, squad, flat, false);
    cp::Journal moves;
    auto frame = current.input(Action::Frame, .05);
    moves.record(frame);
    current.apply(flat, frame);
    assert(current.scene.positions().at(1).group == 1);
    auto payload = cp::save(current, moves, squad, root);
    auto resumed = cp::restore(payload, moves, root, squad, flat, false);
    assert(resumed.scene.positions().at(1).group == 1);
    Mission patrol;
    patrol.code = "BH01";
    patrol.primary = m.primary;
    patrol.objects = {{6005, 578, 10, 50, 0, 0, "", 0, 18, 0},
                      {6200, 32, 10, 10, 0, 0, "", 6}};
    patrol.actorStart = 1;
    patrol.objects.back().team = 1;
    patrol.events = {{{}, {{0, 25, 0, 32, 1, -1, -1, 0}, {0, 19, 0, 32, 18, 0, -1, 0}}}};
    previousMovement(root, patrol, flat, SimulationProfile::Groups);
    auto old = m;
    old.profile = SimulationProfile::Acquisition;
    Session original;
    original.begin(root, old, flat, false);
    cp::Journal journal;
    for (int tick = 0; tick < 32; ++tick) {
        auto input = original.input(Action::Frame, .05);
        journal.record(input);
        original.apply(flat, input);
    }
    assert(!original.scene.health(20));
    auto data = cp::save(original, journal, m, root);
    bool legacy = false;
    auto restored = cp::restore(data, journal, root, m, flat, false,
        [&](const Session &, const Control &, SimulationProfile profile) {
            legacy |= profile == SimulationProfile::Acquisition;
        });
    assert(legacy && !restored.scene.health(20));
    assert(cp::save(restored, journal, m, root) == data);
}

// Unmodified BH02, no input. Use the retail clock to check both patrols,
// the turn beside building 317 and the technical's delayed approach.
void crossing(const fs::path &root, const Mission &map, const Terrain &t) {
    Session s;
    s.begin(root, map, t, false);
    int tick = 0;
    auto advance = [&](int until) {
        for (; tick < until; ++tick) {
            s.apply(t, s.input(Action::Frame, 1. / 62));
            assert(!s.ended());
        }
    };
    auto distance = [&](int id, double x, double y) {
        for (const auto &o : s.scene.positions())
            if (o.id == id)
                return std::hypot(o.x - x, o.y - y);
        throw std::runtime_error("Missing crossing actor");
    };
    const auto &events = s.scene.missionEvents();
    advance(1900);
    assert(distance(993, 478.9, -477.3) < 1.);
    assert(distance(1429, 486.7, -372.1) < 1.);
    for (int i = 2; i <= 6; ++i)
        assert(!events.latched(i));
    advance(3117);
    for (int i = 2; i <= 6; ++i)
        assert(events.latched(i));
    assert(distance(1138, 249.5, -532.) < 1.);
    advance(4037);
    assert(distance(1138, 367.2, -528.6) < 3.);
    advance(5592);
    assert(distance(1138, 540.3, -468.7) < 6.);
    assert(!events.latched(10) && !events.latched(13));
    std::cout << "BH02 patrol and truck timings passed" << std::endl;
}

// Repeat the unmodified insertion and the controlled landing from campFixture.
void insertion(const fs::path &root, const Mission &map, const Terrain &t, bool controlled) {
    Session original;
    original.begin(root, map, t, false);
    cp::Journal record, resumed;
    for (int tick = 0; tick < 900; ++tick) {
        auto c = original.input(Action::Frame, .1);
        record.record(c);
        original.apply(t, c);
        assert(!original.ended());
    }
    assert(original.player.carrier == 1310);
    auto saved = cp::save(original, record, map, root);
    Session loaded = cp::restore(saved, resumed, root, map, t, false);
    for (int tick = 901; tick <= (controlled ? 965 : 1100) && !original.ended(); ++tick) {
        for (auto *s : {&original, &loaded}) {
            s->apply(t, s->input(Action::Frame, .1));
            if (!s->ended() && tick % 5 == 0 && s->player.carrier)
                s->apply(t, s->input(Action::Board));
        }
        assert(loaded.ended() == original.ended());
        assert(loaded.player.carrier == original.player.carrier);
        assert(loaded.player.health == original.player.health);
    }
    const auto &events = loaded.scene.missionEvents();
    if (controlled)
        assert(!loaded.player.carrier && events.triggered.at(14) && events.completed[0] && events.visible[1]);
    assert(cp::stateDigest(original) == cp::stateDigest(loaded));
    std::cout << (controlled ? "Controlled TS02 landing" : "Stock TS02 combat")
              << " matched after 90 second checkpoint, health " << loaded.player.health << std::endl;
}

int main(int argc, char **argv) {
    reject([] { cp::mission("BH00"); });
    if (argc < 2)
        return 0;
    fs::path root(argv[1]);
    // Two separate processes can exchange checkpoints, including across Wine.
    bool exchange = argc == 4;
    bool write = exchange && std::string(argv[2]) == "--write";
    if (exchange && !write && std::string(argv[2]) != "--read")
        return 2;
    size_t checked = 0;
    for (const auto &code : catalog(root)) {
        if (argc == 3 && code != argv[2])
            continue;
        auto m = load(root, code);
        auto terrain = loadTerrain(root, m);
        if (code == "BH01" && !exchange) {
            previousLauncher(root);
            previousMovement(root, m, terrain, SimulationProfile::Patrol);
            previousMovement(root, m, terrain, SimulationProfile::Departure);
            previousMovement(root, m, terrain, SimulationProfile::Road);
        }
        if (code == "BH13" && !exchange)
            previousMovement(root, m, terrain, SimulationProfile::Recipients);
        if (code == "BH17" && !exchange)
            previousMovement(root, m, terrain, SimulationProfile::Launcher);
        if (code == "TS06" && !exchange)
            previousVehiclePaths(root, terrain, true);
        if (code == "TS01" && !exchange) {
            previousMovement(root, m, terrain, SimulationProfile::Squad);
            previousMovement(root, m, terrain, SimulationProfile::Slots);
        }
        if (code == "BH02" && !exchange) {
            previousMovement(root, m, terrain, SimulationProfile::Current);
            previousMovement(root, m, terrain, SimulationProfile::Campaign);
            crossing(root, m, terrain);
        }
        if (code == "TS02" && !exchange) {
            insertion(root, m, terrain, false);
            insertion(root, campFixture(m), terrain, true);
        }
        Session s;
        s.begin(root, m, terrain, false);
        cp::Journal j;
        auto doInput = [&](Control c) {
            j.record(c);
            s.apply(terrain, c);
        };
        for (int i = 0; i < 50; ++i) {
            if (i == 5)
                doInput(s.input(Action::Crouch));
            if (i == 10)
                doInput(s.input(Action::Night));
            if (i == 12)
                doInput(s.input(Action::Stand));
            if (i == 20)
                doInput(s.input(Action::Jump));
            if (i == 40)
                doInput(s.input(Action::Reload));
            s.rifle.held = i >= 30 && i < 36;
            s.rifle.pressed = i == 30;
            s.rifle.sight = i >= 25 && i < 36;
            s.pitch = i * .1;
            doInput(s.input(Action::Frame, .05, i < 12, i > 20, i > 30, 0));
        }
        auto payload = cp::save(s, j, m, root);
        if (exchange) {
            auto file = fs::path(argv[3]) / (code + ".bhd64");
            if (write)
                writeSave(file, payload);
            payload = readSave(file);
        }
        cp::Journal restored;
        if (code == "BH00") {
            assert(s.rifle.reload > 0 && s.rifle.magazine < s.rifle.capacity);
            auto bad = payload;
            bad[4] ^= 1;
            reject([&] { cp::restore(bad, restored, root, m, terrain, false); });
            bad = payload;
            bad[12] ^= 1;
            reject([&] { cp::restore(bad, restored, root, m, terrain, false); });
            bad = payload;
            bad[bad.size() - cp::Journal::stride] = char(Action::Release);
            size_t observed = 0;
            auto count = [&](const Session &, const Control &, SimulationProfile) { ++observed; };
            reject([&] { cp::restore(bad, restored, root, m, terrain, false, count); });
            assert(observed == 0);
            bad = payload;
            bad[20] = 127;
            reject([&] { cp::restore(bad, restored, root, m, terrain, false); });
        }
        auto other = cp::restore(payload, restored, root, m, terrain, false);
        assert(restored.records.size() == j.records.size());
        // Platform math libraries round moving vehicle headings differently.
        // Compare independent runs, then require an exact re-save of the incoming file.
        if (exchange && !write) {
            cp::Reader a{restored.records}, b{j.records};
            while (!a.data.empty()) {
                auto x = a.next(), y = b.next();
                assert(x.action == y.action && x.dt == y.dt && x.pitch == y.pitch);
                assert(x.forward == y.forward && x.right == y.right && x.turn == y.turn && x.lean == y.lean);
                assert(x.held == y.held && x.pressed == y.pressed && x.sight == y.sight);
                assert(std::abs(x.heading - y.heading) < 1e-9);
            }
        } else
            assert(restored.records == j.records);
        assert(cp::save(other, restored, m, root) == payload);
        for (int i = 0; i < 60 && !s.ended(); ++i) {
            auto c = s.input(Action::Frame, .05, 0, 0, -1);
            s.apply(terrain, c);
            other.apply(terrain, c);
            assert(other.player.heading == s.player.heading);
            assert(other.rifle.magazine == s.rifle.magazine);
        }
        assert(cp::stateDigest(s) == cp::stateDigest(other));
        std::vector<uint32_t> a(640*480), b(a.size());
        for (auto *run : {&s, &other})
            run->scene.draw(terrain, run->player, run->rifle.angle(run->pitch), run->rifle.zoom(),
                            640, 480, (run == &s ? a : b).data(), run->rifle.reload / Rifle::reloadTime);
        assert(a == b);
        ++checked;
        std::cout << code << " restored " << cp::stateDigest(s) << std::endl;
    }
    assert(checked > 0);
}
