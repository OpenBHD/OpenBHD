#include "event_dialogue.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
using Voices = std::vector<WacRuntime::AudioRequest>;

int main(int argc, char **argv) {
    Mission m;
    m.code = "BH01";
    assert(!validDialogue(m, -1) && !validDialogue(m, 0));
    assert(validDialogue(m, 1) && validDialogue(m, 58) && !validDialogue(m, 59));
    m.code = "TS02";
    assert(!validDialogue(m, 26) && validDialogue(m, 28));
    m.code = "BH05";
    assert(!validDialogue(m, 1));
    m.code = "BH01";
    m.events = {
        {{{1, 4, 1, 511, 1, -1, -1, 0}},
         {{0, 7, 0, 1, 0, -1, -1, 0}, {0, 7, 0, 2, -1, -1, -1, 0}, {0, 7, 0, 3, 1, -1, -1, 0}}},
        {{}, {{0, 7, 0, 1, 2, -1, -1, 0}}}};
    EventRuntime events(m);
    events.step(0, Player(m.start));
    assert(events.unsupported == 1 && events.dialogueRequests == std::vector<int>({1, 2}) &&
           events.closingRequests == std::vector<int>{3});
    events.step(0, Player(m.start));
    assert(events.dialogueRequests.empty() && events.closingRequests.empty());
    EventDialogue player;
    Voices voices;
    player.load({}, m);
    player.step(0, {1, 2}, voices);
    assert(voices.empty() && !player.valid(1));
    if (argc < 2 || !std::filesystem::exists(std::filesystem::path(argv[1]) / "EXP1.PFF"))
        return 0;
    const std::filesystem::path root = argv[1];
    int requested = 0, supported = 0, emitted = 0;
    for (auto code :
         {"BH00", "BH01", "BH02", "BH03", "BH04", "BH06", "BH08", "BH10", "BH11", "BH13",
          "BH14", "BH15", "BH16", "BH17", "BH18", "BH19", "BH20", "TS01", "TS02", "TS03",
          "TS04", "TS05", "TS06", "TS07", "TS08", "TS09", "TS10", "TS11"}) {
        m = load(root, code);
        player.load(root, m);
        double t = 0;
        for (auto &event : m.events)
            for (auto &a : event.actions) {
                if (a[1] != 7 || a[2])
                    continue;
                ++requested;
                int id = a[3];
                assert(player.valid(id) == validDialogue(m, id));
                voices.clear();
                player.step(t, {id}, voices);
                if (!player.valid(id)) {
                    assert(voices.empty());
                    assert(id == 0 || (m.code == "TS02" && id == 26));
                    continue;
                }
                ++supported;
                assert(voices.size() == 1);
                while (!voices.empty()) {
                    auto &r = voices.front();
                    assert(r.time == t && r.duration > 0 && r.bytes && !r.distance);
                    assert(r.command == "dialogue" && r.target == 10000);
                    ++emitted;
                    double end = t + r.duration;
                    assert(end == player.busyUntil());
                    voices.clear();
                    player.step(end - .001, {}, voices);
                    assert(voices.empty());
                    player.step(t = end, {}, voices);
                }
            }
    }
    std::cout << requested << " requests, " << supported << " groups, " << emitted
              << " dialogue lines\n";
    assert(requested == 648 && supported == 644 && emitted == 1200);
    m = load(root, "BH01");
    player.load(root, m);
    // A WAC voice already occupies the channel. Do not skip the first
    // group or start the following group while any of its lines remain.
    voices.push_back({"ssnradio", "other.wav", 10000, 0, 3., 2., std::make_shared<Bytes>()});
    player.step(3., {1, 2}, voices);
    assert(voices.size() == 1 && player.busyUntil() == 5.);
    for (auto expected : {"cmda520.wav", "play636.wav", "cmda521.wav", "play637.wav", "cmda519.wav",
                          "cnvy001.wav", "cmda003.wav"}) {
        voices.clear();
        player.step(player.busyUntil(), {}, voices);
        assert(voices.size() == 1 && voices[0].sound == expected);
    }
    player.load(root, load(root, "BH00"));
    assert(!player.valid(1) && player.busyUntil() == 0);
}
