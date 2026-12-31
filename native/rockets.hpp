#pragma once
#include "raster.hpp"

namespace bhd {
// Only the ordinary RPG soldier. The guided variants have different AI.
// Lifetime and damage are provisional gameplay values.
class Rockets {
    struct Round {
        int source;
        Vertex position, direction;
        double remaining;
    };
    std::vector<Round> live;
    double velocity;

  public:
    static constexpr int soldier = 1698;
    // BH00 fixed targets, retail 1.4.0.20. The interval includes
    // lowering and raising the weapon and waiting for another shot.
    static constexpr double interval = 24., legacyInterval = 5.;
    // A 37 m crossing took about 15 frames at 20 fps. Preserve
    // the faster flight for journals recorded before calibration.
    static constexpr double speed = 50., reach = 480.;
    explicit Rockets(bool legacy = false) : velocity(legacy ? 90. : speed) {}
    static int damage(double distance) {
        if (!(distance >= 0 && distance < 5.))
            return 0;
        return int(150 * (1. - distance / 5.));
    }
    bool launch(int source, Vertex position, Vertex direction) {
        double length = std::sqrt(dot(direction, direction));
        if (source < 0 || live.size() >= 32 || !(length > 0) || !std::isfinite(length) ||
            !std::isfinite(dot(position, position)))
            return false;
        live.push_back({source, position, direction * (1. / length), reach});
        return true;
    }
    // Sweep the whole segment before committing the new position. A shot
    // already in flight survives loss of sight or the death of the shooter.
    template <class Cast, class Trail, class Blast>
    void step(double dt, Cast cast, Trail trail, Blast blast) {
        if (!(dt > 0) || !std::isfinite(dt))
            return;
        for (auto it = live.begin(); it != live.end();) {
            double length = std::min(it->remaining, velocity * dt);
            int hit = -1;
            auto before = it->position;
            double distance = cast(it->source, before, it->direction, length, hit);
            it->position = before + it->direction * distance;
            trail(before, it->position);
            it->remaining -= distance;
            if (distance < length) {
                blast(it->source, hit, it->position, it->direction);
                it = live.erase(it);
            } else if (it->remaining <= 0)
                it = live.erase(it);
            else
                ++it;
        }
    }
};
} // namespace bhd
