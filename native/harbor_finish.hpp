#pragma once
#include "replay_combat.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// Replay with the original G3 and two charges. Each leg describes inputs
// to the same Session used for gameplay. Coordinates are steering targets.
inline void harborFinish(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Session game;
    game.begin(root, m, t, false);
    auto &p = game.player;
    const auto &events = game.scene.missionEvents();
    int tick = 0;
    for (; tick < 1050; ++tick) {
        if (tick == 660 && !game.apply(t, game.input(Action::Board)))
            throw std::runtime_error("TS01 helicopter exit failed");
        auto frame = game.input(Action::Frame, .1, tick >= 660 && tick < 697);
        frame.heading = 36;
        game.apply(t, frame);
    }

    enum Leg { Walk, Wait, Exit, Plant, Detonate };
    struct Step {
        double x, y;
        Leg leg = Walk;
    };
    constexpr Step route[] = {
        // Insertion and the first two navigation markers.
        {-916, -842}, {-929.65, -846}, {-968.5, -805}, {-988, -772.5},
        {-990.5, -744.5}, {-999, -722.5}, {-1011, -728}, {-1013.5, -728},
        {-1029, -713.5}, {-1033.5, -713.5}, {-1027, -714.5}, {-1013.5, -728},
        {-1010.5, -728}, {-1009.5, -726.5}, {-1006, -715.5}, {-1005.5, -689.5},
        {-1005.5, -673}, {-1004, -670.5}, {-995.5, -653.5}, {-991.5, -649.5},
        {-991, -648}, {-991, -646.5}, {-993.5, -643}, {-993.5, -629}, {-1000, -607},
        {-1003.5, -597}, {-1005, -595.5}, {-1030, -584},
        // Visit Charlie and Delta before boarding.
        {-1034, -610}, {-1038, -640}, {-1064, -661}, {-1070, -658}, {-1076, -658},
        {-1083, -662}, {-1076, -658}, {-1070, -658}, {-1064, -661}, {-1038, -640},
        {-1034, -609}, {-1054, -589}, {-1040, -594}, {-1041, -579}, {-1046, -579},
        // Ride downstream and leave the boat before the ambush.
        {0, 354, Wait}, {0, 0, Exit}, {0, 15, Wait},
        // Approach Foxtrot from the water.
        {-931.5, -465.5}, {-930, -459}, {-905, -434.5}, {-904.5, -423}, {-901, -419.5},
        {-900, -416}, {-898.5, -404}, {-893.5, -398.5},
        // Clear the compound.
        {0, 1, Wait}, {-893, -398}, {-892.5, -394}, {-893, -393.5}, {-894.5, -393.5},
        {-895.5, -391.5}, {-897.5, -389.5}, {-898, -389.5}, {-901.5, -385.5},
        // Collect ammunition and follow the river north.
        {-903, -382.5}, {-910, -366.5}, {-912, -364.5}, {-920.5, -353}, {-924.5, -338},
        {-928.5, -332.5}, {-944.5, -317.5}, {-956.5, -305.5}, {-961, -293.5},
        {-961, -262}, {-961, -234.5},
        // Enter the village and visit India.
        {-955, -195}, {-961, -234.5}, {-938, -215.5}, {-912.5, -199.5}, {-907, -199},
        {-900, -194}, {-897.5, -189.5}, {-895, -183.5}, {-899, -193}, {-910.5, -202.5},
        {-916.5, -204}, {-922, -208}, {-924.5, -208}, {-926, -208.5}, {-936, -214.5},
        {-937, -215.5}, {-937, -216.5}, {-925.5, -229.5},
        // Swim out to the targets.
        {-925, -229.5}, {-916, -258}, {-907, -271}, {-892, -270}, {-892, -259},
        // First hull.
        {0, 270, Plant}, {-886, -269}, {-854.5, -261}, {-852.5, -261}, {-852, -260.5},
        {-851, -254.5},
        // Second hull.
        {0, 270, Plant}, {-849, -252.5}, {-846, -243.5}, {-845, -229.5},
        {-844, -228.5}, {-844, -223.5},
        // Detonate from shore and return along the river.
        {0, 0, Detonate}, {-847, -254}, {-860, -274}, {-890, -280}, {-920, -281},
        {-942, -256},
        // Climb the ridge south of the village.
        {-973, -257}, {-992, -258.5}, {-997, -263.5}, {-997.5, -263}, {-998, -263.5},
        {-998.5, -263}, {-999, -263.5}, {-999.5, -263}, {-1004, -263}, {-1008, -254.5},
        {-1036, -250.5}, {-1039, -247.5}, {-1039.5, -247}, {-1042.5, -247},
        {-1043, -246.5}, {-1049.5, -245}, {-1064.5, -236}, {-1065, -233},
        {-1065.5, -232.5}, {-1066, -232.5}, {-1067, -231.5}, {-1067, -229},
        {-1067.5, -228.5},
        // Sprint to extraction.
        {-1095.5, -228},
    };
    for (size_t i = 0; i < std::size(route) && !game.ended(); ++i) {
        auto [x, y, leg] = route[i];
        if (leg == Exit) {
            if (p.carrier != 67 || !game.apply(t, game.input(Action::Board)))
                throw std::runtime_error("TS01 river exit failed");
            continue;
        }
        if (leg == Plant || leg == Detonate) {
            auto equip = game.input(leg == Plant ? Action::Charge : Action::Detonator);
            equip.heading = y;
            equip.pitch = -8;
            if (!game.apply(t, equip) || !game.apply(t, game.input(Action::Use)))
                throw std::runtime_error("TS01 demolition failed at leg " + std::to_string(i + 1));
            game.apply(t, game.input(Action::Primary));
            continue;
        }
        bool run = leg == Walk;
        for (int n = 0; !game.ended(); ++n) {
            if (run ? p.carrier || std::hypot(x - p.x, y - p.y) <= .8 : n >= y)
                break;
            if (n > 600)
                throw std::runtime_error("TS01 stalled at leg " + std::to_string(i + 1));
            double yaw = std::atan2(x - p.x, y - p.y) * 57.2957795;
            double range = p.y > -315 ? 70. : (i >= 28 && i < 54 ? 58. : 160.);
            auto frame = combatFrame(game, m.actorStart, yaw, run, true, range);
            if (!frame.held)
                frame.pitch = 0;
            if (i < 3 || i + 1 == std::size(route)) {
                frame = game.input(Action::Frame, .1, 1);
                frame.heading = yaw;
                if (i >= 3)
                    frame.pitch = 0;
                frame.held = frame.sight = false;
            }
            // Conserve the last ammunition pickup with short bursts.
            if (i >= 63 && tick % 2)
                frame.held = false;
            if (!game.rifle.magazine || (!frame.held && game.rifle.magazine < 10))
                game.apply(t, game.input(Action::Reload));
            auto before = p;
            game.apply(t, frame);
            if (i >= 115 && std::hypot(p.x - before.x, p.y - before.y) < .035)
                game.apply(t, game.input(Action::Jump));
            ++tick;
        }
    }
    std::cout << "TS01 finish tick " << tick << " health " << p.health << std::endl;
    assert(p.alive && events.result == EventRuntime::Result::BlueWin);
    for (int id : {4, 10, 11, 12, 15, 26, 27, 46})
        assert(events.triggered[id]);
    for (int i = 0; i < 6; ++i)
        assert(events.completed[i] && !events.failed[i]);
    assert(!events.triggered[61] && !game.scene.charges());
    assert(game.scene.health(65) == 0 && game.scene.health(66) == 0);
}
} // namespace bhd::qa
