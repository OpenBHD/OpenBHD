#pragma once
#include "events.hpp"
#include <algorithm>
#include <map>
#include <stdexcept>

namespace bhd {
struct Briefing {
    std::string title, briefing, briefing2, opening;
    double delay = 0;
    std::string delayed;
    std::string notice(double time) const {
        if (!opening.empty())
            return time < 10 ? opening : "";
        return time >= delay && time < delay + 10 ? delayed : "";
    }
    std::array<std::string, 8> objectives{}, directives{}, losses{}, lossDirectives{};

    std::array<std::string, 8> completionMessages{}, failureMessages{};

    std::string current(const EventRuntime &events) const {
        for (size_t i = 0; i < objectives.size(); ++i)
            if (events.visible[i] && !events.completed[i] && !objectives[i].empty())
                return objectives[i];
        return {};
    }
};

// The HUD uses directive strings. The short names belong on the objectives page.
// A predicted opening can announce a goal, but never changes mission state.
struct ObjectiveNotice {
    std::string previous;
    std::array<bool, 8> warned{}, completed{}, visible{}, failed{};
    size_t successor = 8;
    struct Line {
        int slot = 0;
        double expires = 0;
        std::string text;
    };
    std::array<Line, 3> lines{};
    void append(int slot, const std::string &text, double now) {
        lines[0] = std::move(lines[1]);
        lines[1] = std::move(lines[2]);
        lines[2] = {slot, now + 10, text};
    }
    void add(int slot, const std::string &directive, double now) {
        append(slot, "An objective has been added.", now);
        if (!directive.empty())
            append(slot, directive, now);
    }
    std::string failures(const Briefing &info, const EventRuntime &events, double now) {
        for (size_t i = 0; i < failed.size(); ++i)
            if (!failed[i] && events.failed[i] && !info.failureMessages[i].empty())
                append(-1, info.failureMessages[i], now);
        failed = events.failed;
        return messageAt(now);
    }
    std::string update(const Briefing &info, const EventRuntime &events, double now) {
        auto current = info.current(events);
        if (current.empty() && !events.completed[0])
            current = info.notice(now);
        // Action 36 can introduce several restrictions in the same tick
        // as a goal. Retail keeps the last three lines in insertion order.
        for (size_t i = 0; i < warned.size(); ++i) {
            if (!events.lossVisible[i]) {
                if (warned[i])
                    for (auto &line : lines)
                        if (line.slot == int(i) + 1)
                            line = {};
            } else if (!warned[i] && !info.lossDirectives[i].empty())
                add(int(i) + 1, info.lossDirectives[i], now);
            warned[i] = events.lossVisible[i];
        }
        // A later objective may open while an earlier one is still pending.
        // Keep the completion text above the new pair of directive lines.
        // Preserve the original priority for parallel objectives (TS11).
        for (size_t i = 0; i < completed.size(); ++i) {
            if (completed[i] || !events.completed[i])
                continue;
            if (!info.completionMessages[i].empty())
                append(-1, info.completionMessages[i], now);
            if (i + 1 < visible.size() && !visible[i + 1] && events.visible[i + 1])
                successor = i + 1;
        }
        if (successor < visible.size()) {
            if (!events.visible[successor] || events.completed[successor])
                successor = visible.size();
            else if (!info.objectives[successor].empty())
                current = info.objectives[successor];
        }
        visible = events.visible;
        completed = events.completed;
        if (current != previous) {
            previous = current;
            for (auto &line : lines)
                if (!line.slot)
                    line = {};
            for (size_t i = 0; i < info.objectives.size() && !current.empty(); ++i) {
                if (info.objectives[i] != current || events.completed[i])
                    continue;
                add(0, info.directives[i], now);
                break;
            }
        }
        return failures(info, events, now);
    }
    std::string messageAt(double now) const {
        std::string message;
        for (auto &line : lines)
            if (now < line.expires) {
                if (!message.empty())
                    message += "\n";
                message += line.text;
            }
        return message;
    }
};

namespace briefing_detail {
inline void require(bool ok) {
    if (!ok)
        throw std::runtime_error("Invalid retail RTXT mission text");
}

inline std::string trimmed(const std::string &value) {
    auto i = value.find_first_not_of(" \t\r\n");
    if (i == std::string::npos)
        return {};
    auto text = value.substr(i, value.find_last_not_of(" \t\r\n") - i + 1);
    return text == "null" || text == "NULL" ? std::string{} : text;
}

// Offsets in the 16-byte row directory refer to the pool immediately
// following it. Group offsets refer to the key directory after the pool.
// Some maps have trailing empty groups, so use the stored group count.
inline std::map<std::string, std::string> readText(const Bytes &b) {
    require(b.size() >= 20 && std::equal(b.begin(), b.begin() + 4, "RTXT"));
    auto word = [&](size_t pos) -> size_t {
        require(pos <= b.size() - 4);
        return uint32_t(b[pos]) | uint32_t(b[pos + 1]) << 8 | uint32_t(b[pos + 2]) << 16 |
               uint32_t(b[pos + 3]) << 24;
    };
    auto stringAt = [&](size_t &pos, size_t end) {
        require(pos < end && end <= b.size());
        size_t start = pos;
        while (pos < end && b[pos])
            ++pos;
        require(pos < end);
        std::string result(b.begin() + start, b.begin() + pos);
        ++pos;
        return result;
    };
    size_t end = word(4), length = word(8), rows = word(12);
    require(end >= 16 && end <= b.size() - 4 && length == b.size() - end - 4 &&
            rows <= (end - 16) / 16);
    size_t pool = 16 + rows * 16, groups = word(end), keys = end + 4;
    require(groups > 0 && groups <= length / 8);
    size_t cursor = keys + groups * 8;
    for (size_t i = 0; i < groups; ++i)
        stringAt(cursor, b.size());
    size_t row = 0, textEnd = pool;
    std::map<std::string, std::string> result;
    for (size_t group = 0; group < groups; ++group) {
        size_t slot = keys + group * 8, count = word(slot + 4);
        require(word(slot) == cursor - keys && count <= rows - row);
        for (size_t n = 0; n < count; ++n, ++row) {
            size_t entry = 16 + row * 16;
            require(word(entry + 8) == group && word(entry) < end - pool);
            auto name = stringAt(cursor, b.size());
            for (char &c : name)
                if (c >= 'a' && c <= 'z')
                    c -= 'a' - 'A';
            auto value = pool + word(entry);
            require(value >= textEnd);
            require(!name.empty() && result.emplace(name, trimmed(stringAt(value, end))).second);
            textEnd = value;
        }
    }
    require(row == rows && cursor == b.size());
    return result;
}

// Only predict display actions at the authored spawn. This does not run
// events, credit objectives, or assume a later waypoint has been reached.
inline bool atSpawn(const Mission &m, const Record &t) {
    if (t[6] != -1 || t[7] || t[5] != -1)
        return false;
    bool group = t[1] == 1, single = t[1] == 2;
    if (!group && !single)
        return false;
    auto matches = [&](const Object &o) { return group ? o.group == t[3] : o.id == t[3]; };
    if (t[0] == 1 && group && t[2] == 4 && t[4] == -1)
        return std::any_of(m.objects.begin(), m.objects.end(), matches);
    if ((t[0] != 0 && t[0] != 2) || t[2] != 10)
        return false;
    auto area = std::find_if(m.areas.begin(), m.areas.end(), [&](auto &a) { return a[0] == t[4]; });
    if (area == m.areas.end() || !validArea(*area))
        return false;
    if (t[3] == (group ? 1 : 10000))
        return contains(*area, m.start);
    auto first = std::find_if(m.objects.begin(), m.objects.end(), matches);
    return first != m.objects.end() && contains(*area, *first) &&
           std::none_of(first + 1, m.objects.end(), matches);
}

inline std::string opening(const Mission &m, const Briefing &info) {
    std::array<bool, 8> visible{};
    // TS10 puts the initialization event at index 94 after the ordinary
    // event that shows the first condition. Process initialization first.
    for (int flag : {2, 0}) {
        for (const auto &e : m.events) {
            if (e.flags != flag || e.delay || e.interval ||
                !std::all_of(e.triggers.begin(), e.triggers.end(),
                             [&](auto &t) { return atSpawn(m, t); }))
                continue;
            for (const auto &a : e.actions)
                if (!a[0] && a[1] == 35 && !a[2] && a[3] >= 1 && a[3] <= 8 &&
                    (a[4] == 0 || a[4] == 1))
                    visible[a[3] - 1] = a[4] != 0;
        }
    }
    for (size_t i = 0; i < visible.size(); ++i)
        if (visible[i] && !info.objectives[i].empty())
            return info.objectives[i];
    return {};
}
} // namespace briefing_detail

inline Briefing loadBriefing(const std::filesystem::path &root, const Mission &m) {
    const auto &code = m.code;
    if (code.rfind("dm", 0) == 0 || code.rfind("tdm", 0) == 0) {
        Briefing arena;
        arena.title = m.title;
        return arena;
    }
    bool ts = code.substr(0, 2) == "TS";
    if (code.size() != 4 || (!ts && code.substr(0, 2) != "BH") ||
        code.find_first_not_of("0123456789", 2) != std::string::npos)
        throw std::runtime_error("Invalid briefing mission code");
    auto archive = root / (ts ? "EXP1.PFF" : "localres.pff");
    auto stem = (ts ? "tsbhd_" : "spbhd_") + code.substr(2);
    auto header = member(archive, stem + ".bms");
    if (header.size() < 204 || !std::equal(header.begin(), header.begin() + 4, "BMS\x11"))
        throw std::runtime_error("Invalid briefing mission header");
    auto text = briefing_detail::readText(member(archive, stem + ".bin"));
    Briefing info;
    info.title = text["TITLE"];
    if (info.title.empty())
        info.title = m.title;
    info.briefing = text["BRIEFING"];
    info.briefing2 = text["BRIEFING2"];

    // BMS slot numbers are one-based in event actions. The two eight-byte
    // arrays here are string IDs, not table ordinals (BH01 starts at 002).
    auto get = [&](const char *prefix, int id) -> std::string {
        if (id == 0 || id == 255)
            return {};
        auto it = text.find(prefix + std::to_string(id + 1000).substr(1));
        return it == text.end() ? std::string{} : it->second;
    };
    for (size_t i = 0; i < 8; ++i) {
        int goal = header[188 + i];
        info.objectives[i] = get("STRWINCOND", goal);
        info.completionMessages[i] = get("STRWINMSG", goal);
        info.directives[i] = get("STRWINDIRECTIVE", goal);
        if (info.directives[i].empty())
            info.directives[i] = get("STRWINDIRECTVE", goal); // TS01 spelling
        info.failureMessages[i] = get("STRLOSEMSG", header[196 + i]);
        info.losses[i] = get("STRLOSECOND", header[196 + i]);
        info.lossDirectives[i] = get("STRLOSEDIRECTIVE", header[196 + i]);
    }
    info.opening = briefing_detail::opening(m, info);
    // BH02 and BH18 announce an objective after a fixed delay. Only
    // extract an unconditional display cue. Never run the other actions.
    if (info.opening.empty()) {
        for (const auto &e : m.events) {
            if (e.flags || e.interval || e.delay <= 0 || !e.triggers.empty())
                continue;
            double due = e.delay / (64. * 65536);
            if (!info.delayed.empty() && due >= info.delay)
                continue;
            for (const auto &a : e.actions)
                if (!a[0] && a[1] == 35 && !a[2] && a[3] >= 1 && a[3] <= 8 && a[4] == 1) {
                    info.delayed = info.objectives[a[3] - 1];
                    info.delay = due;
                    break;
                }
        }
    }
    return info;
}
} // namespace bhd
