#pragma once
#include "runtime.hpp"
#include <algorithm>
#include <array>
#include <initializer_list>
#include <optional>
#include <string_view>

namespace bhd::audio {
enum class ScoreState { Opening, Victory, Defeat };

struct MusicRequest {
    std::string_view code;
    ScoreState state;
    int zone = 0;
    MusicRequest(std::string_view id, ScoreState phase = ScoreState::Opening)
        : code(id), state(phase) {}
};

struct MusicBranch {
    size_t section;
    unsigned zone, target;
    std::vector<unsigned> lead;
};

struct MusicPlan {
    std::vector<unsigned> order;
    std::optional<size_t> loop;
    std::vector<MusicBranch> branches{};
    std::vector<size_t> boundaries{};
};

// Read only the mission dispatch, initial branch and outcome tables. No
// script callbacks, expressions or external file references are executed.
inline MusicPlan musicPlan(const Bytes &data, MusicRequest cue,
                           const MusicBranch *branch = nullptr) {
    constexpr size_t base = 48;
    auto matches = [&](size_t pos, std::initializer_list<uint8_t> bytes) {
        return pos <= data.size() && bytes.size() <= data.size() - pos &&
               std::equal(bytes.begin(), bytes.end(), data.begin() + pos);
    };
    auto word = [&](size_t pos) {
        return uint32_t(data[pos]) | (uint32_t(data[pos + 1]) << 8) |
               (uint32_t(data[pos + 2]) << 16) | (uint32_t(data[pos + 3]) << 24);
    };
    const auto id = cue.code;
    const bool expansion = id.substr(0, 2) == "TS";
    if (id.size() != 4 || (!expansion && id.substr(0, 2) != "BH") || id[2] < '0' || id[2] > '9' ||
        id[3] < '0' || id[3] > '9')
        return {};
    const unsigned mission = 10 * (id[2] - '0') + id[3] - '0';
    if (!mission || mission > (expansion ? 11u : 20u) || data.size() < 100 ||
        data.size() > 1024 * 1024 || !matches(0, {'S', 'C', 'R', '0'}) || word(4) != 256 ||
        word(44) != base || !matches(base, {'M', 'U', '0', '1'}) || word(52) != 256)
        return {};
    const size_t first = base + word(80), table = base + word(84), count = word(88),
                 end = base + word(96);
    if (end > data.size() || first >= end || table < 100 || count > 256 ||
        table + 4 * count > first)
        return {};
    auto label = [&](size_t index) {
        if (index >= count)
            return end;
        size_t offset = base + word(table + 4 * index);
        return offset >= first && offset < end ? offset : end;
    };
    // The base game has one common loss sequence. The expansion dispatches
    // both results by mission number.
    size_t p = label(cue.state == ScoreState::Victory ? 3 : expansion ? 10 : 25);
    const bool opening = cue.state == ScoreState::Opening;
    if (opening && branch) {
        p = label(branch->target);
    } else if (opening) {
        p = label(1);
        bool found = false;
        while (end - p >= 12 && matches(p, {3, 4, 1}) && matches(p + 4, {0x20, 0x31}) &&
               word(p + 6) == p + 12 - first && data[p + 10] == 0x3b) {
            if (data[p + 3] == mission) {
                p = label(data[p + 11]);
                found = true;
                break;
            }
            p += 12;
        }
        if (!found)
            return {};
        if (end - p >= 24 && matches(p, {3, 0x1c, 1, 100, 0x24, 0x31}) &&
            matches(p + 10, {1, 1, 8, 0x44, 3, 0x10, 1}) && matches(p + 18, {0x20, 0x31})) {
            p += 24;
        } else if (end - p >= 4 && matches(p, {1, 1, 8, 0x44})) {
            p += 4;
        } else {
            return {};
        }
    } else if (cue.state == ScoreState::Victory || expansion) {
        if (end - p < 7 || !matches(p, {3, 4, 0x35}) || mission >= data[p + 3])
            return {};
        p += 7 + 2 * mission;
        if (p + 2 > end || data[p] != 0x3b)
            return {};
        p = label(data[p + 1]);
    }
    MusicPlan plan;
    std::array<std::optional<size_t>, 256> seen{};
    if (opening && branch && branch->target < seen.size()) {
        plan.order = branch->lead;
        seen[branch->target] = plan.order.size();
    }
    for (unsigned steps = 0; p < end && steps < 256; ++steps) {
        if (end - p >= 2 && data[p] == 0x3b && (opening || (end - p >= 3 && data[p + 2] == 0x3f))) {
            const auto target = data[p + 1];
            if (target == 2)
                return plan;
            if (!opening)
                return {};
            if (seen[target]) {
                if (*seen[target] >= plan.order.size())
                    return branch ? plan : MusicPlan{};
                plan.loop = *seen[target];
                return plan;
            }
            seen[target] = plan.order.size();
            p = label(target);
            continue;
        }
        // Until a change of score state, take the fallthrough path past
        // each conditional cue. Only forward skips within this table are valid.
        if (opening && end - p >= 12 && matches(p, {3, 0x10, 1}) && matches(p + 4, {0x20, 0x31})) {
            const size_t next = first + word(p + 6);
            if (next < p + 12 || next > p + 17 || next >= end)
                return {};
            MusicBranch change{plan.order.size(), data[p + 3], 0, {}};
            size_t at = p + 10;
            while (at + 2 <= next && (data[at] == 0x3e || data[at] == 0x3d)) {
                if (data[at] == 0x3e) {
                    change.lead.push_back(data[at + 1]);
                    at += 2;
                } else {
                    if (at + 3 > next)
                        return {};
                    change.lead.push_back(data[at + 1] | (unsigned(data[at + 2]) << 8));
                    at += 3;
                }
            }
            if (at + 2 > next || data[at] != 0x3b || label(data[at + 1]) == end)
                return {};
            change.target = data[at + 1];
            plan.branches.push_back(std::move(change));
            p = next;
            continue;
        }
        if (end - p >= 5 && data[p] == 1 && matches(p + 2, {0x40, 2, 0x0f})) {
            p += 5;
            continue;
        }
        if (plan.order.size() >= 64 || end - p < 2)
            return {};
        if (data[p] == 0x3e) {
            plan.order.push_back(data[p + 1]);
            p += 2;
        } else if (data[p] == 0x3d && end - p >= 3) {
            plan.order.push_back(data[p + 1] | (unsigned(data[p + 2]) << 8));
            p += 3;
        } else {
            return {};
        }
    }
    return {};
}
} // namespace bhd::audio
