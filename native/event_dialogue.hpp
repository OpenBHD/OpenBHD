#pragma once
#include <algorithm>
#include "dialogue.hpp"
#include "wac.hpp"
#include <cmath>
#include <deque>
#include <map>
#include <set>
#include <string_view>

namespace bhd {
// Campaign DLG0 labels are one-based. Validate action 7 before the
// interpreter accepts a rule, including when running without an audio device.
inline bool validDialogue(const Mission &m, int id) {
    static constexpr int bh[] = {0,  58, 44, 45, 47, 0,  41, 0,  47, 0, 9,
                                 55, 0,  61, 49, 31, 63, 37, 63, 15, 9};
    static constexpr int ts[] = {0, 20, 28, 19, 31, 17, 52, 67, 32, 12, 41, 32};
    auto &c = m.code;
    if (id <= 0 || c.size() != 4 || c.find_first_not_of("0123456789", 2) != std::string::npos)
        return false;
    size_t i = (c[2] - '0') * 10 + c[3] - '0';
    if (c.compare(0, 2, "BH") == 0)
        return i < std::size(bh) && id <= bh[i];
    if (c.compare(0, 2, "TS") != 0 || i >= std::size(ts) || id > ts[i])
        return false;
    // Incomplete or placeholder groups in the retail Team Sabre archives.
    // Only TS02 event 76 requests one of them (dlg026, CmdR561.wav).
    return !((i == 1 && (id == 11 || id == 17)) || (i == 2 && (id == 3 || id == 26)) ||
             (i == 4 && id == 21) || (i == 5 && (id == 4 || id == 16)) || (i == 6 && id == 42) ||
             (i == 8 && id == 16) || (i == 10 && id == 10));
}

class EventDialogue {
    using Request = WacRuntime::AudioRequest;
    using Groups = std::map<int, std::vector<std::string>>;
    std::map<int, std::vector<Request>> clips;
    struct GroupRequest {
        int id;
        bool closing;
    };
    std::deque<GroupRequest> pending;
    size_t next = 0;
    double ready = 0;

    // DLG0 records are contiguous. Each group has its own clip count.
    // VX_* warning groups are separate from numbered event dialogues.
    static Groups parse(const Bytes &data) {
        if (data.size() < 28 || std::memcmp(data.data(), "DLG0", 4))
            return {};
        auto word = [&](size_t at) {
            uint32_t value;
            std::memcpy(&value, data.data() + at, sizeof(value));
            return value;
        };
        auto field = [&](size_t p) {
            size_t n = 0;
            while (n < 20 && data[p + n])
                ++n;
            return std::string(data.begin() + p, data.begin() + p + n);
        };
        if (word(4) != 256 || word(8) != 28 || word(12) || word(16) != 28 || word(24) != 28 ||
            word(20) > 256)
            return {};
        Groups out;
        size_t p = 28;
        for (unsigned i = 0; i < word(20); ++i) {
            if (data.size() - p < 52 || word(p) != 52)
                return {};
            auto name = field(p + 4);
            size_t count = word(p + 28);
            p += 52;
            if (count > 64 || count > (data.size() - p) / 68)
                return {};
            if (name.compare(0, 3, "dlg") != 0) {
                p += count * 68;
                continue;
            }
            // BH16 spells the label for ID 56 "dlg56".
            if (name.size() < 4 || name.size() > 6 ||
                name.find_first_not_of("0123456789", 3) != std::string::npos)
                return {};
            int id = 0;
            for (size_t j = 3; j < name.size(); ++j)
                id = 10 * id + name[j] - '0';
            if (id == 0 || out.count(id))
                return {};
            auto &lines = out[id];
            for (size_t j = 0; j < count; ++j, p += 68) {
                auto sound = field(p + 4);
                for (char &c : sound)
                    if (c >= 'A' && c <= 'Z')
                        c += 'a' - 'A';
                if (sound.empty() || sound.size() > 12 ||
                    sound.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") !=
                        std::string::npos)
                    sound.clear();
                lines.push_back(sound.empty() ? "" : sound + ".wav");
            }
        }
        return p == data.size() ? out : Groups{};
    }

    static Request sample(const std::filesystem::path &root, const std::string &name) {
        if (!name.empty())
            for (auto archive : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
                try {
                    auto bytes = member(root / archive, name);
                    Dialogue wav;
                    if (!wav.decode(bytes))
                        return {};
                    Request result;
                    result.command = "dialogue";
                    result.sound = name;
                    result.target = 10000;
                    result.duration = double(wav.samples.size()) / wav.rate;
                    result.bytes = std::make_shared<Bytes>(std::move(bytes));
                    return result;
                } catch (const std::runtime_error &) {
                }
            }
        return {};
    }

  public:
    void load(const std::filesystem::path &root, const Mission &m) {
        *this = EventDialogue{};
        std::set<int> ids;
        for (auto &event : m.events)
            for (auto &a : event.actions)
                if (a[1] == 7 && a[2] == 0 && validDialogue(m, a[3]))
                    ids.insert(a[3]);
        if (ids.empty() || root.empty())
            return;
        bool ts = m.code.compare(0, 2, "TS") == 0;
        auto name = (ts ? "tsbhd_" : "spbhd_") + m.code.substr(2) + ".dbf";
        Groups groups;
        try {
            groups = parse(member(root / (ts ? "EXP1.PFF" : "localres.pff"), name));
        } catch (const std::runtime_error &) {
            return;
        }
        std::map<std::string, Request> cache;
        for (int id : ids) {
            std::vector<Request> lines;
            for (auto &sound : groups[id]) {
                auto slot = cache.try_emplace(sound);
                if (slot.second)
                    slot.first->second = sample(root, sound);
                if (!slot.first->second.bytes)
                    break;
                lines.push_back(slot.first->second);
            }
            if (!lines.empty() && lines.size() == groups[id].size())
                clips.emplace(id, std::move(lines));
        }
    }
    bool valid(int id) const { return clips.count(id) != 0; }
    double busyUntil() const { return ready; }

    // The player has one voice channel. Wait for WAC speech and emit a
    // single clip at a time so subsequent lines cannot cut off the first.
    void step(double elapsed, const std::vector<int> &requests, std::vector<Request> &audio,
              const std::vector<int> &closing = {}, bool ended = false) {
        if (ended) {
            if (!pending.empty() && !pending.front().closing)
                next = 0;
            pending.erase(std::remove_if(pending.begin(), pending.end(),
                                         [](const auto &entry) { return !entry.closing; }),
                          pending.end());
        }
        for (auto &r : audio)
            if (r.bytes)
                ready = std::max(ready, elapsed + r.duration);
        for (int id : requests)
            if (!ended && valid(id) && pending.size() < 128)
                pending.push_back({id, false});
        for (int id : closing)
            if (valid(id) && pending.size() < 128)
                pending.push_back({id, true});
        if (pending.empty() || elapsed < ready)
            return;
        auto &lines = clips.at(pending.front().id);
        audio.push_back(lines[next++]);
        audio.back().time = elapsed;
        ready = elapsed + audio.back().duration;
        if (next == lines.size()) {
            pending.pop_front();
            next = 0;
        }
    }
};
} // namespace bhd
