#include "cinematics.hpp"
#include <cassert>
#include <chrono>
#include <iostream>

using namespace bhd;
using namespace bhd::cine;

template<class F>
static void reject(F check) {
    try {
        check();
    } catch (const std::exception &) {
        return;
    }
    assert(false);
}

int main() {
    const std::string header = "BHDCINE1\n";
    const std::string shot = "intro\t0\t0\t0\t350\t10\t2\tsmooth\t\tFirst\n";
    Film film;
    film.parse(header + shot +
               "intro\t20\t50\t0\t10\t30\t1\thold\t\tSecond\n"
               "outro\t0\t0\t0\t-10\t0\t5\tlinear\t\tVictory\n"
               "cue\t3\t-1\t2\t\tTimed\n"
               "cue\t1\t2\t5\t\tAfter event\n", {}, 3);
    Playback p;
    int played = 0;
    auto play = [&](const Entry &entry) { ++played; p.subtitle = entry.subtitle; };
    p.start(film, false, play);
    auto c = p.advance(film, 1., play);
    assert(p.active && c.x == 10 && c.y == 25 && c.yaw == 360 && c.pitch == 20);
    c = p.advance(film, 1.5, play);
    assert(c.x == 20 && p.subtitle == "Second" && played == 2);
    p.advance(film, .5, play);
    assert(!p.active && p.elapsed == 0);
    bool ready = false;
    auto event = [&](int id) { return id == 2 && ready; };
    p.mission(film, 3., event, play);
    assert(played == 3 && p.subtitle == "Timed");
    ready = true;
    p.mission(film, .25, event, play);
    ready = false;
    p.mission(film, .99, event, play);
    assert(played == 3);
    p.mission(film, .02, event, play);
    assert(played == 4 && p.subtitle == "After event");
    ready = true;
    p.mission(film, 6., event, play);
    assert(played == 4 && p.subtitle.empty());
    p.start(film, true, play);
    assert(p.active && p.subtitle == "Victory");
    p.advance(film, 10., play);
    assert(!p.active);
    for (auto bad : {"cue\t0\t3\t1\t\tbad event", "cue\tnan\t0\t1\t\tbad delay",
                     "cue\t1\t0\t0\t\tbad duration", "outro\tbad", "intro\t", "invalid"})
        reject([&]{ Film{}.parse(header + bad, {}, 3); });
    for (auto bad : {"C:\\audio.wav", "../file.wav", "a/b.wav", "aux.wav", "COM1.wav", "music.mp3"})
        assert(!voiceName(bad));
    assert(voiceName("Radio_02.wav"));

    Bytes wav(48);
    std::memcpy(wav.data(), "RIFF\x28\0\0\0WAVEfmt \x10\0\0\0\1\0\2\0"
                            "\x40\x1f\0\0\0\x7d\0\0\4\0\x10\0"
                            "data\4\0\0\0\4\0\x08\0", 48);
    auto clip = decode(wav);
    assert(clip.rate == 8000 && clip.samples.size() == 1 && clip.samples.front() == 6);
    auto dir = fs::temp_directory_path() /
               ("bhd-cine-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir))
        throw std::runtime_error("Unable to create cinematic test directory");
    auto bms = dir / "demo.bms";
    assert(Film::load(bms, 3).intro.empty());
    std::ofstream(dir / "demo.cine", std::ios::binary) << header << "cue\t0\t0\t1\tline.wav\tTest\n";
    reject([&]{ Film::load(bms, 3); });
    fs::create_directory(dir / "voices");
    auto line = dir / "voices" / "line.wav";
    std::ofstream(line, std::ios::binary).write(reinterpret_cast<const char *>(wav.data()), wav.size());
    assert(Film::load(bms, 3).sounds.at("line.wav").samples.front() == 6);
#ifndef _WIN32
    fs::rename(line, dir / "target");
    fs::create_symlink(dir / "target", line);
    reject([&]{ Film::load(bms, 3); });
    fs::remove(line);
    fs::rename(dir / "target", line);
    fs::rename(dir / "voices", dir / "other");
    fs::create_directory_symlink(dir / "other", dir / "voices");
    reject([&]{ Film::load(bms, 3); });
#endif
    fs::remove_all(dir);
    for (size_t i : {0, 4, 16, 20, 22, 28, 32, 34, 40}) {
        auto damaged = wav;
        damaged[i] = 255;
        reject([&]{ decode(damaged); });
    }
    std::cout << "Cinematic camera, timing and voice checks passed\n";
}
