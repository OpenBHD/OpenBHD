#include "wac.hpp"
#include "patrol.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace bhd;

static void weatherChannelTests() {
    using Weather = WacRuntime::Weather;
    using Color = WacRuntime::Color;
    struct Case { const char *name; Color Weather::*field; };
    for (const auto &item : {Case{"sky", &Weather::sky}, Case{"sun", &Weather::sun},
                             Case{"ground", &Weather::ground}, Case{"cloud", &Weather::cloud},
                             Case{"fogcolor", &Weather::fog}, Case{"skyfogcolor", &Weather::skyFog},
                             Case{"ceiling", &Weather::ceiling}}) {
        Mission m;
        m.script = std::string("if never then\ncolorfade(2)\n") + item.name + "(20,40,60)\nendif\n";
        for (bool preset : {false, true}) {
            WacRuntime runtime(m);
            EventRuntime events(m);
            Player player(m.start);
            const auto &current = runtime.weather.*item.field;
            assert((current == Color{-1, -1, -1}));
            if (preset) runtime.weather.*item.field = {0, 0, 0};
            runtime.step(0, player, events);
            assert(!runtime.unsupported && runtime.fired == 1);
            assert(current == (preset ? Color{0, 0, 0} : Color{20, 40, 60}));
            runtime.step(1, player, events);
            assert(current == (preset ? Color{10, 20, 30} : Color{20, 40, 60}));
            runtime.step(1, player, events);
            assert((current == Color{20, 40, 60}));
        }
    }
}

static void locationTests() {
    Mission m;
    m.areas.push_back({2, 0, 65536, 0, 65536, 0, 0, 0});
    m.areas.push_back({6, 131072, 196608, 0, 65536, 0, 0, 0});
    m.script = R"(
        if location 2 and never then
            set(v1,1)
        endif
        if LOCATION(6) and never and previous then
            set(v2,1)
        endif
        if eq(v1,1) and eq(v2,1) and never and location 2 then
            set(v3,1)
        endif
        if not location(7) then
            set(v4,1)
        else
            set(v4,2)
        endif
    )";
    EventRuntime e(m);
    WacRuntime w(m);
    Player p(m.start);
    p.y = .5;
    p.x = 2.5;
    w.step(0, p, e);
    assert(!w.unsupported && !e.variables[1] && !e.variables[2]);
    p.x = 1;
    w.step(1, p, e);
    assert(e.variables[1] && !e.variables[2] && !e.variables[3]);
    p.x = 2.5;
    w.step(1, p, e);
    assert(e.variables[2] && !e.variables[3]);
    p.x = 0;
    w.step(1, p, e);
    assert(e.variables[3] && !e.variables[4]);
    for (auto args : {"()", "(0)", "(-1)", "(1,2)", "(v1)", "(2147483648)"}) {
        m.script = std::string("if location") + args + " then\nset(v4,1)\nendif";
        assert(WacRuntime(m).unsupported == 1);
    }
}

static void scriptTests() {
    Mission mission;
    mission.areas.push_back({5, -65536, 65536, -65536, 65536, 0, 0, 0});
    mission.events.resize(4);
    mission.events[3].triggers.push_back({0, 4, 1, 2, 8, -1, -1, 0});
    mission.events[3].actions.push_back({0, 35, 0, 1, 1, -1, -1, 0});
    mission.events[1].actions.push_back({0, 5, 1, 10, 1, -1, -1, 0});
    mission.events[2].actions.push_back({0, 77, 1, 10, 1, -1, -1, 0});
    mission.script = R"(
        IF event(1) AND never THEN
            set(v1, 1)
            if not eq(gameover, 1) and area 5 then
                inc v1
                text "Ready; // test" ; comment
            endif
        endif
        if eq v10 1 then
            set seatbelt 1
        else
            set seatbelt 0
        endif
        if past 2 and never then
            set(v2,v1)
            add v2, 6
        endif
        if not event(2) then
            set v3, 1
        else
            set v3, 0
        endif
        if not meride(0) then
            set v4, 1
        else
            set v4, 0
        endif
        if never then
            set v5, 1
            unknown_action(55)
        endif
        if never then
            set v6, 2147483647
            inc(v6)
        endif
        if never then
            set v7, 1
            sky 255 -1 0
        endif
        if never then
            ssnradio(1,"../sound.wav")
        endif
    )";
    Player p(mission.start);
    EventRuntime e(mission);
    WacRuntime w(mission);
    e.step(0, p);
    assert(!e.triggered[0] && e.triggered[1] && !e.implemented[2]);
    w.step(0, p, e);
    assert(w.unsupported == 2 && w.audio.empty());
    assert(w.message == "Ready; // test" && w.seatbelt == 1);
    assert(e.variables.at(1) == 2 && !e.variables.count(2));
    e.variables[10] = 0;
    for (int i = 0; i < 120; ++i)
        w.step(1. / 60, p, e);
    assert(w.seatbelt == 0 && e.variables.at(1) == 2 && e.variables.at(2) == 8);
    assert(!e.triggered[3]);
    e.step(0, p);
    assert(e.triggered[3] && e.visible[0]);
    for (int i = 3; i <= 7; ++i)
        assert(!e.variables.count(i));

    mission.script = "if meride(58) then\nset seatbelt 1\nelse\nset seatbelt 0\nendif";
    WacRuntime ride(mission);
    ride.step(0, p, e);
    assert(ride.seatbelt == 0);
    p.carrier = 58;
    ride.step(1, p, e);
    assert(ride.seatbelt == 1);
    p.carrier = 59;
    ride.step(1, p, e);
    assert(ride.seatbelt == 0);

    for (const char *bad :
         {"if never then\nset v3 1", "set v3 1\nendif", "else\nset v3 1",
          "if never then\nset(v3,1\nendif", "if never then\nset v3 1\nelse\nelse\nendif"}) {
        mission.script = bad;
        WacRuntime invalid(mission);
        invalid.step(0, p, e);
        assert(invalid.unsupported && !e.variables.count(3));
    }
}

static void dialogueTests() {
    Mission m;
    m.script = R"(
        if never and event(92) and waveready then
            ssnwave(3, "guard.wav", 250)
        endif
        if previous and never then
            ssnradio(3, "leak.wav")
        endif
        if never and not unsupported(1) then
            ssnwave(3, "unknown.wav", 100)
        endif
        if never and chain(1) then
            ssnradio(3, "leak.wav")
        endif
        if never then
            set v1, 1
            ssnwave(3, "bad.wav", 0)
        endif
        if past(2) and never then
        endif
        if never and chain(2) and waveready() then
            ssnwave(v2, "Voice.wav", 100)
        endif
        if previous() and never and chain(1) then
            ssnradio(10000, "Reply.wav")
        endif
    )";
    Player p(m.start);
    EventRuntime e(m);
    e.variables[2] = 44;
    WacRuntime w(m);
    w.step(3.9, p, e);
    assert(w.audio.empty() && !e.variables.count(1));
    w.step(1.1, p, e);
    assert(w.audio.size() == 2);
    auto &a = w.audio.front();
    assert(a.command == "ssnwave" && a.sound == "Voice.wav" && a.target == 44 &&
           a.distance == 100 && a.time == 4);
    assert(!a.bytes && w.audio[1].time == 5 && w.audio[1].target == 10000 &&
           w.audio[1].distance == 0);
    w.step(30, p, e);
    assert(w.audio.empty());
}

static void jungleDialogue(const std::filesystem::path &root, const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m, root);
    // Supply just the two start signals. BMS event 11, their common
    // prerequisite, still depends on an unsupported player condition.
    e.implemented.at(13) = e.implemented.at(15) = true;
    e.triggered.at(13) = e.triggered.at(15) = true;
    const std::array<const char *, 6> names = {"TDltC103.wav", "Tplay335.wav", "TDltD010.wav",
                                               "TDltA115.wav", "TDltB117.wav", "TDltD011.wav"};
    const std::array<int, 6> times = {50, 53, 58, 120, 123, 125};
    size_t i = 0;
    double end = 0;
    for (int tick = 0; tick <= 190; ++tick) {
        w.step(tick ? 1 : 0, p, e);
        for (const auto &a : w.audio) {
            assert(i < names.size() && a.sound == names[i] && a.time == times[i]);
            assert(a.bytes && a.duration > 0 && a.time >= end);
            if (i == 0 || i == 4) {
                assert(a.command == "ssnwave" && a.distance == 1000);
                assert(a.target == (i == 0 ? 443 : 1722));
                assert(*a.bytes == member(root / "EXP1.PFF", a.sound));
            }
            end = a.time + a.duration;
            ++i;
        }
    }
    assert(!w.unsupported && i == names.size());

    Mission probe;
    probe.script = "if never then\nssnwave(443, \"TDltC103.wav\")\nendif\n";
    assert(WacRuntime(probe).unsupported == 1);
    probe.code = "TS03";
    probe.profile = SimulationProfile::Approach;
    assert(WacRuntime(probe).unsupported == 1);
    probe.profile = SimulationProfile::Current;
    probe.script = "if never then\nssnwave(443, \"TDltB117.wav\")\nendif\n";
    assert(WacRuntime(probe).unsupported == 1);
    probe.script = "if never then\nssnwave(443, \"TDltC103.wav\", 70)\nendif\n";
    EventRuntime events(probe);
    WacRuntime explicitRange(probe);
    explicitRange.step(0, p, events);
    assert(explicitRange.audio.size() == 1 && explicitRange.audio.front().distance == 70);
}

static void retailDialogue(const std::filesystem::path &root, const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m, root);
    size_t i = 0;
    const std::array<const char *, 7> names = {"TDltC013.wav", "Tplay029.wav", "TPltB009.wav",
                                               "Play859.wav",  "TCmdD008.wav", "Tplay030.wav",
                                               "TDltA161.wav"};
    const std::array<int, 7> times = {2, 8, 17, 21, 23, 27, 30};
    double end = 0;
    for (int frame = 0; frame <= 31 * 60; ++frame) {
        double dt = frame ? 1. / 60 : 0;
        e.step(dt, p);
        w.step(dt, p, e);
        for (auto &a : w.audio) {
            assert(i < names.size() && a.sound == names[i] && a.time == times[i]);
            assert(a.bytes && a.duration > 0 && a.time >= end);
            assert(*a.bytes == member(root / (i == 3 ? "localres.pff" : "EXP1.PFF"), a.sound));
            if (!i) {
                assert(a.command == "ssnwave" && a.target == 1033 && a.distance == 100);
                assert(std::abs(a.duration - 112212. / 22050) < 1e-6);
            }
            end = a.time + a.duration;
            ++i;
        }
    }
    assert(i == names.size());

    Mission invalid;
    invalid.script = R"(
        if never then
            ssnradio(10000,"absent.wav")
        endif
        if previous and never then
            ssnradio(10000,"Tplay029.wav")
        endif
        if never then
            ssnwave(1033,"TDltC013.wav",100)
            set v3, v512
        endif
        if never and waveready then
            ssnradio(10000,"Play859.wav")
        endif
    )";
    EventRuntime events(invalid);
    WacRuntime guard(invalid, root);
    guard.step(10, p, events);
    assert(guard.audio.size() == 1 && guard.audio[0].time == 0 &&
           guard.audio[0].sound == "Play859.wav");
}

static void unitTests() {
    Mission m;
    m.objects.resize(1);
    m.objects[0].id = 17;
    m.objects[0].type = 1744;
    m.areas.push_back({2, -65536, 65536, -65536, 65536, 0, 0, 0});
    m.areas.push_back({3, -65536, 65536, -65536, 65536, 65536, 131072, 2});
    m.script = R"(
        if never then
            set v511,17
            set v7,0
        endif
        if ssnalive(v511) and ssnalive(10000) and never then
            ssnguard(v511,1)
            inc v1
        endif
        if not ssndead(99) then
            set v2,1
        else
            set v2,2
        endif
        if ssnarea(v511,2) and area3d(3) and never then
            inc v3
        endif
        if not ssnarea3d(v511,3) and never then
            inc v4
        endif
        if ssndead(17) and never then
            inc v5
        endif
        if ssndead(10000) and never then
            inc v6
        endif
        if eq(v7,0) or eq(v7,1) and eq(v7,2) then
            set v7,9
        endif
        if never then
            removessn(17)
            targetfx(12)
            set v8,v512
        endif
        if random(1) and eq(rnd,1) and never then
            targetfx(13)
        endif
        if meride(v511) then
            inc v9
        endif
        if never then
            wave("one.wav",150)
        endif
        if never then
        endif
        if link(-2,2) then
            wave("two.wav",250)
        endif
    )";
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m);
    w.step(0, p, e);
    auto &v = e.variables;
    assert(!w.unsupported && e.life.active(17) && e.life.find(17)->guarding);
    assert(v.at(1) == 1 && !v.count(2) && !v.count(3) && !v.count(4));
    assert(v.at(7) == 0 && !v.count(8) && !v.count(9));
    assert(e.particleRequests == std::vector<int>{13});
    assert(w.audio.size() == 1 && w.audio[0].target == 10000 && w.audio[0].distance == 150);
    p.z = 1;
    p.carrier = 17;
    w.step(1, p, e, &m.objects);
    assert(v.at(3) == 1 && v.at(4) == 1 && v.at(9) == 1 && w.audio.empty());
    assert(e.life.kill(17));
    p.alive = false;
    w.step(10, p, e, &m.objects);
    assert(v.at(5) == 1 && v.at(6) == 1);
    assert(w.audio.size() == 1 && w.audio[0].sound == "two.wav" && w.audio[0].time == 2);

    m.script = R"(
        if never then
            removessn(17)
        endif
        if not ssnalive(17) then
            set v10,1
        else
            set v10,2
        endif
        if not ssnarea(17,2) then
            set v11,1
        endif
    )";
    WacRuntime removed(m);
    removed.step(0, p, e, &m.objects);
    assert(!e.life.active(17) && !v.count(10) && !v.count(11));
}

static void effectTests() {
    Mission m;
    m.actorStart = 1;
    m.objects.resize(5);
    for (int i = 0; i < 5; ++i) {
        auto &o = m.objects[i];
        o.id = i + 1;
        o.type = i ? 1696 : 1286;
        o.team = i == 1 ? 1 : 2;
        o.x = i;
    }
    m.objects[0].model = "gu_s";
    Player p(m.start);
    EventRuntime e(m);
    m.script = R"(
        if never then
            quake(12)
            killssn(3)
            nearwave("Test.wav",150)
            ssnpspd(1,24)
        endif
        if never then
            killssn(10000)
            killssn(4)
            quake(50)
            ssncspd(1,0)
            ssncspd(2,-1)
        endif
        if past(1) and never then
            killssn(10000)
        endif
        if ssndead(10000) then
            inc(v3)
        endif
    )";
    WacRuntime w(m);
    w.step(0, p, e, &m.objects);
    assert(w.unsupported == 0 && w.fired == 1);
    assert(w.audio.size() == 1 && w.audio[0].target == 4 && w.audio[0].distance == 150);
    assert(w.quakeSeconds == 1.2 && !e.life.alive(3) && e.life.alive(4) && !w.killPlayer);
    assert(w.movementOrders.size() == 1 && w.movementOrders[0].patrol == 24 &&
           w.movementOrders[0].combat == -1);
    w.step(.25, p, e, &m.objects);
    assert(w.movementOrders.empty() && w.audio.empty() && w.quakeSeconds == .95);
    w.step(.75, p, e, &m.objects);
    assert(w.killPlayer && e.variables.at(3) == 1);
    w.step(.25, p, e, &m.objects);
    assert(!w.killPlayer && w.quakeSeconds == 0);
    m.script = "if never then\nset v10 1\nnearwave(\"Test.wav\",150)\nendif";
    WacRuntime missing(m);
    missing.step(0, p, e);
    assert(!missing.fired && !e.variables.count(10));
    assert(e.life.kill(4) && e.life.kill(5));
    missing.step(1, p, e, &m.objects);
    assert(!missing.fired && missing.audio.empty() && !e.variables.count(10));
}

static void movementTests(Mission m) {
    // Preserve the actual BH03 markers and person. Move SSN 71 away from
    // its initial seat to exercise the on-foot part independently.
    auto actor =
        std::find_if(m.objects.begin(), m.objects.end(), [](auto &o) { return o.id == 71; });
    assert(actor != m.objects.end() && initialCarrier(m, *actor) == 87);
    size_t index = size_t(actor - m.objects.begin());
    actor->x += 2;
    assert(initialCarrier(m, *actor) < 0);
    m.script = R"(
        if never then
            set(v2,71)
            ssntowp(v2,101)
        endif
        if past(1) and never then
            ssntowp(v2,0)
            telessn(v2,28)
        endif
        if past(2) and never then
            ssntowp(v2,93)
        endif
        if past(3) and never then
            ssntowp(v2,127)
        endif
    )";
    WacRuntime script(m);
    EventRuntime events(m);
    RouteRuntime routes(m);
    Patrol patrol(m);
    Player p(m.start);
    auto &unit = routes.objects.at(index);
    auto advance = [&](double seconds) {
        script.step(seconds, p, events, &routes.objects);
        assert(!script.unsupported && patrol.issue(routes, script.movementOrders));
    };
    advance(0);
    assert(unit.route == 101 && unit.waypoint == 1);
    advance(1);
    assert(script.movementOrders.size() == 2 && !unit.route);
    auto &portal = m.objects.at(script.movementOrders[1].teleport);
    assert(portal.id == 3483 && unit.x == portal.x && unit.y == portal.y && unit.z == portal.z);
    advance(1);
    assert(unit.route == 93 && unit.waypoint == 0);
    advance(1);
    assert(unit.route == 127 && unit.waypoint == -1);
    m.script = R"(
        if never then
            ssntowp(71,0)
            telessn(71,28)
        endif
        if never then
            ssntowp(71,101)
            ssntowp(71,125)
        endif
    )";
    auto duplicate = portal;
    m.objects.push_back(duplicate);
    WacRuntime invalid(m);
    invalid.step(0, p, events);
    assert(!invalid.fired && invalid.movementOrders.empty());
}

static void passengerTests() {
    Mission m;
    m.actorStart = 1;
    m.objects.resize(2);
    m.objects[0].id = 77;
    m.objects[0].type = 1286;
    m.objects[0].model = "gu_s";
    m.objects[1].id = 21;
    m.objects[1].type = 1696;
    m.script = R"(
        if never then
            ssnhp(21,175)
            ssnturn(21,360)
            ssnhp(21,0)
        endif
        if never then
            ssnhp(21,385)
            ssnturn(21,361)
        endif
        if never then
            ssnturn(21,45)
            ssnhp(21,10001)
        endif
        if ssnride(77) and
            // BH11 continues after a line of comments.
            ssnridessn(77,10000) and ssnridessn(10000,77) then
            inc(v1)
        endif
        if not ssnride(77) and not ssnridessn(21,77) then
            inc(v2)
        endif
        if not ssnridessn(99,77) then
            inc(v3)
        else
            inc(v4)
        endif
        if not ssnride(21) then
            inc(v5)
        endif
        if past(2) then
            ssnhp(21,1000)
            ssnturn(21,270)
        endif
    )";
    WacRuntime w(m);
    EventRuntime e(m);
    auto &v = e.variables;
    Player p(m.start);
    p.carrier = 77;
    w.step(0, p, e);
    assert(!w.unsupported && w.healthOrders.empty() && w.turnOrders.empty());
    assert(v.at(1) == 1 && v.size() == 1);
    p.carrier = 0;
    w.step(1, p, e);
    assert(v.at(1) == 1 && v.at(2) == 1 && v.size() == 2);
    assert(e.life.kill(21));
    w.step(1, p, e);
    assert(w.healthOrders.empty() && w.turnOrders.empty() && !e.life.alive(21));
}

static void retailPassengers(const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m);
    auto health = [&](int hp, std::initializer_list<int> ids) {
        assert(w.healthOrders.size() == ids.size());
        for (int id : ids)
            assert(std::count_if(w.healthOrders.begin(), w.healthOrders.end(), [&](auto &x) {
                       return m.objects.at(x.first).id == id && x.second == hp;
                   }) == 1);
    };
    if (m.code == "BH01") {
        assert(e.implemented[108] && e.implemented[142]);
        w.step(100, p, e);
        health(1000, {4346, 2558, 2490});
        e.variables[12] = 1;
        p.carrier = 5;
        w.step(1, p, e);
        assert(e.variables.at(13) == 1 && !w.killPlayer);
        e.variables[11] = 1;
        p.carrier = 245;
        w.step(1, p, e);
        assert(!w.killPlayer);
        p.carrier = 0;
        w.step(1, p, e);
        assert(w.killPlayer);
        for (auto extra : {"if past 100 then\nssnhp 4346 10001\nendif",
                           "if past 100 then\nssnhp 5 100\nendif",
                           "if eq v11 1 and not meride 9999 then\nkillssn 10000\nendif",
                           "if eq v11 1 and meride 245 then\nkillssn 10000\nendif",
                           "if eq v12 1 and meride 5 then\nset v13 2\nendif"}) {
            auto bad = m;
            bad.script += "\n" + std::string(extra) + "\n";
            assert(!EventRuntime(bad).implemented[108]);
        }
    } else if (m.code == "BH02") {
        e.variables[99] = 1;
        w.step(0, p, e);
        health(10000, {747, 775});
    } else if (m.code == "BH11") {
        assert(w.unsupported == 1); // GroupSpawn
        w.step(0, p, e);
        health(175, {57, 60, 59});
        e.variables[20] = 1;
        w.step(1, p, e);
        health(1000, {57, 60, 59});
        e.variables[16] = 1;
        w.step(1, p, e);
        health(385, {57, 60, 59});
        w.step(.25, p, e);
        assert(w.healthOrders.empty() && !e.variables.count(15));
    } else if (m.code == "TS09") {
        assert(!w.unsupported);
        e.variables[2] = 1;
        assert(e.life.kill(3));
        w.step(0, p, e);
        assert(e.variables.at(6) == 1 && e.variables.at(7) == 1 && !e.variables.count(8));
        // The three Deltas start in helicopter 60, not truck 63.
        auto probe = m;
        probe.script = R"(
            if ssnride(60) and ssnridessn(60,2) and ssnridessn(4,60) and not ssnride(63) then
                inc(v40)
            endif
        )";
        WacRuntime seats(probe);
        seats.step(0, p, e);
        assert(e.variables.at(40) == 1);
        p.carrier = 63;
        seats.step(1, p, e);
        assert(e.variables.at(40) == 1);
        p.carrier = 0;
        seats.passengerExit(2);
        seats.step(1, p, e);
        assert(e.variables.at(40) == 1);
    }
}

static void retailEffects(const std::filesystem::path &root, const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m, root);
    auto enter = [&](int id) {
        auto a = std::find_if(m.areas.begin(), m.areas.end(), [&](auto &a) { return a[0] == id; });
        assert(a != m.areas.end());
        p.x = ((*a)[1] + double((*a)[2])) / 131072.;
        p.y = ((*a)[3] + double((*a)[4])) / 131072.;
        p.z = (*a)[5] / 65536.;
    };
    if (m.code == "BH01") {
        e.variables[11] = 1;
        p.carrier = 245;
        w.step(0, p, e);
        assert(!w.killPlayer);
        p.carrier = 0;
        w.step(1, p, e);
        assert(w.killPlayer);
    }
    if (m.code == "BH10") {
        auto cabin = m;
        cabin.script = R"(
            if never then
                ssnrelease(2)
                ssnanim(3,anim_idle_2)
                ssnhp(3,0)
            endif
            if never then
                ssnturn(3,140)
                ssnanim(3,anim_idle_8)
                ssnrelease(1)
            endif
            if never then
                ssnanim(3,anim_unknown)
            endif
        )";
        WacRuntime orders(cabin);
        orders.step(0, p, e);
        assert(orders.unsupported == 1 && orders.fired == 1);
        assert(orders.turnOrders.size() == 1 && orders.turnOrders.front().second == 140);
        assert(orders.idleOrders.size() == 1 && orders.idleOrders.front().second == 8);
        assert(m.objects.at(orders.idleOrders.front().first).id == 3);
        assert(orders.releaseOrders == std::vector<int>{1});
        orders.step(.1, p, e);
        assert(orders.idleOrders.empty() && orders.releaseOrders.empty());
        enter(33);
        e.implemented.at(65) = e.implemented.at(80) = true;
        e.triggered.at(65) = true;
        w.step(0, p, e);
        assert(w.quakeSeconds == 2);
        assert(w.turnOrders.size() == 1 && w.turnOrders[0].second == 0);
        auto guard = w.turnOrders[0].first;
        assert(m.objects.at(guard).id == 3119);
        w.step(.625, p, e);
        assert(w.quakeSeconds == 1.375 && w.turnOrders.empty());
        w.step(1.375, p, e);
        assert(w.quakeSeconds == 0);
        assert(w.turnOrders.size() == 1 && w.turnOrders[0] == std::make_pair(guard, 180));
    }
    if (m.code == "BH15") {
        enter(20);
        w.step(0, p, e, &m.objects);
        auto clip = std::find_if(w.audio.begin(), w.audio.end(),
                                 [](auto &r) { return r.sound == "ESoA022.wav"; });
        assert(clip != w.audio.end() && clip->bytes && clip->duration > 0 && clip->distance == 150);
        auto speaker = std::find_if(m.objects.begin(), m.objects.end(),
                                    [&](auto &o) { return o.id == clip->target; });
        assert(speaker != m.objects.end() && speaker->team == 2 && speaker->alive);
    }
    if (m.code == "BH20") {
        Player passenger(m.start);
        passenger.carrier = 2874;
        EventRuntime ride(m);
        ride.step(0, passenger);
        WacRuntime dialogue(m, root);
        dialogue.step(20, passenger, ride, &m.objects);
        assert(dialogue.audio.size() == 1 && dialogue.audio.front().target == 2875 &&
               dialogue.audio.front().sound == "Info511.wav");
        dialogue.step(10, passenger, ride, &m.objects);
        assert(dialogue.audio.size() == 1 && dialogue.audio.front().target == 2875 &&
               dialogue.audio.front().sound == "SomA007.wav");
        enter(11);
        p.z -= 10; // Area ignores Z, even for a box with a floor and ceiling.
        assert(e.life.alive(1561));
        w.step(0, p, e);
        assert(!e.life.alive(1561) && w.quakeSeconds == .1);
    }
    if (m.code == "TS02" || m.code == "TS09") {
        bool truck = m.code == "TS09";
        if (truck)
            enter(60);
        else
            e.variables[254] = 1;
        auto orders = [&](int speed) {
            assert(w.movementOrders.size() == (truck ? 6 : 4));
            for (size_t i = 0; i < w.movementOrders.size(); ++i) {
                auto &o = w.movementOrders[i];
                assert(o.vehicle && o.id == m.objects.at(o.index).id);
                assert(o.route == 0 && o.point == -1);
                assert(o.patrol == ((i % 2) ? speed : -1) && o.combat == ((i % 2) ? -1 : speed));
            }
        };
        w.step(0, p, e, &m.objects);
        orders(0);
        if (truck)
            assert(w.message == "Get back on the truck");
        else
            assert(e.variables.at(255) == 1);
        p.carrier = truck ? 63 : 2357;
        w.step(1, p, e, &m.objects);
        orders(truck ? 40 : 24);
        if (truck) {
            enter(61);
            w.step(1, p, e, &m.objects);
            orders(30);
        } else
            assert(e.variables.at(255) == 0);
    }
}

static void retailActions(const std::filesystem::path &root, const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m, root);
    if (m.code == "TS10") {
        // Supply the fire crew's valve event and verify the oil well disappears.
        e.implemented.at(63) = e.triggered.at(63) = true;
        for (int id : {791, 792, 793, 794, 798})
            assert(e.life.active(id));
        w.step(0, p, e);
        for (int id : {791, 792, 793, 794, 798})
            assert(!e.life.active(id));
    }
    if (m.code == "BH17") {
        auto box = std::find_if(m.areas.begin(), m.areas.end(), [](auto &a) { return a[0] == 5; });
        assert(box != m.areas.end() && (*box)[7] == 2);
        p.x = (*box)[1] / 65536.;
        p.y = (*box)[3] / 65536.;
        p.z = (*box)[5] / 65536. - 1;
        w.step(0, p, e);
        auto playerLine = [](const auto &a) { return a.sound == "Play117.wav"; };
        assert(std::none_of(w.audio.begin(), w.audio.end(), playerLine));
        p.z += 1;
        w.step(1, p, e);
        auto clip = std::find_if(w.audio.begin(), w.audio.end(), playerLine);
        assert(clip != w.audio.end() && clip->target == 10000 && clip->distance == 200);
        assert(clip->bytes && *clip->bytes == member(root / "localres.pff", "play117.wav"));
    }
    if (m.code == "BH14") {
        e.variables[20] = 1;
        w.step(0, p, e);
        auto line = [](const auto &a) { return a.sound.find("DltA046") == 0 && a.bytes; };
        assert(std::count_if(w.audio.begin(), w.audio.end(), line) == 1 && e.variables.at(20) == 2);
    }
}

static void artilleryRollback() {
    Mission m;
    m.areas.push_back({5, -32768, 65536, -65536, 131072, 0, 0, 0});
    m.script = R"(
        if never then
            ammoarea(ammo_ai_mortar,5)
            ammo2tgt(ammo_largelandmine,99)
        endif
        if never then
            ammoarea(ammo_ai_mortar,5)
        endif
    )";
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m);
    w.step(0, p, e);
    assert(!w.unsupported && w.fired == 1 && w.strikes.size() == 1);
    m.script = "if never then\nammoarea(ammo_ai_mortar,5)\nendif";
    WacRuntime clean(m);
    clean.step(0, p, e);
    assert(clean.strikes.size() == 1 && clean.strikes[0].x == w.strikes[0].x &&
           clean.strikes[0].y == w.strikes[0].y);
    w.step(1, p, e);
    assert(w.strikes.empty());
    m.areas.push_back(m.areas[0]);
    WacRuntime ambiguous(m);
    ambiguous.step(0, p, e);
    assert(!ambiguous.fired && ambiguous.strikes.empty());
}

static void artilleryScripts(const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m);
    if (m.code == "BH19") {
        // Each empty IF begins one Little Bird pass. Keep simultaneous strikes.
        const std::vector<std::vector<int>> offsets{
            {1, 2, 3, 4}, {1, 3, 5, 7, 9, 11}, {1, 2, 2, 4}, {1, 2, 4, 4, 4, 5}};
        int target = 0;
        for (int pass = 0; pass < 4; ++pass) {
            e.variables[1] = pass + 1;
            w.step(pass ? 15 : 14, p, e);
            assert(w.strikes.size() == offsets[pass].size());
            for (size_t i = 0; i < w.strikes.size(); ++i) {
                const auto &s = w.strikes[i];
                ++target;
                auto marker =
                    std::find_if(m.objects.begin(), m.objects.end(), [&](const Object &o) {
                        return o.type == 6088 && o.waypoint == target;
                    });
                assert(marker != m.objects.end() && s.target == target &&
                       s.kind == WacRuntime::Strike::LargeMine);
                assert(s.x == marker->x && s.y == marker->y && s.z == marker->z &&
                       s.time == 15 * pass + offsets[pass][i]);
            }
        }
        w.step(40, p, e);
        assert(target == 20 && w.strikes.empty());
        return;
    }
    if (m.code == "BH14") {
        p.x = -925;
        p.y = 1470;
        w.step(1, p, e);
        assert(e.variables.at(3) == 1 && w.strikes.size() == 4);
        for (int i = 0; i < 4; ++i)
            assert(w.strikes[i].target == 3 + i % 2 && w.strikes[i].time == i / 2);
    } else if (m.code == "BH18") {
        // Test the fog latch independently of the spawn artillery timeline.
        EventRuntime exit(m);
        WacRuntime ramp(m);
        ramp.step(0, p, exit);
        assert(exit.variables.at(50) == 35);
        auto doorway = p;
        for (auto &a : m.areas)
            if (a[0] == 50) {
                doorway.x = (double(a[1]) + a[2]) / 131072;
                doorway.y = (double(a[3]) + a[4]) / 131072;
            }
        ramp.step(1, doorway, exit);
        assert(exit.variables.at(51) == 1 && ramp.weather.fogDistance == 35);
        ramp.step(57, p, exit);
        assert(exit.variables.at(51) == 2 && exit.variables.at(50) == 151);
        ramp.step(300, p, exit);
        assert(exit.variables.at(50) == 151 && ramp.weather.fogDistance == 149);
        w.step(25, p, e);
        int times[] = {2, 4, 7, 12, 19};
        assert(w.strikes.size() == 5);
        for (int i = 0; i < 5; ++i)
            assert(w.strikes[i].time == times[i] &&
                   w.strikes[i].target == (i == 0 || i == 2 ? 40 : 41));
    } else if (m.code == "BH17") {
        e.variables[98] = 1;
        w.step(60, p, e);
        assert(!w.strikes.empty());
        double last = 0;
        for (auto &s : w.strikes) {
            assert(s.target == 3 && s.time >= last + 4);
            last = s.time;
        }
    }
    for (auto &s : w.strikes) {
        auto area =
            std::find_if(m.areas.begin(), m.areas.end(), [&](auto &a) { return a[0] == s.target; });
        assert(s.kind == WacRuntime::Strike::Mortar && area != m.areas.end() && contains(*area, s));
    }
}

static void grenadeScripts(const Mission &m) {
    using Strike = WacRuntime::Strike;
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m);
    auto check = [&](int id, Strike::Kind kind, int time) {
        assert(w.strikes.size() == 1);
        const auto &s = w.strikes.front();
        assert(s.kind == kind && s.target == id && s.time == time);
        assert(std::any_of(m.objects.begin(), m.objects.end(), [&](const Object &o) {
            return o.type == 6088 && o.waypoint == id && s.x == o.x && s.y == o.y && s.z == o.z;
        }));
    };
    if (m.code == "BH15") {
        e.variables[1] = 99; // Missing target must leave the request intact.
        for (int id = 1; id <= 3; ++id) {
            e.variables[2] = id;
            w.step(id == 1 ? 0 : 1, p, e);
            check(id, Strike::Flashbang, id - 1);
            assert(e.variables.at(2) == 0 && e.variables.at(1) == 99);
        }
        e.variables[1] = 4;
        w.step(1, p, e);
        check(4, Strike::Flashbang, 3);
        assert(e.variables.at(1) == 0);
    } else {
        for (const auto &a : m.areas)
            if (a[0] == 12) {
                p.x = (double(a[1]) + a[2]) / 131072;
                p.y = (double(a[3]) + a[4]) / 131072;
            }
        w.step(5, p, e);
        assert(w.strikes.empty());
        w.step(1, p, e);
        check(15, Strike::Smoke, 6);
    }
    w.step(10, p, e);
    assert(w.strikes.empty());
}

static void radioFollowup(const std::filesystem::path &root, const Mission &m) {
    Player p(m.start);
    EventRuntime e(m);
    WacRuntime w(m, root);
    // Inject the BMS input only. The original WAC must resolve both clips
    // and wait for Chain and WaveReady before issuing the second request.
    assert(e.implemented.at(30));
    e.triggered.at(30) = true;
    w.step(0, p, e);
    assert(w.audio.size() == 1 && w.audio.front().target == 3062);
    auto first = w.audio.front();
    assert(first.bytes && first.duration > 0 && first.duration < 1);
    w.step(.5, p, e);
    assert(w.audio.empty());
    w.step(.5, p, e);
    assert(w.audio.size() == 1);
    const auto &reply = w.audio.front();
    assert(reply.command == "ssnradio" && reply.target == 3063 && reply.time == 1);
    assert(reply.bytes && reply.duration > 0 && reply.sound == "dltB407.wav");
    w.step(4, p, e);
    assert(w.audio.empty());
}

static void dialoguePreflight() {
    Mission m;
    m.events = {{{}, {{0, 35, 0, 1, 1, -1, -1, 0}}},
                {{}, {{0, 8, 0, -1, -1, -1, -1, 0}}}};
    auto valid = [&](std::string condition, std::string command) {
        m.script = "if " + condition + " then\n" + command + "\nendif\n";
        EventRuntime events(m);
        return events.implemented[1] && WacRuntime::validatedEffects(m, events);
    };
    m.objects.resize(1);
    m.objects[0].id = 58;
    m.objects[0].model = "H_BHawk";
    m.actorStart = 1;
    assert(valid("meride(58)", "set seatbelt 1"));
    assert(!valid("meride(59)", "set seatbelt 1"));
    assert(!valid("meride(58)", "set seatbelt v2"));
    assert(!valid("meride(58)", "set seatbelt 2"));
    assert(!valid("area(999)", "set seatbelt 0"));
    m.objects[0].model.clear();
    assert(!valid("meride(58)", "set seatbelt 1"));
    const std::string radio = "ssnradio(10000, \"test.wav\")";
    assert(valid("waveready() and event(0)", radio));
    assert(valid("eq(v4,1)", "text \"Warning\"\nset v4, 0"));
    assert(!valid("event(2)", radio));
    assert(!valid("previous()", radio));
    assert(!valid("ssnalive(123)", radio));
    assert(!valid("never()", "ssnwave(123, \"test.wav\", 50)"));
    assert(!valid("never()", "ssnwave(10000, \"test.wav\", 0)"));
    assert(!valid("never()", "ssnwave(10000, \"test.wav\", v1)"));
    assert(!valid("never()", "ssnradio(10000, \"../test.wav\")"));
    assert(!valid("eq(v4,1)", "set v5, 0"));
    assert(!valid("eq(v4,1)", "set v4, 2"));
    assert(!valid("eq(v4,1)", "text \"Warning\"\nelse\nset v4, 0"));
}

static void harborDialogue(const std::filesystem::path &root, const Mission &m) {
    EventRuntime events(m);
    assert(!events.unsupported && events.implemented[15] && events.implemented[19]);
    Player player(m.start);
    WacRuntime w(m, root);
    // Force the input latches to exercise every recorded line without playing the mission.
    events.variables[4] = 1;
    w.step(0, player, events);
    assert(events.variables.at(4) == 0 && !w.message.empty());
    assert(w.audio.size() == 1 && w.audio.front().target == 67 && w.audio.front().bytes);
    std::fill(events.triggered.begin(), events.triggered.end(), true);
    w.step(1200, player, events);
    std::cout << "TS01 voice requests " << w.audio.size() << std::endl;
    assert(w.audio.size() == 70);
    double ready = 0;
    for (const auto &request : w.audio) {
        assert(request.bytes && request.duration > 0 && request.time >= ready);
        ready = request.time + request.duration;
    }
}

static void alleyScript(const Mission &m) {
    // Controlled WAC inputs. These do not simulate the convoy.
    for (int pickup : {4564, 4565}) {
        EventRuntime e(m);
        assert(!e.unsupported && e.implemented[114] && e.implemented[124]);
        Player p(m.start);
        WacRuntime w(m);
        p.carrier = 261;
        e.variables[79] = 1;
        w.step(0, p, e);
        assert(w.seatbelt == 1 && e.variables.at(68) == 0);
        p.carrier = 0;
        e.variables[79] = 0;
        for (int id : {3, 4, 5, 55, 56})
            e.variables[id] = 1;
        w.step(1, p, e);
        assert(!w.seatbelt && e.variables.at(68) == 1 && !e.variables[69]);
        assert(w.audio.size() == 5);
        size_t n = 0;
        for (int id : {40, 20, 21, 80, 81}) {
            const auto &request = w.audio[n++];
            assert(request.command == "sound2tgt" && request.target == id);
        }
        p.carrier = pickup;
        w.step(5, p, e);
        assert(e.variables.at(69) == 1 && w.audio.size() == 1);
        assert(w.audio.front().command == "ss2ssn" && w.audio.front().target == 261);
        p.carrier = 0;
        w.step(1, p, e);
        assert(e.variables.at(69) == 1 && w.audio.empty());
    }
    for (auto extra : {"if past 1 then\nss2ssn ss_HUMVEE_START, 9999\nendif",
                       "if meride 261 then\nset v69 2\nendif",
                       "if never and ssndead 1766 then\nset v69 1\nendif",
                       "if eq v79 1 then\nset seatbelt 1\nelse\nset seatbelt 2\nendif",
                       "if never then\nammo2tgt ammo_ai_mortar, 20\nendif"}) {
        auto bad = m;
        bad.script += "\n" + std::string(extra) + "\n";
        assert(!EventRuntime(bad).implemented[114]);
    }
}

static void retail(const std::filesystem::path &root) {
    for (const auto &code : catalog(root)) {
        auto mission = load(root, code);
        if (code == "BH14" || code == "BH17" || code == "BH18" || code == "BH19")
            artilleryScripts(mission);
        if (code == "BH15" || code == "BH17")
            grenadeScripts(mission);
        if (code == "BH04")
            alleyScript(mission);
        if (code == "BH03")
            movementTests(mission);
        if (code == "BH01" || code == "BH02" || code == "BH11" || code == "TS09")
            retailPassengers(mission);
        if (code == "BH14" || code == "BH17" || code == "TS10")
            retailActions(root, mission);
        if (code == "BH01" || code == "BH10" || code == "BH15" || code == "BH20" ||
            code == "TS02" || code == "TS09")
            retailEffects(root, mission);
        if (code == "BH10")
            radioFollowup(root, mission);
        if (code == "TS01")
            harborDialogue(root, mission);
        if (code == "TS03")
            jungleDialogue(root, mission);
        if (code == "TS04")
            retailDialogue(root, mission);
        Player player(mission.start);
        EventRuntime events(mission);
        WacRuntime w(mission);
        events.step(0, player);
        w.weather.sky = {108, 108, 108};
        w.weather.fog = {28, 28, 28};
        if (code == "BH01")
            events.variables[10] = 1;
        if (code == "TS03")
            events.variables[4] = 1;
        if (code == "BH03") {
            // Supply the three inputs used by the nested boat assignment.
            events.variables[9] = 71;
            events.variables[10] = 72;
            events.variables[11] = 73;
        }
        w.step(0, player, events);
        if (code == "BH00")
            assert(!w.fired && !w.unsupported);
        if (code == "BH01")
            assert(w.seatbelt == 1);
        if (code == "TS08") {
            // The unmodified initialization rule supplies event(0) for
            // the WAC's one-shot weather block without injected inputs.
            assert(events.triggered[0] && w.weather.fogType == 2);
            using Color = WacRuntime::Color;
            assert((w.weather.sky == Color{25, 50, 75}));
            assert((w.weather.ground == Color{1, 1, 1}));
            assert((w.weather.cloud == Color{15, 31, 47}));
            assert((w.weather.skyFog == Color{15, 31, 47}));
            assert((w.weather.fog == Color{5, 15, 25}));
        }
        if (code == "BH13") {
            auto box = std::find_if(mission.areas.begin(), mission.areas.end(), [](auto &a) { return a[0] == 2; });
            assert(box != mission.areas.end() && !w.unsupported);
            auto visitor = player;
            visitor.x = (double((*box)[1]) + (*box)[2]) / 131072;
            visitor.y = (double((*box)[3]) + (*box)[4]) / 131072;
            EventRuntime visit(mission);
            WacRuntime locations(mission);
            locations.step(0, visitor, visit);
            assert(visit.variables[1] == 1 && !visit.variables[2]);
        }
        if (code == "BH19")
            assert(w.weather.fogDistance == 270 && w.weather.fogType == 3 &&
                   w.weather.skyHeight == 42);
        if (code == "TS03")
            assert(w.message == "Exiting Mission Area" && events.variables.at(4) == 0);
        w.step(1, player, events);
        if (code == "BH01")
            assert(!w.audio.empty() && w.audio.front().target == 1);
        w.step(1, player, events);
        if (code == "BH03")
            assert(events.variables.at(2) == 71 && events.variables.at(3) == 73 &&
                   events.variables.at(4) == 72);
        if (code == "BH00") {
            assert(w.fired == 1 && w.weather.fogType == 2 && w.weather.sky[0] == 108);
            w.step(450, player, events);
            assert(std::abs(w.weather.sky[0] - 58) < .001 &&
                   std::abs(w.weather.fog[0] - 20.5) < .001);
            w.step(750, player, events);
            assert(w.fired == 1 && w.weather.sky[0] == 8 && w.weather.fog[0] == 8);
        }
        std::cout << code << " WAC blocks " << w.blockCount() << '\n';
        std::cout << code << " WAC firings " << w.fired << ", disabled blocks " << w.unsupported
                  << '\n';
    }
}

int main(int argc, char **argv) {
    for (auto invalid : {R"(ssnradio(0),"ok.wav"))", R"(ssnradio(1),"../voice.wav"))",
                         R"(ssnradio(1),"ok.wav",2))", R"(ssnradio(1),ok.wav))"}) {
        Mission m;
        m.script = std::string("if never then\n") + invalid + "\nendif";
        assert(WacRuntime(m).unsupported == 1);
    }
    dialoguePreflight();
    artilleryRollback();
    passengerTests();
    effectTests();
    weatherChannelTests();
    locationTests();
    scriptTests();
    unitTests();
    dialogueTests();
    if (argc == 2)
        retail(argv[1]);
}
