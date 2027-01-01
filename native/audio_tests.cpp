#include "audio_game.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <thread>
#include <sstream>

using namespace bhd;
using namespace bhd::audio;
using Block = Mixer::Block;

static Clip tone(size_t frames = 1024, unsigned rate = 48000, int level = 9000) {
    auto clip = std::make_shared<Dialogue>();
    clip->rate = rate;
    clip->samples.assign(frames, int16_t(level));
    return clip;
}
static int energy(const Block &pcm, int n, int c) {
    int result = 0;
    for (size_t i = 0; i < Mixer::framesPerBlock; ++i)
        result += std::abs(int(pcm[i * n + c]));
    return result;
}
static Block event(Options options, Point point, double heading = 0, bool underwater = false) {
    Mixer mixer;
    Player p(Object{});
    p.heading = heading;
    p.submerged = underwater;
    mixer.configure(options);
    mixer.listen(p);
    assert(mixer.play(tone(), Bus::World, .8f, {point, 360}));
    Block pcm{};
    assert(mixer.render(pcm));
    return pcm;
}

static void spatial() {
    auto mono = event({0}, {8, 0, 0});
    assert(mono == event({0}, {-8, 0, 0}) && energy(mono, 1, 0) > 0);
    auto stereo = event({1}, {8, 0, 0});
    assert(energy(stereo, 2, 1) > 3 * energy(stereo, 2, 0));
    assert(event({1}, {8, 0, 0}, 180) == event({1}, {-8, 0, 0}));
    assert(energy(event({2}, {120, 0, 0}), 2, 1) < energy(stereo, 2, 1) / 3);
    assert(energy(event({2}, {361, 0, 0}), 2, 1) == 0);
    assert(event({2}, {0, -8, 0})[0] < event({2}, {0, 8, 0})[0]);
    assert(event({2}, {0, 0, 8})[0] < event({2}, {0, 8, 0})[0]);
    assert(event({2}, {0, 8, 0}, 0, true)[0] < event({2}, {0, 8, 0})[0]);
    auto headphones = event({3}, {8, 0, 0});
    assert(headphones[1] > 0 && headphones[0] == 0 && headphones[60] == 0 && headphones[62] > 0);
    Mixer impulse;
    impulse.configure({3});
    assert(impulse.play(tone(1), Bus::World, 1.f, {{8, 0, 0}, 360}));
    Block pulse{};
    assert(impulse.render(pulse) && pulse[1] > 0 && pulse[60] == 0 && pulse[62] > 0);
    assert(!impulse.render(pulse));
    auto reverse = event({3}, {-8, 0, 0});
    for (size_t i = 0; i < 1024; i += 2) {
        assert(reverse[i] == headphones[i + 1]);
        assert(reverse[i + 1] == headphones[i]);
    }
    for (int mode : {4, 5}) {
        int n = Options{mode}.channels();
        auto front = event({mode}, {0, 8, 0});
        assert(energy(front, n, 2) > 0 && energy(front, n, 3) > 0);
        assert(!energy(front, n, 0) && !energy(front, n, 1) && !energy(front, n, 4));
        auto rear = event({mode}, {0, -8, 0});
        assert(energy(rear, n, 4) > 0 && energy(rear, n, 4) == energy(rear, n, 5));
        assert(!energy(rear, n, 0) && !energy(rear, n, 1) && !energy(rear, n, 2));
    }
    auto side = event({5}, {8, 0, 0});
    assert(energy(side, 8, 7) && !energy(side, 8, 6) && !energy(side, 8, 1));
    Mixer mixer;
    Block out{};
    mixer.configure({5});
    Player p(Object{});
    assert(mixer.play(tone(), Bus::World, .6f, {{8, 0, 0}, 360}));
    mixer.listen(p);
    assert(mixer.render(out) && energy(out, 8, 7) > 0);
    p.heading = 180;
    mixer.listen(p);
    assert(mixer.render(out) && energy(out, 8, 6) > 0 && !energy(out, 8, 7));
}

static void controls() {
    Mixer mixer;
    Block pcm{};
    Options opts;
    assert(!mixer.play({}, Bus::World));
    assert(!mixer.play(tone(0), Bus::World));
    assert(!mixer.play(tone(32, 0), Bus::World));
    assert(!mixer.play(tone(), Bus::World, std::numeric_limits<float>::quiet_NaN()));
    assert(mixer.play(tone(256, 24000), Bus::Weapon));
    assert(mixer.render(pcm) && energy(pcm, 2, 0));
    assert(!mixer.render(pcm) && !energy(pcm, 2, 0));
    assert(mixer.play(tone(3), Bus::Weapon, 1, {}, true));
    mixer.suspend(true);
    assert(!mixer.render(pcm));
    mixer.suspend(false);
    assert(mixer.render(pcm));
    auto base = energy(pcm, 2, 0);
    opts.effects = 0;
    mixer.configure(opts);
    assert(mixer.render(pcm) && !energy(pcm, 2, 0));
    assert(mixer.play(tone(), Bus::Speech));
    assert(mixer.render(pcm) && energy(pcm, 2, 0) == base);
    mixer.pause(Bus::Speech, true);
    assert(mixer.render(pcm) && !energy(pcm, 2, 0));
    opts.voice = 0;
    mixer.configure(opts);
    mixer.pause(Bus::Speech, false);
    assert(mixer.render(pcm) && !energy(pcm, 2, 0));
    mixer.stop(Bus::Weapon);
    assert(!mixer.render(pcm));
    assert(mixer.play(tone(), Bus::Water));
    opts.ambience = 0;
    mixer.configure(opts);
    assert(mixer.render(pcm) && !energy(pcm, 2, 0));
    opts = {};
    opts.master = 0;
    mixer.configure(opts);
    assert(mixer.render(pcm) && !energy(pcm, 2, 0));
    opts.master = 80;
    opts.night = true;
    mixer.configure(opts);
    assert(mixer.play(tone(), Bus::Narration));
    assert(mixer.render(pcm) && energy(pcm, 2, 0) > base);
    mixer.reset();
    opts.reverb = 100;
    mixer.configure(opts);
    assert(mixer.play(tone(8), Bus::World));
    assert(mixer.render(pcm));
    for (int i = 0; i < 2; ++i)
        assert(mixer.render(pcm) && !energy(pcm, 2, 0));
    assert(mixer.render(pcm) && energy(pcm, 2, 0) > 0);
    for (int i = 0; i < 48; ++i)
        mixer.render(pcm);
    assert(!mixer.render(pcm));
    mixer.reset();
    mixer.configure({});
    auto full = tone(512, 48000, 32767);
    for (int i = 0; i < 29; ++i)
        assert(mixer.play(full, Bus::World, .5f));
    assert(!mixer.play(full, Bus::World, .1f));
    assert(mixer.play(full, Bus::World, 1.f));
    assert(mixer.play(full, Bus::Speech));
    assert(mixer.render(pcm) && pcm[0] > 30000 && pcm[0] < 32767);
    std::thread backend([&] {
        for (int i = 0; i < 128; ++i)
            mixer.render(pcm);
    });
    for (int i = 0; i < 128; ++i) {
        mixer.configure({i % 6});
        mixer.play(full, Bus::World);
    }
    backend.join();
}

static void soundtrack() {
    std::string bank(56 + 4104, '\0');
    auto put = [&](size_t i, unsigned x) {
        for (int j = 0; j < 4; ++j)
            bank[i + j] = char(x >> (8 * j));
    };
    bank.replace(0, 4, "SBF0");
    put(4, 256);
    put(8, 1);
    put(16, 24);
    put(20, 1);
    bank.replace(24, 4, "TEST");
    put(40, 56);
    put(44, 4104);
    put(48, 4104);
    put(56, 2);
    bank[64] = char(132);
    bank[65] = char(120);
    auto read = [&] {
        std::istringstream input(bank);
        return readMusic(input, "TEST", false);
    };
    auto frame = read();
    assert(frame && frame->size() == 1);
    assert(frame->front()[0] == 1024 && frame->front()[1] == -2048);
    Mixer mixer;
    Block output{};
    mixer.soundtrack(frame, true);
    assert(mixer.render(output) && output[0] > 0 && output[1] < 0);
    mixer.soundtrack(std::make_shared<MusicFrames>(22050, frame->front()), false);
    mixer.suspend(true);
    assert(!mixer.render(output));
    mixer.suspend(false);
    for (int i = 0; i < 94; ++i)
        assert(mixer.render(output));
    assert(output[2 * 383] && !output[2 * 384] && !mixer.render(output));
    put(56, 4095);
    assert(!read());
    put(56, 4098);
    assert(!read());
    put(56, 2);
    bank[60] = 8;
    assert(!read());
    bank[60] = 0;
    put(40, 0xffffffff);
    assert(!read());
    put(40, 56);
    bank.pop_back();
    assert(!read());
}

static void retail(const std::filesystem::path &root) {
    if (std::filesystem::exists(root / "menumus.sbf")) {
        auto title = loadMusic(root, "MENU");
        assert(title && title->size() > 140 * 22050);
    }
    for (auto cue : {"FAIL_1", "WIN_4", "colofail", "colosucc", "iranfail", "iransucc"}) {
        if (std::filesystem::exists(root / (cue[0] < 'a' ? "gamemus.sbf" : "EXP1.sbf")))
            assert(loadMusic(root, cue));
    }
    for (const auto &code : catalog(root)) {
        if (code == "BH00" || code == "BH20")
            continue;
        if (!std::filesystem::exists(root / (code.front() == 'T' ? "EXP1.sbf" : "gamemus.sbf")))
            continue;
        auto music = loadMusic(root, code);
        if (!music)
            std::cerr << "Missing music for " << code << '\n';
        assert(music && !music->empty());
    }
    for (auto name : {"WPN_CAR15AUTO", "WPN_CAR15M203AUTO", "WPN_M16BURST", "WPN_M16M203BURST",
                      "WPN_MP5", "WPN_M21", "WPN_Barret", "WPN_M60", "WPN_M249SAW", "WPN_G3AUTO",
                      "WPN_G36AUTO", "h50cal", "ug50cal", "minigun"}) {
        auto profile = rifleProfile(name);
        if (!std::filesystem::exists(root / profile.archive))
            continue;
        for (auto file : {profile.sound, profile.loop, profile.tail}) {
            if (!file)
                continue;
            auto clip = audio::load(root / profile.archive, file);
            assert(clip && !clip->samples.empty());
            Mixer m;
            assert(m.play(clip, Bus::Weapon));
            Block pcm{};
            bool heard = false;
            while (m.render(pcm))
                heard |= energy(pcm, 2, 0) > 0;
            assert(heard);
        }
    }
}
int main(int argc, char **argv) {
    soundtrack();
    spatial();
    controls();
    if (argc == 2)
        retail(argv[1]);
    std::cout << "Audio routing, levels, effects and channel limits passed\n";
}
