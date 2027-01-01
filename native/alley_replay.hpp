#pragma once
#include "session.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Start just the original gunship route. Isolate the waypoint orders
// from the convoy ambush by disabling enemy sight and other scripts.
inline void alleyGunRun(const std::filesystem::path &root, Mission m, const Terrain &t) {
    EventRuntime original(m);
    assert(original.implemented[51] && original.implemented[52]);
    for (auto &o : m.objects)
        if (o.team == 2)
            o.attributes |= 1;
    m.events = {m.events[5], m.events[51], m.events[52]};
    m.events[0].triggers.clear();
    m.events[0].delay = 0;
    m.script.clear();
    Session game;
    game.begin(root, m, t, false);
    const auto &events = game.scene.missionEvents();
    int start = 0, stop = 0, salvos = 0;
    for (int tick = 1; tick <= 2000 && (!stop || tick <= stop + 10); ++tick) {
        auto gun = events.life.find(623);
        assert(gun && game.player.alive);
        bool firing = gun->firing;
        game.apply(t, game.input(Action::Frame, .1));
        if (!start && events.triggered[1]) {
            start = tick;
            assert(events.triggered[0] && gun->firing && gun->firingAngle == -4);
            assert(gun->exclusive && gun->targetGroup == 29);
            assert(!events.life.alive(4237) && !events.life.alive(4240));
            assert(events.life.alive(4576));
        }
        if (!stop && events.triggered[2]) {
            stop = tick;
            assert(!gun->firing && !events.life.alive(4576));
        }
        for (const auto &shot : game.scene.shots())
            if (shot.id == 623) {
                assert(firing && shot.type == 1232);
                ++salvos;
            }
    }
    assert(start && stop > start && stop - start >= 19 && stop - start <= 20);
    assert(salvos >= 24 && salvos <= 25);
    std::cout << "BH04 gun run " << start << " to " << stop << " salvos " << salvos << std::endl;
}
} // namespace bhd::qa
