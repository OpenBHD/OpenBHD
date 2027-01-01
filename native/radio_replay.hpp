#pragma once
#include "replay_combat.hpp"
#include <iostream>
#include <stdexcept>

namespace bhd::qa::radio {
enum class Mode { Bypass, Street, Entry, Walk, Door, Landing, Guard, Clear, Return, Generator, Radio,
                  Up, Plant, Down, Detonate, Dispatch, Extract };
struct Target {
    double x, y;
    Mode mode = Mode::Street;
};

// Steering targets in metres. The simulation handles all movement, damage
// and equipment. A stationary order ends when its target falls or time runs out.
inline constexpr Target route[] = {
    // Follow the northern streets into the station.
    {259.33, -1697.83}, {257.5, -1655.83}, {261.83, -1638.83}, {262.0, -1638.67}, {289.0, -1633.33},
    {293.0, -1628.83}, {293.0, -1626.33}, {293.83, -1605.83}, {294.0, -1605.67}, {309.17, -1602.33},
    {323.83, -1603.83}, {324.33, -1604.0}, {345.83, -1627.83}, {345.83, -1665.33}, {346.0, -1665.5},
    {363.0, -1669.33}, {376.0, -1668.0, Mode::Bypass}, {386.0, -1671.67}, {390.33, -1671.67}, {391.33, -1671.83},
    {411.33, -1683.67}, {419.33, -1689.67}, {427.83, -1687.83}, {432.5, -1688.5}, {442.33, -1697.5},
    {445.33, -1699.83}, {446.67, -1699.83}, {447.67, -1699.33}, {452.0, -1696.67},
    {452.33, -1696.67}, {455.67, -1695.33}, {455.83, -1695.17}, {467.33, -1717.17},
    {468.33, -1719.67}, {468.5, -1720.0}, {468.67, -1720.17}, {477.17, -1719.67}, {484.5, -1727.83},
    {487.0, -1733.83}, {487.17, -1734.0}, {498.83, -1737.0}, {499.33, -1737.0}, {510.0, -1732.67},
    {510.33, -1732.5}, {510.5, -1732.33}, {510.33, -1724.67}, {509.67, -1723.83}, {505.5, -1724.17},
    {501.67, -1726.83}, {501.67, -1729.33}, {499.83, -1731.67}, {499.33, -1734.83},
    // Cut power, then turn toward the stairs.
    {0, 0, Mode::Generator}, {500.17, -1729.83, Mode::Entry}, {501.67, -1728.33, Mode::Entry},
    {501.67, -1727.67, Mode::Entry}, {494.0, -1715.67, Mode::Entry},
    // Line up with the first flight.
    {494.0, -1714.67, Mode::Walk}, {493.67, -1714.33, Mode::Walk}, {489.83, -1714.17, Mode::Walk},
    {488.67, -1713.67, Mode::Walk}, {487.05, -1713.7, Mode::Landing},
    {482.1, -1715.7, Mode::Landing}, {482.78, -1717.45, Mode::Landing},
    // Cover the landings and approach the radio sets.
    {488.97, -1714.9, Mode::Guard}, {488.3, -1713.25, Mode::Guard}, {482.1, -1715.7, Mode::Guard},
    {482.67, -1716.5, Mode::Clear}, {482.83, -1716.67, Mode::Clear},
    {487.33, -1716.33, Mode::Clear}, {489.67, -1714.0, Mode::Clear}, {493.5, -1714.17, Mode::Clear},
    {497.17, -1718.5, Mode::Clear}, {498.0, -1724.17, Mode::Clear}, {498.33, -1724.5, Mode::Clear},
    {500.0, -1725.17, Mode::Clear}, {501.83, -1725.0, Mode::Clear}, {513.83, -1720.0, Mode::Clear},
    {515.83, -1720.0, Mode::Clear}, {519.67, -1717.33, Mode::Clear},
    // Disable a radio and return to the west ladder.
    {0, 0, Mode::Radio}, {515.83, -1720.0, Mode::Clear}, {512.0, -1720.5, Mode::Clear},
    {511.17, -1721.0, Mode::Clear}, {500.67, -1725.17, Mode::Clear},
    {499.83, -1725.17, Mode::Clear}, {498.33, -1724.5, Mode::Clear}, {498.0, -1724.17, Mode::Clear},
    {494.0, -1714.5, Mode::Clear}, {494.0, -1711.5, Mode::Clear},
    // Climb to the roof and place the charge near the mast.
    {494.15, -1710.52, Mode::Return}, {0, 0, Mode::Up}, {488, -1716.46, Mode::Return},
    {0, 0, Mode::Plant}, {491.75, -1711.5, Mode::Return}, {0, 0, Mode::Down},
    // Retrace the upper corridor.
    {494, -1714.5, Mode::Return}, {489.67, -1714, Mode::Return}, {487.33, -1716.33, Mode::Return},
    {482.83, -1716.67, Mode::Return},
    // Descend the stairs and return to area 21.
    {482.1, -1715.7, Mode::Return}, {488.3, -1713.25, Mode::Return},
    {488.97, -1714.9, Mode::Return}, {482.78, -1717.45, Mode::Return},
    {482.1, -1715.7, Mode::Return}, {488.87, -1713.76, Mode::Return},
    {489.83, -1714.17, Mode::Return}, {493.67, -1714.33, Mode::Return},
    {494, -1715.67, Mode::Return}, {501.67, -1727.67, Mode::Return},
    {505.5, -1724.17, Mode::Return}, {508.5, -1724.4, Mode::Return},
    // Trigger the charge and wait for the extraction order.
    {0, 0, Mode::Detonate}, {0, 0, Mode::Dispatch}, {508.6, -1723.45, Mode::Return},
    {509.67, -1723.83, Mode::Return}, {510.33, -1724.67, Mode::Door},
    // Leave the station through the south door.
    {510.5, -1732.33}, {510.0, -1732.67}, {499.33, -1737.0}, {498.83, -1737.0}, {487.17, -1734.0},
    {487.0, -1733.83}, {484.5, -1727.83}, {477.17, -1719.67}, {468.67, -1720.17}, {468.5, -1720.0},
    {468.33, -1719.67}, {467.33, -1717.17}, {465.83, -1714.17}, {465.67, -1714.0},
    // Resupply at crate 3206.
    {444.83, -1708.5}, {442.33, -1698.17}, {432.5, -1688.5}, {427.83, -1687.83}, {419.33, -1689.67},
    {411.33, -1683.67}, {391.33, -1671.83}, {390.33, -1671.67}, {386.0, -1671.67},
    {363.0, -1669.33}, {346.0, -1665.5}, {345.83, -1665.33},
    // Cross area 42 and wait inside area 30 for both vehicles.
    {345.83, -1627.83}, {324.33, -1604.0}, {323.83, -1603.83}, {309.17, -1602.33},
    {294.0, -1605.67}, {293.83, -1605.83}, {293.0, -1626.33}, {293.0, -1628.83}, {289.0, -1633.33},
    {262.0, -1638.67}, {261.83, -1638.83}, {257.5, -1655.83}, {259.33, -1697.83},
    {0, 0, Mode::Extract},
};

struct Decision {
    Control frame;
    bool reload = false;
};

class Controller {
    size_t next = 0;
    int elapsed = 0;
    void advance() {
        ++next;
        elapsed = 0;
    }

  public:
    size_t marker() const { return next + 1; }
    Decision step(const Session &game, const Mission &map, bool bypass = false) {
        const auto &p = game.player;
        auto frame = game.input(Action::Frame, .1);
        frame.held = frame.sight = false;
        while (next < std::size(route)) {
            auto [x, y, mode] = route[next];
            // Three shooters drift south while firing past the station roadblock.
            if (mode == Mode::Bypass) {
                if (!bypass) {
                    advance();
                    continue;
                }
                mode = Mode::Street;
            }
            if (mode == Mode::Plant || mode == Mode::Detonate) {
                advance();
                return {game.input(mode == Mode::Plant ? Action::Charge : Action::Detonator)};
            }
            if (mode == Mode::Up || mode == Mode::Down || mode == Mode::Dispatch || mode == Mode::Extract) {
                bool climb = mode == Mode::Up || mode == Mode::Down;
                int ticks = climb ? 42 : mode == Mode::Dispatch ? 110 : 500;
                if (elapsed++ >= ticks) {
                    advance();
                    continue;
                }
                frame.forward = climb;
                frame.heading = mode == Mode::Up ? 248 : 68;
                return {frame};
            }
            if (mode == Mode::Generator || mode == Mode::Radio) {
                bool radio = mode == Mode::Radio;
                if (game.scene.health(radio ? 628 : 1) == 0 || elapsed++ >= 18) {
                    advance();
                    continue;
                }
                double dx = (radio ? 520.37 : 502.408) - p.x;
                double dy = (radio ? -1714.68 : -1731.94) - p.y;
                double dz = (radio ? 50.56 : 36.117) - p.z - 1.68;
                frame.held = frame.sight = true;
                frame.heading = std::atan2(dx, dy) * 57.2957795;
                frame.pitch = std::atan2(dz, std::hypot(dx, dy)) * 57.2957795 -
                              game.rifle.kick * std::exp(-.8);
                return {frame};
            }
            double radius = mode == Mode::Street || mode == Mode::Door ? .72 : mode == Mode::Clear ? .64 :
                            mode == Mode::Guard || mode == Mode::Landing ? .26 :
                            mode == Mode::Return ? .28 : .42;
            if (std::hypot(x - p.x, y - p.y) <= radius) {
                advance();
                continue;
            }
            double yaw = std::atan2(x - p.x, y - p.y) * 57.2957795;
            frame.heading = yaw;
            frame.forward = 1;
            if (mode == Mode::Entry || mode == Mode::Street)
                frame = combatFrame(game, map.actorStart, yaw, true, true);
            if (mode == Mode::Guard || mode == Mode::Clear) {
                auto cover = combatFrame(game, map.actorStart, yaw, false, true, 14.);
                if (cover.held) frame = cover;
            }
            ++elapsed;
            return {frame, !game.rifle.magazine || (!frame.held && game.rifle.magazine < 15)};
        }
        throw std::runtime_error("BH08 extraction timed out");
    }
};

inline bool complete(const Scene &scene) {
    const auto &events = scene.missionEvents();
    if (events.result != EventRuntime::Result::BlueWin || scene.health(618) || scene.health(1))
        return false;
    for (int event : {97, 105, 115, 120, 123, 132, 136, 151, 152, 153, 155, 156})
        if (!events.triggered.at(event)) return false;
    for (int goal = 0; goal < 5; ++goal)
        if (!events.completed[goal] || events.failed[goal]) return false;
    return true;
}

inline void replay(const std::filesystem::path &root, const Mission &m, const Terrain &terrain) {
    Session game;
    game.begin(root, m, terrain, false);
    Controller controller;
    int ticks = 0, shots = 0;
    bool supplied = false;
    while (ticks < 3200 && !game.ended()) {
        auto [frame, reload] = controller.step(game, m);
        if (frame.action != Action::Frame) {
            auto use = game.input(Action::Use);
            use.heading = 270;
            use.pitch = -8;
            if (!game.apply(terrain, frame) || !game.apply(terrain, use) ||
                !game.apply(terrain, game.input(Action::Primary)))
                throw std::runtime_error("BH08 charge unavailable");
            continue;
        }
        if (reload) game.apply(terrain, game.input(Action::Reload));
        int reserve = game.rifle.reserve;
        shots += game.apply(terrain, frame);
        supplied |= game.rifle.reserve > reserve && !game.scene.missionEvents().life.alive(3206);
        ++ticks;
    }
    if (!game.player.alive || !supplied || !shots || !complete(game.scene))
        throw std::runtime_error("BH08 stopped at marker " + std::to_string(controller.marker()) +
                                 " tick " + std::to_string(ticks));
    std::cout << "BH08 all five objectives in " << ticks << " ticks, health " << game.player.health
              << ", shots " << shots << ", ammo " << game.rifle.ammoText() << '\n';
}
} // namespace bhd::qa::radio
