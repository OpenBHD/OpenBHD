#pragma once
#include "replay_combat.hpp"
#include <cassert>
#include <iostream>

namespace bhd::qa {
// BH18 uses the campaign start, loadout and normal damage rules. The
// points below are steering targets. Only Session consumes the inputs.
namespace last_stand {
enum class Order { Move, Cross, Flank, Plant, Detonate, Bend, Corner };
struct Target {
    double x, y;
    int hold = 0;
    bool reload = false;
    Order order = Order::Move;
};
inline constexpr Target route[] = {
    // Leave the building and enter the first objective area.
    {2288.33, 2238.83}, {2288.33, 2236.67}, {2296.0, 2227.0}, {2297.17, 2226.33},
    {2298.17, 2225.33}, {2300.5, 2220.5}, {2301.33, 2219.83}, {2301.83, 2219.67},
    {2304.0, 2220.0}, {2306.5, 2218.67}, {2308.83, 2216.33}, {2308.83, 2213.83},
    {2309.17, 2213.5}, {2309.67, 2213.33}, {2310.33, 2213.33}, {2314.0, 2215.17},
    {2335.67, 2238.33},
    // Clear the bend and cross the east street.
    {2342.0, 2242.67}, {2346.5, 2249.0}, {2351.0, 2253.67}, {2351.0, 2263.33},
    {2350.17, 2281.83}, {2343.17, 2322.17}, {2343.17, 2322.83}, {2350.5, 2329.17},
    {2350.67, 2329.67}, {2352.67, 2344.33, 10}, {2356.33, 2347.0}, {2357.17, 2347.17},
    {2371.0, 2347.0}, {2376.83, 2348.33}, {2396.67, 2351.5}, {2413.33, 2351.33},
    // Flank the roadblock.
    {2411.33, 2334.33}, {2411.83, 2304.83}, {2420.83, 2279.33}, {2421.0, 2279.17},
    {2422.33, 2279.17}, {2464.17, 2279.67}, {2470.33, 2279.67}, {2470.5, 2291.17},
    {2470.5, 2296.67}, {2467.5, 2300.33}, {2464.83, 2311.5}, {2461.5, 2313.5},
    {2451.83, 2313.5}, {2451.67, 2313.67}, {2451.67, 2329.5, 0, true}, {2451.83, 2329.67},
    {2471.33, 2330.67},
    // Reload before the exposed approach to the ammunition crate.
    {2482.67, 2347.83, 0, true}, {2492.33, 2350.67}, {2493.83, 2353.67, 3},
    {2492.83, 2368.0, 0, false, Order::Bend}, {2497.75, 2395.17}, {2493.5, 2387},
    // Follow the northern road.
    {2487.5, 2401.33}, {2486.33, 2417.0}, {2487.67, 2418.33}, {2479.33, 2419.0},
    {2429.67, 2416.33}, {2429.5, 2416.17}, {2424.67, 2415.67}, {2422.33, 2415.83},
    {2405.33, 2415.83}, {2403.83, 2417.33}, {2402.67, 2417.67}, {2350.67, 2418.67},
    {2347.67, 2396.83}, {2344.83, 2391.0}, {2344.83, 2390.17}, {2338.33, 2383.67},
    {2339.33, 2383.67}, {2340.0, 2382.83}, {2340.0, 2382.17}, {2339.17, 2381.67},
    {2338.33, 2381.33},
    // Approach the mortar district.
    {2321.83, 2378.17}, {2288.33, 2374.33}, {2283.67, 2372.33}, {2276.5, 2362.67},
    {2272.83, 2362.0}, {2268.83, 2362.5, 0, true, Order::Corner}, {2266.83, 2363.0}, {2266.5, 2363.0},
    {2263.5, 2362.0}, {2258.0, 2359.17},
    // Fire from the corner, withdraw to reload, then cross to area 17.
    {2248.03, 2348.67, 8, false, Order::Cross}, {2250.1, 2349}, {2248.67, 2348.33, 4},
    {2243.33, 2340.67, 4, false, Order::Flank}, {2236.5, 2339.33}, {2199.33, 2329.5},
    {2198.5, 2328.83}, {2195.83, 2326.5, 0, true}, {2192.67, 2322.83}, {2192.33, 2312.67},
    // Clear the crew and plant between the two tubes.
    {2192.67, 2308.5}, {2188.33, 2290.17, 2}, {2187.33, 2289.5}, {2187.5, 2287.17},
    {2188.17, 2286.5}, {2188.17, 2285.67}, {2188.17, 2286.5}, {2187.67, 2287.0},
    {2187.5, 2287.33}, {2187.33, 2289.5}, {2187.5, 2289.67, 0, false, Order::Plant},
    // Leave the emplacement and detonate from cover.
    {2188.67, 2289.67}, {2190.67, 2289.33}, {2192.0, 2288.33}, {2193.83, 2286.5},
    {2193.83, 2281.5}, {2194.17, 2281.0}, {2214.67, 2273.67, 0, false, Order::Detonate},
    {2218.17, 2273.33}, {2239, 2267.5, 0, false, Order::Corner},
};
struct Decision {
    Control frame;
    bool reload;
};

inline Decision steer(const Session &game, const Mission &m, const Target &target, int elapsed) {
    const auto &p = game.player;
    bool advance = elapsed >= target.hold;
    double yaw = advance ? std::atan2(target.x - p.x, target.y - p.y) * 57.2957795 : 0;
    bool reload = target.reload && !elapsed;
    if (target.order == Order::Cross) {
        if ((elapsed >= 19 && elapsed < 21) || (elapsed >= 40 && elapsed < 55))
            advance = false;
    } else if (target.order == Order::Flank) {
        if (elapsed >= 19 && elapsed < 31)
            yaw = 15;
        else if (elapsed >= 31 && elapsed < 54)
            advance = false;
        reload = elapsed == 31;
    }
    bool street = p.y > 2250;
    auto frame = combatFrame(game, m.actorStart, yaw, advance, street);
    return {frame, reload || !game.rifle.magazine ||
                       (!frame.held && game.rifle.magazine < (street ? 4 : 12))};
}

inline bool complete(const Scene &scene) {
    const auto &events = scene.missionEvents();
    if (events.result != EventRuntime::Result::BlueWin || scene.health(3157) || scene.health(3161))
        return false;
    for (int event : {12, 13, 14, 15, 17, 47, 20, 22, 23, 30, 31, 37, 33})
        if (!events.triggered.at(event))
            return false;
    for (int goal = 0; goal < 5; ++goal)
        if (!events.completed[goal] || events.failed[goal])
            return false;
    return true;
}
} // namespace last_stand

inline void lastStand(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    using namespace last_stand;
    Session game;
    game.begin(root, m, t, false);
    const auto &p = game.player;
    const auto &events = game.scene.missionEvents();
    int ticks = 0, shots = 0;
    bool supplied = false;
    for (auto target : route) {
        if (target.order == Order::Plant || target.order == Order::Detonate) {
            auto tool = target.order == Order::Plant ? Action::Charge : Action::Detonator;
            if (!game.apply(t, game.input(tool)))
                throw std::runtime_error("BH18 equipment unavailable");
            auto use = game.input(Action::Use);
            use.heading = 180;
            use.pitch = -8;
            if (!game.apply(t, use) || !game.apply(t, game.input(Action::Primary)))
                throw std::runtime_error("BH18 equipment use failed");
        }
        int elapsed = 0;
        while (std::hypot(target.x - p.x, target.y - p.y) >= .85) {
            if (game.ended() || ticks >= 2400)
                throw std::runtime_error("BH18 route stopped at tick " + std::to_string(ticks));
            auto [frame, reload] = steer(game, m, target, elapsed);
            if (reload)
                game.apply(t, game.input(Action::Reload));
            int reserve = game.rifle.reserve;
            shots += game.apply(t, frame);
            supplied |= game.rifle.reserve > reserve && !events.life.alive(4428);
            ++ticks;
            ++elapsed;
        }
    }
    // Wait for the convoy. Event 33 posts the fifth objective three
    // seconds after the victory event, while gameplay is frozen.
    if (!game.apply(t, game.input(Action::Prone)))
        throw std::runtime_error("BH18 cannot take cover at pickup");
    for (int i = 0; i < 600 && p.alive && !events.completed[4]; ++i) {
        game.apply(t, Control{Action::Frame, 0, 0, .1, 0, 0, 0, 0, false, false, false});
        ++ticks;
    }
    assert(p.alive && shots > 0 && supplied);
    assert(complete(game.scene));
    std::cout << "BH18 all five objectives after " << ticks << " ticks, health " << p.health
              << ", shots " << shots << ", ammo " << game.rifle.ammoText() << '\n';
}
} // namespace bhd::qa
