#pragma once
#include "coop.hpp"
#include "radio_replay.hpp"

namespace bhd::qa {
class RadioPeer {
    radio::Controller controller;
    bool restore = false;

  public:
    size_t marker() const { return controller.marker(); }

    coop::Input controls(coop::Match &match) {
        const auto &me = match.players[match.local];
        coop::Input input;
        if (me.ended()) return input;
        auto action = [&](Action a) { match.actions |= 1u << int(a); };
        if (restore) {
            action(Action::Primary);
            restore = false;
        }
        auto [frame, reload] = controller.step(me, match.map, match.count == 3);
        if (frame.action == Action::Frame) {
            input.heading = frame.heading;
            input.pitch = frame.pitch;
            input.f = frame.forward;
            input.s = frame.right;
            input.held = frame.held;
            input.sight = frame.sight;
            if (reload) action(Action::Reload);
        } else {
            // The shared scene has one demolition inventory. Let the first
            // surviving player handle the charge while the others wait.
            unsigned lead = 0;
            while (lead < match.count && !match.players[lead].player.alive) ++lead;
            if (match.local == lead) {
                action(frame.action);
                action(Action::Use);
                input.heading = 270;
                input.pitch = -8;
                restore = true;
            }
        }
        return input;
    }
};
} // namespace bhd::qa
