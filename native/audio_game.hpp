#pragma once
#include "audio_mixer.hpp"
#include "gameplay.hpp"
#include "wac.hpp"

namespace bhd::audio {
inline Clip decode(const Bytes &bytes) {
    if (bytes.empty() || bytes.size() > 16u * 1024 * 1024)
        return {};
    auto pcm = std::make_shared<Dialogue>();
    return pcm->decode(bytes) ? pcm : Clip{};
}
inline Clip load(const std::filesystem::path &archive, const char *name) {
    if (!name)
        return {};
    try {
        return decode(member(archive, name));
    } catch (const std::runtime_error &) {
        return {};
    }
}

template <class Game>
std::string_view missionCue(const Game &game, std::string_view code) {
    if (code.empty() || !game.ended())
        return code;
    bool won = game.scene.missionEvents().result == EventRuntime::Result::BlueWin;
    if (code.substr(0, 2) == "BH")
        return won ? "WIN_4" : "FAIL_1";
    if (code.substr(0, 2) != "TS")
        return {};
    if (code <= "TS05")
        return won ? "colosucc" : "colofail";
    return won ? "iransucc" : "iranfail";
}

template <class Output> class GameAudio {
    Mixer mixer;
    std::string musicCode;
    bool inTitle = false;
    Output device;
    const bool enabled = !muted();
    std::array<Clip, 16> sounds{};
    Clip shot, repeat, tail;
    unsigned step = 0;
    bool looping = false, suspended = false;
    int requested = 0, actual = 0;
    bool play(Clip clip, Bus bus, float gain = 1.f, Spatial source = {}, bool loop = false) {
        if (!enabled || !clip || (suspended && bus != Bus::Narration))
            return false;
        if (!requested)
            configure();
        if (!actual || !mixer.play(std::move(clip), bus, gain, source, loop))
            return false;
        if (!suspended)
            device.wake();
        return true;
    }
    void configure() {
        Options opts = settings();
        if (requested != opts.channels()) {
            device.close();
            requested = opts.channels();
            // The output worker can start rendering during open.
            mixer.configure(opts);
            actual = device.open(mixer, requested);
            if (!actual && requested > 2) {
                opts.mode = 2;
                mixer.configure(opts);
                actual = device.open(mixer, 2);
            }
            if (actual && !suspended)
                device.wake();
            return;
        }
        if (actual == 2 && requested > 2)
            opts.mode = 2;
        mixer.configure(opts);
    }

  public:
    explicit GameAudio(const std::filesystem::path &root) {
        if (!enabled)
            return;
        static constexpr const char *files[] = {
            "ak2_21.wav",   "akdist1.wav",  "gsm16nr7.wav", "gsm16d1.wav",
            "splash1.wav",  "fswatrl1.wav", "fswatrr1.wav", "fswatrl2.wav",
            "fswatrr2.wav", "fswatrl3.wav", "fswatrr3.wav", "at4n1.wav",
            "at4f3.wav",    "expl2.wav",    "explf2.wav",   "gsmgahh.wav"};
        for (size_t i = 0; i < sounds.size(); ++i)
            sounds[i] = load(root / "localres.pff", files[i]);
    }
    void frame(const std::filesystem::path &root, std::string_view code, bool title,
               bool pause) {
        if (!enabled)
            return;
        if (title && !inTitle)
            reset();
        inTitle = title;
        if (title)
            code = "MENU";
        if (!settings().music)
            code = {};
        if (musicCode != code) {
            musicCode = code;
            auto track = loadMusic(root, code);
            if (track && !requested)
                configure();
            mixer.soundtrack(std::move(track), title);
            if (actual && !pause)
                device.wake();
        }
        sync(pause);
    }
    void sync(bool pause = false) {
        if (!enabled)
            return;
        if (requested)
            configure();
        if (suspended != pause) {
            suspended = pause;
            mixer.suspend(pause);
            if (pause)
                stopLoop(false);
            else if (actual)
                device.wake();
        }
    }
    void reset() {
        mixer.reset();
        inTitle = false;
        musicCode.clear();
        looping = false;
        step = 0;
    }
    void equip(const std::filesystem::path &root, const RifleProfile &profile) {
        if (!enabled)
            return;
        mixer.stop(Bus::Weapon);
        looping = false;
        auto archive = root / profile.archive;
        shot = load(archive, profile.sound);
        repeat = load(archive, profile.loop);
        tail = load(archive, profile.tail);
    }
    void stopLoop(bool finish) {
        if (!looping)
            return;
        looping = false;
        mixer.stop(Bus::Weapon);
        if (finish)
            play(tail, Bus::Weapon);
    }
    void weapon(bool fired, bool held) {
        if (!held)
            stopLoop(true);
        if (!fired)
            return;
        if (repeat && held) {
            if (!looping)
                looping = play(repeat, Bus::Weapon, 1, {}, true);
        } else
            play(shot, Bus::Weapon);
    }
    void stop() {
        mixer.stop(Bus::World);
        mixer.stop(Bus::Water);
        mixer.stop(Bus::Weapon);
        looping = false;
    }
    void tick(const Player &p, const std::vector<Object> &actors) {
        if (!enabled || suspended)
            return;
        mixer.listen(p);
        if (p.waterSound != WaterSound::Silent) {
            bool entry = p.waterSound == WaterSound::Entry;
            size_t i = entry ? 4 : 5 + 2 * (step / 2 % 3) + (p.waterSound == WaterSound::Right);
            if (!entry)
                ++step;
            play(sounds[i], Bus::Water, entry ? .68f : .37f);
        }
        for (const auto &o : actors) {
            double d = std::hypot(o.x - p.x, o.y - p.y, o.z - p.z);
            if (!(d < 360))
                continue;
            size_t base = o.type == 1698   ? 11
                          : o.type == 1232 ? 15
                          : o.type == -1   ? 13
                          : o.team == 1    ? 2
                                           : 0;
            play(sounds[base + (base != 15 && d >= 75)], Bus::World, .42f, {{o.x, o.y, o.z}, 360});
        }
    }
    void speak(const Player &p, const std::vector<Object> &actors,
               const std::vector<WacRuntime::AudioRequest> &requests) {
        if (!enabled || suspended)
            return;
        mixer.listen(p);
        for (auto &request : requests) {
            if (!request.bytes)
                continue;
            Spatial source;
            if (request.distance > 0 && request.target != 10000) {
                auto it = std::find_if(actors.begin(), actors.end(),
                                       [&](const Object &o) { return o.id == request.target; });
                if (it == actors.end() ||
                    std::hypot(it->x - p.x, it->y - p.y, it->z - p.z) > request.distance)
                    continue;
                source = {{it->x, it->y, it->z}, float(request.distance)};
            }
            play(decode(*request.bytes), Bus::Speech, 1, source);
        }
    }
    struct Voice {
        GameAudio &owner;
        Bus bus;
        void pause(bool value) {
            owner.mixer.pause(bus, value);
            if (!value && owner.actual)
                owner.device.wake();
        }
        void stop() { owner.mixer.stop(bus); }
        template <class PCM> void play(const PCM &clip) {
            if (owner.enabled)
                owner.play(std::make_shared<Dialogue>(Dialogue{clip.rate, clip.samples}), bus);
        }
    };
};
} // namespace bhd::audio
