#pragma once
#include "session.hpp"
#include <algorithm>
#include <cassert>

namespace bhd::qa {
// Keep the original bridge, wreck and supplies. Separate charge placement
// from the approach, firefight and evacuation. This isn't a mission replay.
inline void arrestDemolition(const std::filesystem::path &root, Mission m, const Terrain &t) {
    for (auto &o : m.objects) {
        if (o.id == 58)
            o.id = 9900;
        if (o.team == 2)
            o.attributes |= 1;
    }
    m.start.stance = 0;
    auto target = [&](int id) -> const Object & {
        auto it = std::find_if(m.objects.begin(), m.objects.end(),
                               [id](const Object &o) { return o.id == id; });
        assert(it != m.objects.end());
        return *it;
    };
    for (bool protectedSpan : {false, true}) {
        Scene scene;
        scene.load(root, m, t);
        Player player(m.start);
        const auto &events = scene.missionEvents();
        auto retreat = [&] {
            player.x = 80;
            player.y = -909;
            player.z = t.surface(player.x, player.y);
            for (int i = 0; i < 9; ++i)
                scene.move(player, t, .1, 0, 0, 0);
        };
        auto plant = [&](const Object &obj, double height) {
            player.x = obj.x - 2.6;
            player.y = obj.y;
            player.z = height;
            player.heading = 90;
            assert(scene.select(player, Scene::Slot::Charge));
            assert(scene.useEquipment(t, player, -8));
            retreat();
            assert(scene.select(player, Scene::Slot::Detonator));
            assert(scene.useEquipment(t, player, 0));
            retreat();
            assert(player.alive);
        };
        retreat();
        // Centre the player's feet in the gap between two west span planks.
        auto stand = [&] {
            player.x = 363.1;
            player.y = -826;
            player.z = 25.9;
            for (int frame = 0; frame < 15; ++frame)
                scene.move(player, t, .1, 0, 0, 0);
            return player.z;
        };
        assert(stand() > 25.5);
        for (int hz : {10, 20, 40}) {
            player.x = 362.1;
            player.y = -826;
            player.z = 26.;
            player.heading = 90;
            for (int frame = 0; frame < hz; ++frame) {
                scene.move(player, t, 1. / hz, 1, 0, 0);
                assert(player.z > 24.5);
            }
            assert(player.x > 366.9);
        }
        retreat();
        assert(scene.charges() == 2 && !events.completed[6]);
        const auto &wreck = target(2209);
        plant(wreck, t.height(wreck.x - 2.6, wreck.y));
        assert(!scene.health(2209) && events.triggered[38] && events.completed[6]);
        assert(scene.health(1429) == 100 && scene.health(1430) == 100);
        // Standing on the deck about 19 m above the model origin.
        plant(target(protectedSpan ? 1430 : 1429), 25.6);
        assert(scene.health(1430) == 100 && !scene.charges());
        assert(scene.health(1429) == (protectedSpan ? 100 : 0));
        double height = stand();
        assert(protectedSpan ? height > 25.5 : height < 20);
        // Destroying the span alone must not skip the two enemy groups.
        assert(!events.triggered[8] && !events.completed[4]);
    }
}
} // namespace bhd::qa
