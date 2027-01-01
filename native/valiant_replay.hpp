#pragma once
#include "replay_combat.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
inline void valiantRescue(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session s;
    s.begin(root, m, t, false);
    const auto &p = s.player;
    const auto &events = s.scene.missionEvents();
    // Approach from the south. The wall directly west of spawn blocks a straight run.
    constexpr std::pair<double, double> approach[] = {
        {902.67, -2390}, {902.67, -2418.5}, {902, -2419.17}, {899.67, -2419.33},
        {891.17, -2419}, {871.17, -2417.17}, {866.5, -2411.17}, {860.83, -2407.83},
        {859.17, -2407.83}, {855.67, -2401.83}, {855.33, -2395.17}, {846.83, -2387.5},
        {845.83, -2382.67}, {845.5, -2370.5}, {844.17, -2368.83}, {842.17, -2368.83}};
    int tick = 0;
    auto frame = [&](double heading, bool run) {
        auto c = combatFrame(s, m.actorStart, heading, run, true, 160, &t);
        if (c.held)
            c.pressed = !s.rifle.cooldown;
        else
            c.pitch = 0;
        if (!s.rifle.magazine || (!c.held && s.rifle.magazine < 5))
            s.apply(t, s.input(Action::Reload));
        s.apply(t, c);
        ++tick;
    };
    for (auto [x, y] : approach) {
        while (!s.ended() && tick < 400 && std::hypot(x - p.x, y - p.y) >= .8)
            frame(std::atan2(x - p.x, y - p.y) * 57.2957795, true);
        assert(!s.ended() && tick < 400);
    }
    assert(events.triggered.at(18) && events.completed.at(0) && !events.triggered.at(22));
    const int rescue = tick;
    for (int i = 0; i < 160 && !s.ended(); ++i)
        frame(p.heading, false);
    const auto *soldier = events.life.find(125);
    assert(soldier && !soldier->dead && soldier->group == 1 && soldier->team == 1);
    assert(!s.ended() && events.triggered.at(22) && events.variables.at(99) == 1);
    std::cout << "BH17 first rescue tick " << rescue << " follow-up checked at " << tick << " health " << p.health << std::endl;
}
} // namespace bhd::qa
