#pragma once
#include "session.hpp"
#include <cassert>

namespace bhd::qa {
// Isolate blast damage from the convoy and ambush. Keep the garage and
// the original group protection order, moved to four seconds after spawn.
inline void alleyDemolition(const std::filesystem::path &root, Mission m, const Terrain &t) {
    auto unlock = m.events.at(108).actions.back();
    assert((unlock == Record{0, 3, 43, 56, 0, -1, -1, 0}));
    m.events = {{{}, {unlock}, 0, 0, 4 * 4194304}};
    m.script.clear();
    m.start.x = -487;
    m.start.y = 492.564;
    m.start.z = 35.202;
    for (auto &o : m.objects)
        if (o.team == 2)
            o.attributes |= 1;
    Session s;
    s.begin(root, m, t, false);
    const auto &e = s.scene.missionEvents();
    auto wait = [&] {
        for (int i = 0; i < 16; ++i)
            s.apply(t, s.input(Action::Frame, .1));
    };
    wait();
    for (bool protectedTarget : {true, false}) {
        auto &p = s.player;
        p.x = m.start.x;
        p.y = m.start.y;
        p.z = m.start.z;
        assert(e.life.indestructible(4214) == protectedTarget);
        auto c = s.input(Action::Charge);
        c.heading = -135;
        c.pitch = -10;
        assert(s.apply(t, c));
        assert(s.apply(t, s.input(Action::Use)));
        p.x = -477;
        p.y = 497.8;
        wait();
        assert(e.life.alive(4214));
        assert(s.apply(t, s.input(Action::Detonator)));
        assert(s.apply(t, s.input(Action::Use)));
        wait();
        assert(p.alive && e.life.alive(4214) == protectedTarget);
        for (int id : {2503, 2504, 4215, 4665})
            assert(e.life.alive(id));
    }
}
} // namespace bhd::qa
