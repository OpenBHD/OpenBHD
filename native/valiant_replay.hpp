#pragma once
#include "replay_combat.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Controlled visit to area 16. Let the original patrol and attachment
// commands move soldier 41 from his starting position to the truck.
inline void valiantGunner(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session s;
    s.begin(root, m, t, false);
    s.player.x = 580;
    s.player.y = -2360;
    s.player.z = 35;
    const auto &events = s.scene.missionEvents();
    for (int i = 0; i < 50 && !events.triggered.at(88); ++i)
        s.apply(t, s.input(Action::Frame, .1));
    assert(events.triggered.at(87) && events.triggered.at(88));
    s.apply(t, s.input(Action::Frame, .1));
    const auto &objects = s.scene.positions();
    auto actor = std::find_if(objects.begin(), objects.end(), [](const Object &o) { return o.id == 41; });
    assert(actor != objects.end() && events.life.alive(actor->id));
    assert(std::hypot(actor->x - 570.97, actor->y + 2421.15, actor->z - 35.615) < .02);

    // Duplicate the patrol with a second arrival one metre behind the first.
    // Its waypoint must latch, but the occupied gun cannot change hands.
    Mission occupied = m;
    auto second = m.objects.at(size_t(actor - objects.begin()));
    second.id = 5900;
    second.x -= 1;
    occupied.objects.push_back(second);
    auto route = m.events.at(87);
    for (auto &action : route.actions)
        action[3] = second.id;
    occupied.events.push_back(route);
    auto claim = m.events.at(88);
    claim.triggers.front()[3] = claim.actions.front()[3] = second.id;
    occupied.events.push_back(claim);
    Session pair;
    pair.begin(root, occupied, t, false);
    pair.player.x = 580;
    pair.player.y = -2360;
    pair.player.z = 35;
    for (int i = 0; i < 44; ++i)
        pair.apply(t, pair.input(Action::Frame, .1));
    const auto &contest = pair.scene.missionEvents();
    assert(contest.triggered.at(88) && contest.latched(occupied.events.size() - 1));
    assert(contest.life.alive(second.id) && !contest.triggered.back());
}

inline void valiantRescue(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session s;
    s.begin(root, m, t, false);
    const auto &p = s.player;
    const auto &events = s.scene.missionEvents();
    int tick = 0;
    int reloadBelow = 5;
    double range = 160;
    bool highAim = false;
    auto frame = [&](double heading, bool run) {
        auto c = combatFrame(s, m.actorStart, heading, run, true, range, &t, highAim);
        if (c.held)
            c.pressed = !s.rifle.cooldown;
        else
            c.pitch = 0;
        if (!s.rifle.magazine || (!c.held && s.rifle.magazine < reloadBelow))
            s.apply(t, s.input(Action::Reload));
        s.apply(t, c);
        ++tick;
    };
    auto walk = [&](std::initializer_list<std::pair<double, double>> route, double radius = .8) {
        for (auto [x, y] : route) {
            const int deadline = tick + 180;
            while (!s.ended() && tick < deadline && std::hypot(x - p.x, y - p.y) >= radius)
                frame(std::atan2(x - p.x, y - p.y) * 57.2957795, true);
            assert(!s.ended() && tick < deadline);
        }
    };
    auto defend = [&](int frames) {
        for (int i = 0; i < frames && !s.ended(); ++i)
            frame(p.heading, false);
        assert(!s.ended());
    };
    auto rescued = [&](int id) {
        const auto *soldier = events.life.find(id);
        assert(soldier && !soldier->dead && soldier->group == 1 && soldier->team == 1);
    };

    // Stop at the southern intersection to clear the approach to area 6.
    walk({{902.67, -2390}, {902.67, -2418.5}, {902, -2419.17}, {899.67, -2419.33},
          {891.17, -2419}, {871.17, -2417.17}, {866.5, -2411.17}, {860.83, -2407.83}});
    defend(30);
    walk({{859.17, -2407.83}, {855.67, -2401.83}, {855.33, -2395.17}, {846.83, -2387.5},
          {845.83, -2382.67}, {845.5, -2370.5}, {844.17, -2368.83}, {842.17, -2368.83}});
    assert(events.triggered.at(18) && events.completed.at(0) && !events.triggered.at(22));
    const int first = tick;
    defend(160);
    rescued(125);
    assert(events.triggered.at(22) && events.variables.at(99) == 1);

    // Cross the streets to the south entrance of the second building.
    walk({{840.83, -2370.5}, {840.67, -2374}, {839.83, -2375.5}, {830.83, -2377.33},
          {830.33, -2377.83}, {829, -2377.83}, {827.67, -2377.5}, {827.5, -2377.33},
          {823.33, -2363.33}, {806.67, -2346.67}, {805.33, -2330.33}, {798.33, -2326.17},
          {797.17, -2326}, {796.33, -2325.67}, {785.83, -2292.33}, {773.67, -2280.17},
          {771.33, -2272.83}, {771.17, -2269.67}, {771.33, -2259.5}, {769.33, -2257.67},
          {764.5, -2257.67}, {761.67, -2238.83}, {751, -2228.17}, {746.67, -2228.17},
          {746.33, -2227.83}, {741.5, -2210.83}});
    defend(62);
    walk({{737.33, -2206.67}, {737.83, -2180.5},
          {740.67, -2177.67}, {742.45, -2172}});
    // The trigger is upstairs. Check the landing before taking the second flight.
    assert(!events.latched(54) && p.z < 36);
    walk({{745, -2172}, {745, -2175.6}}, .32);
    assert(p.z > 37 && p.z < 38);
    walk({{747, -2175.6}, {747, -2169}, {743.5, -2165}, {743.5, -2163.67}, {745.5, -2159.17}}, .32);
    assert(p.z >= 40 && !events.triggered.at(54));
    const int upstairs = tick;
    defend(30);
    assert(events.latched(54) && !events.triggered.at(54));
    defend(130);
    assert(events.triggered.at(54) && events.completed.at(1) && events.triggered.at(55));
    assert(events.variables.at(99) == 2);
    rescued(123);
    rescued(124);

    // Descend the same stairwell and approach the third rescue along the side street.
    walk({{743.5, -2163.67}, {743.5, -2165}, {747, -2169}, {747, -2175.6},
          {745, -2175.6}, {745, -2172}, {742.45, -2172}, {740.3, -2178}}, .32);
    assert(p.z < 36);
    walk({{710, -2206.33}, {709.5, -2206.33}, {709.17, -2206.83}, {709.17, -2207.33},
          {697, -2220}, {694.67, -2281.33}, {694.17, -2284.33}, {692.83, -2286.5},
          {685, -2289.17}, {668.17, -2292.5}, {667.33, -2292.5}, {654, -2290.17},
          {651, -2290.17}, {647.5, -2286}, {641.33, -2283.17}, {629, -2275.83},
          {629, -2271.83}, {631.83, -2270.17}, {637.17, -2270.17}, {642.83, -2269.67},
          {645, -2267.83}});
    // Collect ammunition before crossing the reinforcement route.
    assert(events.triggered.at(68) && s.rifle.reserve > 250);
    walk({{642.83, -2269.67}, {629.17, -2271.67}, {630.17, -2331.33}, {632.17, -2333.33},
          {632.83, -2346.33}});
    defend(8);
    walk({{631.83, -2346.67}, {627.33, -2347},
          {611.17, -2346.17}, {607.33, -2343.17}, {607, -2332}, {604.83, -2330.17},
          {603, -2312.33}, {604.83, -2330.17}, {607, -2332}, {607, -2343.33},
          {603.5, -2371.17}, {599.67, -2384.83}, {599.5, -2385.17}, {598.67, -2386},
          {597.83, -2386.33}, {596.5, -2386.67}, {593.5, -2386.5}, {591.33, -2384.33},
          {589.17, -2384.33}, {588.67, -2385.17}, {588.67, -2386.17}, {588.5, -2386.33},
          {585.5, -2386.33}});
    defend(50);
    assert(events.triggered.at(86) && events.completed.at(2) && events.variables.at(99) == 3);
    rescued(122);
    assert(events.triggered.at(87) && events.triggered.at(88));
    const int third = tick;

    // Reload behind cover before turning into the street below the rooftops.
    walk({{586, -2386.33}, {581.67, -2386.33}, {581.5, -2386.17}, {581, -2384.5},
          {580.83, -2384.33}, {579, -2384.33}, {565.17, -2398.33}});
    reloadBelow = 11;
    walk({{565.17, -2408.5}, {564.17, -2409.33}, {563.67, -2409.5}});
    highAim = true;
    walk({{552.17, -2409.67}, {551.17, -2410.67}, {549.5, -2410.67}, {548.5, -2409.67},
          {545.5, -2409.83}, {542.83, -2411}, {533, -2364.83}, {530.17, -2342.5},
          {530, -2342.33}, {526.33, -2342.33}, {521.17, -2335.17}, {521, -2334}});
    assert(events.triggered.at(89) && events.triggered.at(96) && events.triggered.at(97));
    range = 25;
    walk({{518, -2309}, {518, -2299}, {518, -2293.68}, {523, -2293.68}});
    assert(events.triggered.at(102) && events.triggered.at(104) && events.latched(105) && !events.triggered.at(105));
    assert(events.life.alive(119) && events.variables.at(99) == 3);
    range = 40;
    defend(100);
    assert(events.triggered.at(105) && events.triggered.at(106) && events.completed.at(3));
    assert(events.variables.at(99) == 4 && !events.triggered.at(119));
    rescued(119);
    const int fourth = tick;
    // Resupply inside, then return through the open door.
    defend(20);
    walk({{526.7, -2295.4}, {522, -2293.65}, {518, -2293.65}});
    assert(s.rifle.reserve > 250);
    range = 160;
    walk({{490, -2293.83}, {478, -2286}, {454.5, -2262.5}, {454.33, -2262.5},
          {445, -2255.17}, {444.67, -2254.83}, {444.67, -2253.33}, {446.17, -2251.83},
          {447.17, -2251.83}, {448, -2252.67}, {449.17, -2254.5}, {451.17, -2256.17},
          {455.67, -2259.5}, {456.67, -2259.5}, {457.83, -2258.17}, {465, -2249.33},
          {465.67, -2248.67}, {466.83, -2248.67}, {467.33, -2249.17}, {469.33, -2250.67},
          {469.67, -2250.83}, {470.67, -2250.83}, {471.33, -2250.17}, {475.5, -2244.83}});
    assert(events.triggered.at(113) && events.triggered.at(114) && !events.triggered.at(115));

    // Turn into the cross street to engage group 14 before entering the pickup zone.
    walk({{476, -2251}, {482, -2244}, {476, -2251}, {475.5, -2244.83},
          {475.83, -2244.17}, {475.83, -2243.33}, {471.5, -2239.67}, {470, -2239.67},
          {469.33, -2240.33}, {468.33, -2240.33}, {468.17, -2240.17}, {468, -2240.17},
          {467.83, -2240}});
    assert(events.triggered.at(115) && !events.triggered.at(117));
    walk({{460, -2226}});
    assert(events.triggered.at(117) && !events.triggered.at(119));
    for (int i = 0; i < 60 && !s.ended(); ++i)
        frame(p.heading, false);
    assert(events.triggered.at(118) && events.triggered.at(119));
    assert(events.result == EventRuntime::Result::BlueWin && p.alive);
    std::cout << "BH17 first stop " << first << " upstairs " << upstairs << " third rescue "
              << third << " fourth rescue " << fourth << " extraction " << tick
              << " health " << p.health << std::endl;
}
} // namespace bhd::qa
