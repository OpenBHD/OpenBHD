#pragma once
#include "audio_options.hpp"
#include "audio_music.hpp"
#include "dialogue.hpp"
#include <array>
#include <cmath>
#include <memory>
#include <mutex>

namespace bhd::audio {
using Clip = std::shared_ptr<const Dialogue>;
enum class Bus { Weapon, World, Water, Speech, Narration };
struct Point {
    double x = 0, y = 0, z = 0;
};
struct Spatial {
    Point position;
    float range = 0;
};

// All sources and effects share one clock. Samples are decoded on the game thread.
class Mixer {
    struct Voice {
        Clip clip;
        Bus bus{};
        Spatial source{};
        double cursor = 0;
        float level = 0, air = 0, shadow = 0;
        bool active = false, paused = false, loop = false;
        std::array<float, 64> history{};
        unsigned head = 0, drain = 0;
    };
    struct Route {
        std::array<float, 8> gains{};
        int farEar = -1;
        float delay = 0, filter = 1, shadow = 1;
    };
    struct Listener {
        Point at{};
        double sine = 0, cosine = 1;
        bool submerged = false;
    } ear;
    Music music;
    size_t musicFrame = 0;
    unsigned phase = 0;
    size_t loopFrame = 0;
    Music queued;
    size_t nextLoop = 0, transition = 0;
    bool switching = false;
    // Integer phase keeps the 22050 Hz track locked to the output clock.
    void mixMusic(float *buffer, int n) {
        const float gain = float(opts.music) / (100.f * 32768.f);
        for (size_t i = 0; i < framesPerBlock && musicFrame < music->size(); ++i) {
            const auto &a = (*music)[musicFrame];
            const auto &b = switching && musicFrame + 1 == transition ? queued->front()
                            : musicFrame + 1 < music->size() ? (*music)[musicFrame + 1]
                            : loopFrame < music->size() ? (*music)[loopFrame] : a;
            for (int c = 0; c < 2; ++c) {
                float s = a[c] + (b[c] - a[c]) * (float(phase) / sampleRate);
                buffer[i * n + (n == 1 ? 0 : c)] += gain * s * (n == 1 ? .5f : 1.f);
            }
            phase += 22050;
            if (phase >= sampleRate) {
                phase -= sampleRate;
                ++musicFrame;
                if (switching && musicFrame == transition) {
                    // Keep the old buffer alive until the game thread takes it.
                    music.swap(queued);
                    switching = false;
                    musicFrame = 0;
                    loopFrame = nextLoop;
                } else if (musicFrame == music->size() && loopFrame < music->size()) {
                    musicFrame = loopFrame;
                }
            }
        }
    }
    Options opts;
    std::array<Voice, 32> voices{};
    std::array<float, 1913> echoL{};
    std::array<float, 2297> echoR{};
    size_t tapL = 0, tapR = 0;
    float bass = 0;
    unsigned tail = 0;
    bool paused = false;
    mutable std::mutex lock;

    // FL FR FC LFE BL BR [SL SR], matching SDL3 and WAVEFORMATEXTENSIBLE.
    static void surround(Route &r, double azimuth, int n) {
        struct Speaker {
            double angle;
            int channel;
        };
        static constexpr Speaker five[] = {{-250, 5}, {-110, 4}, {-30, 0}, {0, 2},
                                           {30, 1},   {110, 5},  {250, 4}};
        static constexpr Speaker seven[] = {{-210, 5}, {-150, 4}, {-90, 6}, {-30, 0}, {0, 2},
                                            {30, 1},   {90, 7},   {150, 5}, {210, 4}};
        const auto *ring = n == 6 ? five : seven;
        for (int i = 1; i <= n; ++i) {
            if (azimuth > ring[i].angle)
                continue;
            double angle =
                1.5707963267948966 * (azimuth - ring[i - 1].angle) / (ring[i].angle - ring[i - 1].angle);
            r.gains[ring[i - 1].channel] = float(std::cos(angle));
            r.gains[ring[i].channel] = float(std::sin(angle));
            break;
        }
    }
    Route route(const Voice &v) const {
        Route out;
        int n = opts.channels();
        bool speech = v.bus == Bus::Speech || v.bus == Bus::Narration;
        float gain = v.level * .01f *
                     float(speech                ? opts.voice
                           : v.bus == Bus::Water ? opts.ambience
                                                 : opts.effects);
        double right = 0, forward = 1, side = 0;
        if (v.source.range > 0) {
            auto pos = v.source.position;
            double x = pos.x - ear.at.x, y = pos.y - ear.at.y, z = pos.z - ear.at.z;
            double d = std::hypot(x, y, z);
            if (!std::isfinite(d) || d > v.source.range)
                return out;
            right = x * ear.cosine - y * ear.sine;
            forward = x * ear.sine + y * ear.cosine;
            side = std::clamp(right / std::max(1., d), -1., 1.);
            gain *=
                speech ? float(1. / (1. + d / 75.)) : float((1. - d / v.source.range) / (1. + d / 45.));
            if (opts.mode >= 2) {
                double behind = std::max(0., -forward / std::max(1., d));
                out.filter =
                    float(1. / (1. + d * .009 + behind * 1.7 + std::abs(z) / std::max(1., d) * .45));
                if (opts.mode == 3) {
                    // Up to 650 microseconds of interaural delay with a filtered far ear.
                    out.delay = float(std::abs(side) * .00065 * sampleRate);
                    out.farEar = side > 0 ? 0 : 1;
                    out.shadow = float(1. / (1. + std::abs(side) * 5.));
                }
            }
        }
        if (ear.submerged && !speech)
            out.filter = std::min(out.filter, .09f);
        if (n == 1)
            out.gains[0] = 1;
        else if (n > 2 && v.source.range > 0)
            surround(out, std::atan2(right, forward) * 57.29577951308232, n);
        else if (n > 2 && speech)
            out.gains[2] = 1;
        else {
            double pan = side * (opts.mode == 3 ? .64 : .88);
            out.gains[0] = float(std::sqrt((1 - pan) * .5));
            out.gains[1] = float(std::sqrt((1 + pan) * .5));
        }
        for (auto &g : out.gains)
            g *= gain;
        return out;
    }

    static float sample(Voice &v) {
        auto &data = v.clip->samples;
        const size_t i = size_t(v.cursor);
        float frac = float(v.cursor - double(i));
        float a = float(data[i]), b = float(data[i + 1 < data.size() ? i + 1 : v.loop ? 0 : i]);
        v.cursor += double(v.clip->rate) / sampleRate;
        if (v.cursor >= double(data.size())) {
            if (v.loop)
                v.cursor = std::fmod(v.cursor, double(data.size()));
            else
                v.active = false;
        }
        return (a + (b - a) * frac) * (1.f / 32768);
    }
    void mix(Voice &v, float *output, size_t frames, int n) {
        auto r = route(v);
        for (size_t i = 0; i < frames && v.active; ++i) {
            float value = 0;
            if (v.drain) {
                v.active = --v.drain != 0;
            } else {
                value = sample(v);
                // Finish the far ear even when the source ends inside its delay window.
                if (!v.active && r.farEar >= 0) {
                    v.active = true;
                    v.drain = unsigned(v.history.size());
                }
            }
            v.air += r.filter * (value - v.air);
            float delayed = v.air;
            if (r.farEar >= 0) {
                v.history[v.head] = v.air;
                unsigned offset = unsigned(r.delay);
                float t = r.delay - float(offset);
                float a = v.history[(v.head - offset) & 63], b = v.history[(v.head - offset - 1) & 63];
                v.shadow += r.shadow * (a + (b - a) * t - v.shadow);
                delayed = v.shadow;
                v.head = (v.head + 1) & 63;
            }
            for (int c = 0; c < n; ++c)
                output[i * size_t(n) + c] += (c == r.farEar ? delayed : v.air) * r.gains[c];
        }
    }
    void finish(float *frame, int16_t *out, int n) {
        if (n > 2) {
            float sum = 0;
            for (int c = 0; c < n; ++c)
                if (c != 3)
                    sum += frame[c];
            bass += .0156f * (sum - bass); // 120 Hz LFE feed at 48 kHz
            frame[3] = .25f * bass;
        }
        if (opts.reverb > 0) {
            float l = echoL[tapL], r = echoR[tapR];
            float mid = n > 2 ? frame[2] * .5f : 0;
            echoL[tapL] = frame[0] + mid + r * .33f;
            echoR[tapR] = frame[n == 1 ? 0 : 1] + mid + l * .35f;
            tapL = (tapL + 1) % echoL.size();
            tapR = (tapR + 1) % echoR.size();
            float wet = .0035f * float(opts.reverb);
            frame[n > 2 ? 4 : 0] += l * wet;
            frame[n > 2 ? 5 : n == 1 ? 0 : 1] += r * wet;
        }
        for (int c = 0; c < n; ++c) {
            float v = frame[c];
            if (opts.night)
                v = 2.4f * v / (1 + 2.4f * std::abs(v));
            v *= float(opts.master) * .01f;
            // Smoothly limit overlapping peaks without changing quieter sounds.
            float peak = std::abs(v);
            if (peak > .8f)
                v = std::copysign(1.f - .2f / (1.f + 5.f * (peak - .8f)), v);
            out[c] = int16_t(v * 32767.f);
        }
    }
    void resetRoom() {
        echoL.fill(0);
        echoR.fill(0);
        tail = 0;
        bass = 0;
    }

  public:
    static constexpr int sampleRate = 48000;
    static constexpr size_t framesPerBlock = 512;
    using Block = std::array<int16_t, framesPerBlock * 8>;
    void configure(Options next) {
        std::lock_guard<std::mutex> guard(lock);
        if (opts.mode != next.mode || (!next.reverb && opts.reverb))
            resetRoom();
        opts = next;
    }
    void listen(const Player &p) {
        double a = p.heading * .017453292519943295;
        if (!std::isfinite(a))
            return;
        Listener l{{p.x, p.y, p.z}, std::sin(a), std::cos(a), p.submerged};
        std::lock_guard<std::mutex> guard(lock);
        ear = l;
    }
    bool play(Clip clip, Bus bus, float gain = 1, Spatial position = {}, bool loop = false) {
        if (!clip || clip->samples.empty() || clip->rate < 4000 || clip->rate > 96000 ||
            !std::isfinite(gain) || gain <= 0 || gain > 1 || !std::isfinite(position.range) ||
            position.range < 0)
            return false;
        std::lock_guard<std::mutex> guard(lock);
        auto slot = voices.end();
        bool exclusive = bus == Bus::Narration || bus == Bus::Speech || bus == Bus::Weapon;
        // Reserve independent channels for the player, dialogue and cinematic narration.
        if (exclusive)
            slot = voices.begin() + (bus == Bus::Weapon ? 0 : bus == Bus::Speech ? 1 : 2);
        else {
            slot = std::find_if(voices.begin() + 3, voices.end(), [](auto &v) { return !v.active; });
            if (slot == voices.end()) {
                auto priority = [&](const Voice &v) {
                    const auto r = route(v);
                    return *std::max_element(r.gains.begin(), r.gains.end());
                };
                slot = std::min_element(
                    voices.begin() + 3, voices.end(),
                    [&](const auto &a, const auto &b) { return priority(a) < priority(b); });
                Voice proposed{};
                proposed.level = gain;
                proposed.bus = bus;
                proposed.source = position;
                if (priority(proposed) <= priority(*slot))
                    return false;
            }
        }
        *slot = {};
        slot->clip = std::move(clip);
        slot->bus = bus;
        slot->source = position;
        slot->level = gain;
        slot->active = true;
        slot->loop = loop;
        return true;
    }
    void pause(Bus bus, bool value) {
        std::lock_guard<std::mutex> guard(lock);
        for (auto &v : voices)
            if (v.bus == bus)
                v.paused = value;
    }
    void suspend(bool value) {
        std::lock_guard<std::mutex> guard(lock);
        paused = value;
    }
    void stop(Bus bus) {
        std::lock_guard<std::mutex> guard(lock);
        for (auto &v : voices)
            if (v.bus == bus)
                v = {};
    }
    void soundtrack(Music track, size_t loopStart) {
        std::lock_guard<std::mutex> guard(lock);
        music = std::move(track);
        musicFrame = phase = 0;
        loopFrame = loopStart;
        switching = false;
        queued.reset();
    }
    size_t musicCursor() {
        std::lock_guard<std::mutex> guard(lock);
        return musicFrame;
    }
    bool queueMusic(Music track, size_t loopStart, size_t boundary) {
        std::lock_guard<std::mutex> guard(lock);
        if (!track || track->empty() || !music || switching || boundary > music->size())
            return false;
        if (boundary == loopFrame && boundary <= musicFrame)
            boundary = music->size();
        if (boundary <= musicFrame && boundary <= loopFrame)
            return false;
        queued = std::move(track);
        nextLoop = loopStart;
        transition = boundary;
        switching = true;
        return true;
    }
    bool musicTransitioned() {
        std::lock_guard<std::mutex> guard(lock);
        if (switching || !queued)
            return false;
        queued.reset();
        return true;
    }
    void reset() {
        std::lock_guard<std::mutex> guard(lock);
        resetRoom();
        voices = {};
        music.reset();
        switching = false;
        queued.reset();
    }
    // Caller provides space for 512 frames in the configured channel layout.
    bool render(Block &out) {
        std::lock_guard<std::mutex> guard(lock);
        out.fill(0);
        if (paused)
            return false;
        bool active =
            std::any_of(voices.begin(), voices.end(), [](auto &v) { return v.active && !v.paused; });
        bool playing = music && musicFrame < music->size();
        if (!active && !playing && !tail)
            return false;
        int n = opts.channels();
        std::array<float, framesPerBlock * 8> buffer{};
        for (auto &v : voices)
            if (v.active && !v.paused)
                mix(v, buffer.data(), framesPerBlock, n);
        if (active || playing)
            tail = opts.reverb ? 48 : 0;
        else if (tail)
            --tail;
        if (playing)
            mixMusic(buffer.data(), n);
        for (size_t i = 0; i < framesPerBlock; ++i)
            finish(buffer.data() + i * n, out.data() + i * n, n);
        if (!tail && !active && !playing)
            resetRoom();
        return true;
    }
};
} // namespace bhd::audio
