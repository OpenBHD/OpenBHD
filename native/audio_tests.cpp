#include "audio_game.hpp"
#include <cassert>
#include <iostream>
#include <limits>
#include <thread>
#include <sstream>
#include <set>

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

static void scoreTables() {
    // A tiny invented bank index table. No audio or mission assets are needed.
    Bytes data(196);
    auto put = [&](size_t pos, unsigned value) {
        for (int i = 0; i < 4; ++i)
            data.at(pos + i) = uint8_t(value >> (8 * i));
    };
    auto bytes = [&](size_t pos, std::initializer_list<uint8_t> values) {
        for (auto value : values)
            data.at(pos++) = value;
    };
    bytes(0, {'S', 'C', 'R', '0'});
    put(4, 256);
    put(44, 48);
    bytes(48, {'M', 'U', '0', '1'});
    put(52, 256);
    put(80, 80);
    put(84, 52);
    put(88, 7);
    put(96, unsigned(data.size() - 48));
    put(104, 80);
    put(112, 120);
    put(116, 92);
    put(120, 101);
    put(124, 132);
    bytes(128, {3, 4, 1, 1, 0x20, 0x31, 12, 0, 0, 0, 0x3b, 4});
    bytes(140, {1, 1, 8, 0x44, 0x3e, 9, 0x3b, 5, 0x3f});
    bytes(149, {0x3d, 23, 1, 0x3b, 5, 0x3f});
    bytes(168, {3, 4, 0x35, 2, 0x3b, 2, 9, 0x3b, 2, 0x3b, 6, 0x3f});
    bytes(180, {0x3d, 7, 0, 0x3b, 2, 0x3f});
    auto opening = musicPlan(data, {"BH01"});
    assert(opening.loop == 1 && opening.order == std::vector<unsigned>({9, 279}));
    auto won = musicPlan(data, {"BH01", ScoreState::Victory});
    assert(!won.loop && won.order == std::vector<unsigned>{7});
    for (auto id : {"", "BH", "BH00", "BH0x", "BH02", "TS99", "X001"})
        assert(musicPlan(data, {id}).order.empty());
    for (size_t i = 0; i < data.size(); ++i) {
        auto truncated = Bytes(data.begin(), data.begin() + i);
        assert(musicPlan(truncated, {"BH01"}).order.empty());
    }
    data[149] = 0x3b;
    data[150] = 5;
    data[151] = 0x3f;
    assert(musicPlan(data, {"BH01"}).order.empty());
    put(124, 0xffffffff);
    assert(musicPlan(data, {"BH01", ScoreState::Victory}).order.empty());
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
    mixer.soundtrack(frame, 0);
    assert(mixer.render(output) && output[0] > 0 && output[1] < 0);
    mixer.soundtrack(std::make_shared<MusicFrames>(22050, frame->front()), 22050);
    mixer.suspend(true);
    assert(!mixer.render(output));
    mixer.suspend(false);
    for (int i = 0; i < 94; ++i)
        assert(mixer.render(output));
    assert(output[2 * 383] && !output[2 * 384] && !mixer.render(output));
    auto intro = std::make_shared<MusicFrames>(2, frame->front());
    (*intro)[1] = {-2000, 5000};
    mixer.soundtrack(intro, 1);
    assert(mixer.render(output) && output[0] > 0);
    assert(mixer.render(output));
    for (size_t i = 0; i < Mixer::framesPerBlock; ++i)
        assert(output[2*i] < 0 && output[2*i+1] > 0);
    auto first = std::make_shared<MusicFrames>(100, frame->front());
    auto second = std::make_shared<MusicFrames>(100, intro->back());
    mixer.soundtrack(first, 50);
    assert(!mixer.queueMusic(second, 0, 101));
    assert(mixer.queueMusic(second, 0, 50));
    mixer.suspend(true);
    assert(!mixer.render(output) && !mixer.musicTransitioned());
    mixer.suspend(false);
    assert(mixer.render(output) && mixer.musicTransitioned());
    assert(output[0] > 0 && output[2 * 110] < 0);
    assert(!mixer.musicTransitioned());
    assert(mixer.queueMusic(first, 0, 100));
    mixer.reset();
    assert(!mixer.render(output) && !mixer.musicTransitioned());
    std::istringstream repeated(bank), invalid(bank);
    size_t loop = 0;
    auto ordered = readMusic(repeated, {}, false, {{0, 0}, 1}, &loop);
    assert(ordered && ordered->size() == 2 && loop == 1);
    assert(!readMusic(invalid, {}, false, {{0, 1}, {}}));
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
        size_t loopFrame = 1;
        auto title = loadMusic(root, {"MENU"}, loopFrame);
        assert(!loopFrame);
        assert(title && title->size() > 140 * 22050);
    }
    size_t tested = 0, changes = 0;
    for (const auto &code : catalog(root)) {
        if (code == "BH00")
            continue;
        if (!std::filesystem::exists(root / (code.front() == 'T' ? "EXP1.sbf" : "gamemus.sbf")))
            continue;
        for (auto result : {ScoreState::Victory, ScoreState::Defeat}) {
            size_t loopFrame = 0;
            auto track = loadMusic(root, {code, result}, loopFrame);
            if (!track)
                std::cerr << "Missing outcome for " << code << '\n';
            assert(track && !track->empty() && loopFrame == track->size());
        }
        size_t loopFrame = 0;
        MusicPlan plan;
        auto music = loadMusic(root, {code}, loopFrame, &plan);
        if (!music)
            std::cerr << "Missing music for " << code << '\n';
        assert(music && !music->empty() && loopFrame < music->size());
        ++tested;
        auto mission = load(root, code);
        std::set<unsigned> zones;
        for (const auto &zone : mission.musicZones)
            if (validArea(zone))
                zones.insert(zone[0]);
        assert(!zones.empty());
        if (code == "BH01") {
            assert(plan.loop && *plan.loop > 0 && !plan.branches.empty());
            assert(contains(mission.musicZones.front(), mission.start));
        }
        auto work = plan.branches;
        std::set<std::pair<unsigned, std::vector<unsigned>>> seen;
        while (!work.empty()) {
            auto branch = work.back();
            work.pop_back();
            if (!zones.count(branch.zone) || !seen.emplace(branch.target, branch.lead).second)
                continue;
            MusicPlan next;
            auto clip = loadMusic(root, {code}, loopFrame, &next, &branch);
            assert(clip && !clip->empty() && loopFrame <= clip->size());
            assert(next.boundaries.size() == next.order.size() + 1);
            assert(next.boundaries.back() == clip->size());
            work.insert(work.end(), next.branches.begin(), next.branches.end());
            ++changes;
        }
    }
    std::cout << "Checked " << tested << " mission scores and " << changes
              << " distinct zone transitions\n";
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
// Compare one private Wine trace with this installation's bank directory.
// Do not store payloads, filenames from the trace or game data in reports.
static bool verifyTrace(const std::filesystem::path &root, std::string_view code,
                        std::string_view result, const char *path) {
    if (result != "win" && result != "loss")
        return false;
    const bool ts = code.substr(0, 2) == "TS";
    const auto script = member(root / (ts ? "EXP1.PFF" : "localres.pff"),
                               ts ? "exp1.bin" : "gamemus.bin");
    const auto intro = musicPlan(script, {code});
    const auto ending = musicPlan(script, {code, result == "win" ? ScoreState::Victory
                                                                 : ScoreState::Defeat});
    if (intro.order.empty() || ending.order.empty())
        return false;
    std::string name = ts ? "EXP1.sbf" : "gamemus.sbf";
    std::ifstream bank(root / name, std::ios::binary);
    auto offsets = [&](const MusicPlan &plan) {
        std::vector<unsigned> values;
        for (unsigned index : plan.order) {
            bank.seekg(24 + 32 * index + 16);
            uint8_t buf[4]{};
            if (!bank.read(reinterpret_cast<char *>(buf), 4))
                throw std::runtime_error("Missing bank entry");
            values.push_back(buf[0] | (unsigned(buf[1]) << 8) | (unsigned(buf[2]) << 16) |
                             (unsigned(buf[3]) << 24));
        }
        return values;
    };
    auto opening = offsets(intro), outcome = offsets(ending);
    std::ifstream log(path);
    std::string line;
    std::vector<unsigned> seeks;
    while (std::getline(log, line)) {
        if (line.find("lseek(") == std::string::npos ||
            line.find("/" + name + ">, ") == std::string::npos)
            continue;
        const auto pos = line.rfind(", SEEK_SET) = ");
        if (pos == std::string::npos)
            continue;
        auto offset = std::stoll(line.substr(pos + 14));
        if (offset > 24 && offset <= UINT32_MAX)
            seeks.push_back(unsigned(offset));
        if (seeks.size() > 4096)
            return false;
    }
    if (seeks.size() <= outcome.size())
        return false;
    const size_t split = seeks.size() - outcome.size();
    size_t j = 0;
    for (size_t i = 0; i < split; ++i) {
        if (j == opening.size() && intro.loop)
            j = *intro.loop;
        if (j >= opening.size() || seeks[i] != opening[j++])
            return false;
    }
    if (!std::equal(outcome.begin(), outcome.end(), seeks.begin() + split))
        return false;
    std::cout << code << " matched " << split << " opening and " << outcome.size()
              << " outcome bank seeks\n";
    return true;
}

static void teamMusic() {
    Mission mission;
    struct SceneState {
        EventRuntime events;
        const EventRuntime &missionEvents() const { return events; }
    };
    struct Listener {
        SceneState scene;
        Player player;
    } listener{{EventRuntime(mission)}, Player(mission.start)};
    auto &events = listener.scene.events;
    listener.player.alive = false;
    assert(missionCue(listener, "BH01").state == ScoreState::Defeat);
    Player teammate(mission.start);
    events.members = {&listener.player, &teammate};
    assert(missionCue(listener, "BH01").state == ScoreState::Opening);
    events.result = EventRuntime::Result::BlueWin;
    assert(missionCue(listener, "BH01").state == ScoreState::Victory);
    events.result = EventRuntime::Result::RedWin;
    assert(missionCue(listener, "BH01").state == ScoreState::Defeat);
}

int main(int argc, char **argv) {
    teamMusic();
    if (argc == 5)
        return verifyTrace(argv[1], argv[2], argv[3], argv[4]) ? 0 : 1;
    scoreTables();
    soundtrack();
    spatial();
    controls();
    if (argc == 2)
        retail(argv[1]);
    std::cout << "Audio routing, levels, effects and channel limits passed\n";
}
