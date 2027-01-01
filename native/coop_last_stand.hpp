#pragma once
#include "coop.hpp"
#include "last_stand_replay.hpp"

namespace bhd::qa {
class LastStandPeer {
    size_t next = 0;
    int elapsed = 0;
    bool equipment = false, restore = false, prone = false;

  public:
    size_t marker() const { return next + 1; }
    bool arrived() const { return next == std::size(last_stand::route); }

    coop::Input controls(coop::Match &match) {
        using namespace last_stand;
        const auto &game = match.players[match.local];
        const auto &p = game.player;
        coop::Input input;
        // Let the guest lead by 1.5 seconds so the pair cross under separate fire.
        if (match.count == 2 && match.local == 0 && match.tick < 15)
            return input;
        if (game.ended())
            return input;
        auto action = [&](Action a) { match.actions |= 1u << int(a); };
        if (restore) {
            action(Action::Primary);
            restore = false;
        }
        while (!arrived()) {
            const auto &target = route[next];
            // When blocked, back out, move to the other side of the
            // street and try the approach again.
            if (target.order == Order::Corner && elapsed >= 60 && (elapsed - 60) % 50 < 12) {
                int attempt = (elapsed - 60) / 50;
                double yaw = std::atan2(target.x - p.x, target.y - p.y) * 57.2957795;
                input.heading = yaw + ((elapsed++ - 60) % 50 < 4 ? 180 : attempt % 2 ? 90 : -90);
                input.f = 1;
                return input;
            }
            // Walk round the obstruction at the ammunition turn.
            if (target.order == Order::Bend && elapsed >= 48 && elapsed < 63) {
                input.f = 1;
                input.heading = elapsed++ < 55 ? 90 : 0;
                return input;
            }
            if (!equipment && (target.order == Order::Plant || target.order == Order::Detonate)) {
                equipment = true;
                unsigned lead = 0;
                while (lead + 1 < match.count && !match.players[lead].player.alive)
                    ++lead;
                if (match.local == lead) {
                    action(target.order == Order::Plant ? Action::Charge : Action::Detonator);
                    action(Action::Use);
                    restore = true;
                    input.heading = 180;
                    input.pitch = -8;
                    return input;
                }
            }
            if (std::hypot(target.x - p.x, target.y - p.y) < .85) {
                ++next;
                elapsed = 0;
                equipment = false;
                continue;
            }
            auto [frame, reload] = steer(game, match.map, target, elapsed++);
            if (reload)
                action(Action::Reload);
            input.heading = frame.heading;
            input.pitch = frame.pitch;
            input.f = frame.forward;
            input.s = frame.right;
            input.held = frame.held;
            input.sight = frame.sight;
            return input;
        }
        if (!prone) {
            action(Action::Prone);
            prone = true;
        }
        return input;
    }
};
} // namespace bhd::qa
