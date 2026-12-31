#pragma once
#include "dialogue.hpp"
#include <array>
#include <cmath>

namespace bhd {
// Short, independent stereo mix for nearby AI. A single waveOut stream can
// overlap several reports without replacing the local gun or radio buffers.
class Gunfire {
    // The retail archive has no explicitly named RPG report. Pair the
    // available near and distant launcher cues with separate blast cues.
    static constexpr const char *files[] = {
        "ak2_21.wav",   "akdist1.wav",  "gsm16nr7.wav", "gsm16d1.wav",
        "splash1.wav",  "fswatrl1.wav", "fswatrr1.wav", "fswatrl2.wav",
        "fswatrr2.wav", "fswatrl3.wav", "fswatrr3.wav", "at4n1.wav",
        "at4f3.wav",    "expl2.wav",    "explf2.wav",   "gsmgahh.wav"};
    std::array<Dialogue, std::size(files)> sounds;
    unsigned step = 0;
    struct Shot {
        size_t sound, cursor;
        double left, right;
    };
    std::vector<Shot> shots;

  public:
    static constexpr size_t channels = 12;
    static constexpr unsigned rate = 22050;
    using Block = std::array<int16_t, 2 * 512>;

    explicit Gunfire(const std::filesystem::path &root) {
        for (size_t i = 0; i < sounds.size(); ++i) {
            auto &s = sounds[i];
            try {
                if (!s.decode(member(root / "localres.pff", files[i])) || s.rate != rate)
                    s.samples.clear();
            } catch (const std::runtime_error &) {
                s.samples.clear();
            }
        }
    }

    bool active() const { return !shots.empty(); }
    void clear() { shots.clear(); }
    void add(const Player &p, const Object &o) {
        double x = o.x - p.x, y = o.y - p.y, z = o.z - p.z;
        double d = std::hypot(x, y, z);
        if (!(d < 360) || !std::isfinite(p.heading))
            return;
        double a = p.heading * .017453292519943295;
        double pan = .88 * (x * std::cos(a) - y * std::sin(a)) / std::max(1., d);
        double volume = .42 * (1 - d / 360) / (1 + d / 45);
        // Type -1 reports carry impact coordinates independently of the shooter.
        size_t base = o.team == 1 ? 2 : 0;
        if (o.type == 1698)
            base = 11;
        else if (o.type == 1232)
            base = 15;
        else if (o.type == -1)
            base = 13;
        size_t sound = base + (base != 15 && d >= 75);
        if (sounds[sound].samples.empty())
            return;
        Shot shot{sound, 0, volume * std::sqrt((1 - pan) * .5), volume * std::sqrt((1 + pan) * .5)};
        if (shots.size() < channels) {
            shots.push_back(shot);
            return;
        }
        auto gain = [](const Shot &s) { return s.left * s.left + s.right * s.right; };
        auto quiet =
            std::min_element(shots.begin(), shots.end(),
                             [&](const Shot &l, const Shot &r) { return gain(l) < gain(r); });
        if (gain(shot) > gain(*quiet))
            *quiet = shot;
    }

    void water(WaterSound sound) {
        if (sound == WaterSound::Silent || shots.size() >= channels)
            return;
        bool entry = sound == WaterSound::Entry;
        size_t index = entry ? 4 : 5 + 2 * (step / 2 % 3) + (sound == WaterSound::Right);
        if (!entry)
            ++step;
        if (!sounds[index].samples.empty()) {
            double gain = entry ? .48 : .26;
            shots.push_back({index, 0, gain, gain});
        }
    }
    void mix(Block &output) {
        std::array<int, std::tuple_size<Block>::value> sum{};
        for (auto &voice : shots) {
            auto &samples = sounds[voice.sound].samples;
            size_t n = std::min(output.size() / 2, samples.size() - voice.cursor);
            for (size_t j = 0; j < n; ++j) {
                auto v = samples[voice.cursor++];
                sum[2 * j] += int(v * voice.left);
                sum[2 * j + 1] += int(v * voice.right);
            }
        }
        for (size_t j = 0; j < output.size(); ++j)
            output[j] = int16_t(std::clamp(sum[j], -32768, 32767));
        shots.erase(std::remove_if(
                        shots.begin(), shots.end(),
                        [&](const Shot &s) { return s.cursor == sounds[s.sound].samples.size(); }),
                    shots.end());
    }
};
} // namespace bhd
