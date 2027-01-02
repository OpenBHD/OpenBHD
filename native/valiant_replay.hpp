#pragma once
#include "replay_combat.hpp"
#include "valiant_route.hpp"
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
    auto walk = [&](const auto &route, double radius = .8) {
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
    walk(valiant::intersection);
    defend(30);
    walk(valiant::firstRescue);
    assert(events.triggered.at(18) && events.completed.at(0) && !events.triggered.at(22));
    const int first = tick;
    defend(160);
    rescued(125);
    assert(events.triggered.at(22) && events.variables.at(99) == 1);

    // Cross the streets to the south entrance of the second building.
    walk(valiant::approach);
    defend(62);
    walk(valiant::entrance);
    // The trigger is upstairs. Check the landing before taking the second flight.
    assert(!events.latched(54) && p.z < 36);
    walk(valiant::lowerStairs, .32);
    assert(p.z > 37 && p.z < 38);
    walk(valiant::upperStairs, .32);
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
    walk(valiant::descent, .32);
    assert(p.z < 36);
    walk(valiant::ammunition);
    // Collect ammunition before crossing the reinforcement route.
    assert(events.triggered.at(68) && s.rifle.reserve > 250);
    walk(valiant::crossing);
    defend(8);
    walk(valiant::thirdRescue);
    defend(50);
    assert(events.triggered.at(86) && events.completed.at(2) && events.variables.at(99) == 3);
    rescued(122);
    assert(events.triggered.at(87) && events.triggered.at(88));
    const int third = tick;

    // Reload behind cover before turning into the street below the rooftops.
    walk(valiant::corner);
    reloadBelow = 11;
    walk(valiant::cover);
    highAim = true;
    walk(valiant::rooftops);
    assert(events.triggered.at(89) && events.triggered.at(96) && events.triggered.at(97));
    range = 25;
    walk(valiant::house);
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
    walk(valiant::resupply);
    assert(s.rifle.reserve > 250);
    range = 160;
    // Cover the road from the resupply doorway before crossing the intersection.
    defend(70);
    walk(valiant::counterattack);
    assert(events.triggered.at(113) && events.triggered.at(114) && !events.triggered.at(115));

    // Turn into the cross street to engage group 14 before entering the pickup zone.
    walk(valiant::street);
    assert(events.triggered.at(115) && !events.triggered.at(117));
    walk(valiant::extraction);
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
