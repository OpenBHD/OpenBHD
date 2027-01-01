#pragma once
#include "runtime.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace bhd {
using Subjects = std::map<std::pair<int, int>, std::vector<std::pair<size_t, int>>>;

// MED 17 transfers the whole source roster. MED 25 addresses one SSN.
// The player and team number are independent of the AI roster.
inline bool transferOrder(const Record &a) {
    return (a[1] == 17 || a[1] == 25) && a[3] > 0 && a[3] < (a[1] == 17 ? 128 : 10000) &&
           a[4] > 0 && a[4] < 128 && a == Record{0, a[1], 0, a[3], a[4], -1, -1, 0};
}

inline bool groupCommand(const Record &a) {
    return a[1] == 1 || a[1] == 3 || a[1] == 11 || a[1] == 18;
}

// Validate every possible recipient before accepting movement orders.
// Keep this index separate from the live roster. The actual recipient
// depends on earlier actions, even actions in the same delayed event.
inline Subjects possibleOrders(const Mission &m, const Subjects &live) {
    if (m.profile != SimulationProfile::Current && m.profile != SimulationProfile::Groups)
        return {};
    std::map<int, std::set<int>> from;
    std::map<int, std::set<std::pair<size_t, int>>> extra;
    for (const auto &event : m.events)
        for (const auto &a : event.actions) {
            if (!transferOrder(a))
                continue;
            if (a[1] == 17)
                from[a[4]].insert(a[3]);
            else if (auto it = live.find({2, a[3]}); it != live.end() && it->second.size() == 1)
                extra[a[4]].insert(it->second.front());
        }
    if (from.empty() && extra.empty())
        return {};
    Subjects orders = live;
    for (int dest = 1; dest < 128; ++dest) {
        if (!from.count(dest) && !extra.count(dest))
            continue;
        std::set<int> seen;
        std::vector<int> pending{dest};
        std::set<std::pair<size_t, int>> pool;
        while (!pending.empty()) {
            int group = pending.back();
            pending.pop_back();
            if (!seen.insert(group).second)
                continue;
            if (auto it = live.find({1, group}); it != live.end())
                pool.insert(it->second.begin(), it->second.end());
            if (auto it = extra.find(group); it != extra.end())
                pool.insert(it->second.begin(), it->second.end());
            if (auto it = from.find(group); it != from.end())
                pending.insert(pending.end(), it->second.begin(), it->second.end());
        }
        if (!pool.empty())
            orders[{1, dest}].assign(pool.begin(), pool.end());
    }
    return orders;
}
} // namespace bhd
