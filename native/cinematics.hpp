#pragma once
#include "runtime.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bhd::cine {
namespace fs = std::filesystem;

inline void require(bool valid, const char *message) {
    if (!valid)
        throw std::runtime_error(message);
}

// Project assets are never searched for in the installation or working directory.
inline bool localFile(const fs::path &path) {
    auto status = fs::symlink_status(path);
    if (!fs::exists(status))
        return false;
    // Inspect the file and project directories, including voices. Ancestors
    // outside the project may be mounted volumes (e.g. Wine's Z:\var\tmp).
    auto project = fs::absolute(path).parent_path();
    if (path.extension() == ".wav")
        project = project.parent_path();
    for (auto p = fs::absolute(path); p.has_relative_path(); p = p.parent_path()) {
        require(!fs::is_symlink(fs::symlink_status(p)), "Project links are not allowed");
#ifdef _WIN32
        DWORD attr = GetFileAttributesW(p.c_str());
        require(attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT),
                "Cannot follow a project reparse point");
#endif
        if (p == project)
            break;
    }
    require(fs::is_regular_file(status), "Expected a regular cinematic asset");
    return true;
}

inline Bytes read(const fs::path &path, size_t limit) {
    require(localFile(path), "Missing cinematic asset");
    auto n = fs::file_size(path);
    require(n && n <= limit, "Invalid cinematic asset size");
    Bytes bytes(static_cast<size_t>(n));
    std::ifstream input(path, std::ios::binary);
    require(bool(input.read(reinterpret_cast<char *>(bytes.data()), std::streamsize(n))),
            "Cannot read cinematic asset");
    return bytes;
}

struct Audio {
    unsigned rate = 0;
    std::vector<int16_t> samples;
};

inline Audio decode(const Bytes &b) {
    auto tag = [&](size_t i, const char *name) { return !std::memcmp(b.data() + i, name, 4); };
    auto u16 = [&](size_t i) { return unsigned(b[i]) | (unsigned(b[i+1]) << 8); };
    auto u32 = [&](size_t i) { return u16(i) | (u16(i + 2) << 16); };
    require(b.size() >= 44 && tag(0, "RIFF") && tag(8, "WAVE") && u32(4) == b.size() - 8,
            "Expected a RIFF WAVE file");
    size_t data = 0, length = 0;
    unsigned channels = 0;
    Audio audio;
    for (size_t i = 12; i < b.size();) {
        require(b.size() - i >= 8, "Truncated WAV chunk");
        size_t n = u32(i + 4), p = i + 8;
        require(n + (n & 1) <= b.size() - p, "Invalid WAV length");
        if (tag(i, "fmt ")) {
            require(!channels && n >= 16 && u16(p) == 1 && u16(p + 14) == 16,
                    "Expected 16-bit PCM audio");
            channels = u16(p + 2);
            audio.rate = u32(p + 4);
            require((channels == 1 || channels == 2) && audio.rate >= 8000 && audio.rate <= 48000 &&
                    u16(p + 12) == channels * 2 && u32(p + 8) == channels * 2 * audio.rate,
                    "Unsupported voice format");
        } else if (tag(i, "data")) {
            require(!data, "Duplicate WAV data");
            data = p;
            length = n;
        }
        i = p + n + (n & 1);
    }
    require(channels && length && !(length % (2 * channels)), "Invalid WAV samples");
    audio.samples.reserve(length / (2 * channels));
    for (size_t i = data; i < data + length; i += 2 * channels) {
        int value = int16_t(u16(i));
        if (channels == 2)
            value = (value + int16_t(u16(i + 2))) / 2;
        audio.samples.push_back(int16_t(value));
    }
    return audio;
}

struct Pose {
    double x, y, z, yaw, pitch;
};
struct Entry {
    double duration = 0;
    std::string voice, subtitle;
};
struct Shot : Entry {
    Pose pose{};
    std::string ease;
};
struct Cue : Entry {
    int event = -1;
    double delay = 0, due = -1;
    bool fired = false;
};

inline Pose interpolate(const Shot &a, const Shot &b, double age) {
    double u = std::clamp(age / a.duration, 0., 1.);
    if (a.ease == "smooth")
        u *= u * (3 - 2 * u);
    else if (a.ease == "hold")
        u = 0;
    auto mix = [u](double x, double y) { return x + (y - x) * u; };
    const auto &p = a.pose, &q = b.pose;
    return {mix(p.x, q.x), mix(p.y, q.y), mix(p.z, q.z),
            p.yaw + u * std::remainder(q.yaw - p.yaw, 360.), mix(p.pitch, q.pitch)};
}

inline double number(const std::string &text, double low, double high) {
    size_t used = 0;
    double v = std::stod(text, &used);
    require(used == text.size() && v >= low && v <= high, "Invalid cinematic number");
    return v;
}

inline bool voiceName(const std::string &s) {
    if (s.size() <= 4 || s.size() > 52 || s.substr(s.size() - 4) != ".wav")
        return false;
    std::string stem = s.substr(0, s.size() - 4);
    for (char &c : stem) {
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '_' && c != '-')
            return false;
    }
    return stem != "NUL" && stem != "CON" && stem != "AUX" && stem != "PRN" &&
           !(stem.size() == 4 && (stem.substr(0, 3) == "LPT" || stem.substr(0, 3) == "COM") &&
             stem[3] >= '0' && stem[3] <= '9');
}

struct Film {
    std::vector<Shot> intro, outro;
    std::vector<Cue> cues;
    std::map<std::string, Audio> sounds;
    size_t total = 0;
    uint32_t content = 0;
    void include(const Bytes &data) {
        for (auto b : data)
            content = (content ^ b) * 16777619u;
    }

    void parse(const std::string &text, const fs::path &folder, size_t events) {
        require(text.compare(0, 9, "BHDCINE1\n") == 0, "Invalid cinematic header");
        for (size_t pos = 9; pos < text.size();) {
            size_t end = std::min(text.find('\n', pos), text.size());
            require(end - pos <= 1024, "Oversize cinematic row");
            std::vector<std::string> row;
            for (;;) {
                auto split = std::min(text.find('\t', pos), end);
                row.push_back(text.substr(pos, split - pos));
                pos = split + 1;
                if (split == end)
                    break;
            }
            Entry *entry;
            if (row[0] == "cue") {
                require(row.size() == 6 && cues.size() < 128, "Invalid voice cue");
                auto &c = cues.emplace_back();
                c.delay = number(row[1], 0, 3600);
                double event = number(row[2], -1, double(events) - 1);
                require(event == std::floor(event), "Invalid event number");
                c.event = int(event);
                c.duration = number(row[3], .25, 120);
                entry = &c;
            } else {
                require(row.size() == 10 && (row[0] == "intro" || row[0] == "outro"),
                        "Invalid cinematic shot");
                auto &sequence = row[0] == "intro" ? intro : outro;
                require(sequence.size() < 64, "Too many shots");
                auto &s = sequence.emplace_back();
                s.pose = {number(row[1], -32768, 32768), number(row[2], -32768, 32768),
                          number(row[3], -32768, 32768), number(row[4], -360, 360),
                          number(row[5], -89, 89)};
                s.duration = number(row[6], .25, 120);
                s.ease = row[7];
                require(s.ease == "hold" || s.ease == "smooth" || s.ease == "linear",
                        "Unknown camera easing");
                entry = &s;
            }
            entry->subtitle = row.back();
            require(entry->subtitle.size() <= 240 &&
                    std::none_of(entry->subtitle.begin(), entry->subtitle.end(),
                                 [](unsigned char c) { return c < 32 || c == 127; }),
                    "Invalid cinematic subtitle");
#ifdef _WIN32
            require(entry->subtitle.empty() ||
                        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, entry->subtitle.c_str(),
                                            -1, nullptr, 0) > 0, "Invalid subtitle encoding");
#endif
            const auto &name = entry->voice = row[row.size() - 2];
            if (name.empty() || sounds.count(name))
                continue;
            require(voiceName(name), "Expected a local WAV filename");
            auto bytes = read(folder / "voices" / name, std::min<size_t>(8 << 20, (64 << 20) - total));
            include(bytes);
            total += bytes.size();
            sounds.emplace(name, decode(bytes));
        }
    }

    static Film load(fs::path mission, size_t events) {
        mission.replace_extension(".cine");
        Film film;
        if (localFile(mission)) {
            auto b = read(mission, 256 * 1024);
            film.include(b);
            film.parse(std::string(b.begin(), b.end()), mission.parent_path(), events);
        }
        return film;
    }
};

// Sequence time is separate from mission time. Interpolating the observer
// camera does not move the player, consume objectives or trigger a spawn.
struct Playback {
    size_t index = 0;
    bool active = false, ending = false;
    double age = 0, elapsed = 0, until = 0;
    std::string subtitle;

    template<class Play>
    void start(Film &film, bool victory, Play play) {
        ending = victory;
        age = 0;
        index = 0;
        const auto &shots = ending ? film.outro : film.intro;
        active = !shots.empty();
        subtitle.clear();
        if (active)
            play(shots.front());
    }

    template<class Play>
    Pose advance(const Film &film, double dt, Play play) {
        const auto &shots = ending ? film.outro : film.intro;
        age += dt;
        while (age >= shots.at(index).duration) {
            age -= shots[index].duration;
            if (++index == shots.size()) {
                active = false;
                subtitle.clear();
                return {};
            }
            play(shots[index]);
        }
        return interpolate(shots[index], shots[std::min(index + 1, shots.size() - 1)], age);
    }

    template<class Fired, class Play>
    void mission(Film &film, double dt, Fired fired, Play play) {
        elapsed += dt;
        if (elapsed >= until)
            subtitle.clear();
        for (auto &cue : film.cues) {
            if (cue.fired)
                continue;
            if (cue.due < 0 && (cue.event < 0 || fired(cue.event)))
                cue.due = cue.delay + (cue.event < 0 ? 0 : elapsed);
            if (cue.due >= 0 && elapsed >= cue.due) {
                cue.fired = true;
                until = elapsed + cue.duration;
                play(cue);
            }
        }
    }
};
} // namespace bhd::cine
