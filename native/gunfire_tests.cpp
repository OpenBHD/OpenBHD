#include "gunfire.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    Gunfire mix(argv[1]);
    Player player(Object{});
    Object source;
    source.team = 2;
    source.x = 8;
    Gunfire::Block block;
    auto energy = [&](const char *file = nullptr) {
        mix.add(player, source);
        assert(mix.active());
        long long l = 0, r = 0;
        unsigned blocks = 0;
        while (mix.active()) {
            mix.mix(block);
            assert(++blocks < 192);
            for (size_t i = 0; i < block.size(); i += 2) {
                l += std::abs(int(block[i]));
                r += std::abs(int(block[i + 1]));
            }
        }
        if (file) {
            Dialogue cue;
            assert(cue.decode(member(std::filesystem::path(argv[1]) / "localres.pff", file)));
            size_t frames = block.size() / 2;
            assert(blocks == (cue.samples.size() + frames - 1) / frames);
        }
        assert(l && r);
        return std::make_pair(l, r);
    };
    for (auto cue : {WaterSound::Entry, WaterSound::Left, WaterSound::Right, WaterSound::Left,
                     WaterSound::Right, WaterSound::Left, WaterSound::Right}) {
        mix.water(cue);
        assert(mix.active());
        bool heard = false;
        while (mix.active()) {
            mix.mix(block);
            for (auto sample : block)
                heard |= sample != 0;
        }
        assert(heard);
    }
    auto east = energy();
    assert(east.second > 3 * east.first);
    source.type = 1232;
    energy("gsmgahh.wav");
    source.type = 1698;
    auto launch = energy("at4n1.wav");
    assert(launch != east && launch.second > 3 * launch.first);
    source.x = 75;
    energy("at4f3.wav");
    source.type = -1;
    source.x = -8;
    auto blast = energy("expl2.wav");
    assert(blast.first > 3 * blast.second);
    source.x = -120;
    energy("explf2.wav");
    source.type = 0;
    source.x = 8;
    player.heading = 180;
    assert(energy() == std::make_pair(east.second, east.first));
    player.heading = 90;
    auto front = energy();
    assert(front.first == front.second);
    source.x = 60;
    assert(energy().first < front.first / 2);
    source.x = 120;
    energy();
    source.team = 1;
    energy();
    source.x = 20;
    energy();
    source.x = 450;
    mix.add(player, source);
    assert(!mix.active());
    source.x = 8;
    for (int i = 0; i < 100; ++i)
        mix.add(player, source);
    mix.mix(block);
    mix.clear();
    mix.mix(block);
    assert(std::all_of(block.begin(), block.end(), [](int16_t v) { return !v; }));
    std::cout << "Gunfire checks passed\n";
}
