#include "debrief.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
int main(int argc, char **argv) {
    Mission m;
    m.objects = {{1696, 1, 0, 0, 0, 0, ""}, {1697, 2, 0, 0, 0, 0, ""}, {1744, 3, 0, 0, 0, 0, ""},
                 {1658, 4, 0, 0, 0, 0, ""}, {1550, 5, 0, 0, 0, 0, ""}, {1048, 6, 0, 0, 0, 0, ""}};
    m.objects[0].team = m.objects[1].team = 2;
    m.objects[2].team = 1;
    Briefing info;
    info.objectives[0] = "First";
    info.objectives[3] = "Fourth";
    EventRuntime e(m);
    e.completed[0] = e.completed[5] = true;
    assert(e.life.apply({0, 22, 0, 2, -1, -1, -1, 0}));
    for (int id : {1, 3, 4, 5, 6})
        assert(e.life.kill(id));
    m.saveLimit = 3;
    MissionScore score(m, info, e);
    assert(score.unused == 3 && MissionScore(m, info, e, 1).unused == 2);
    assert(MissionScore(m, info, e, 3).unused == 0);
    assert(score.objectives == 2 && score.completed == 1 && score.destroyed == 1 &&
           score.enemies == 2);
    assert(score.friendlies == 1 && score.civilians == 1);
    if (argc < 2)
        return 0;
    Debrief death(argv[1], false, true), failure(argv[1], false);
    assert(death.stage(4.49) < 0 && death.stage(4.5) == 0);
    assert(death.stage(5.4) == 1 && death.stage(8.) == 6);
    assert(failure.stage(4.5) < 0 && failure.stage(6.) == 0);
    auto last = load(argv[1], "BH18");
    EventRuntime events(last);
    MissionScore initial(last, loadBriefing(argv[1], last), events);
    assert(initial.enemies == 150 && !initial.destroyed && initial.objectives == 5);
    for (bool win : {true, false}) {
        Debrief page(argv[1], win);
        assert(page.stage(0) < 0 && page.stage(page.reveal()) == 0 &&
               page.stage(page.ready()) == 6);
        auto render = [&](int w, int h, double time) {
            std::vector<uint32_t> pixels(std::size_t(w) * h);
            page.draw(pixels.data(), w, h, initial, time);
            return pixels;
        };
        auto time = page.ready();
        auto classic = render(1024, 768, time);
        auto wide = render(1024, 576, time);
        auto ultra = render(1376, 576, time);
        for (int row = 0; row < 576; ++row) {
            auto start = wide.begin() + row * 1024;
            assert(std::equal(start, start + 1024, classic.begin() + (row + 96) * 1024));
            assert(std::equal(start, start + 1024, ultra.begin() + row * 1376 + 176));
            assert(!ultra[row * 1376] && !ultra[row * 1376 + 1375]);
        }
        auto early = render(1024, 576, page.reveal());
        assert(early != wide && render(1024, 576, time + 1) == wide);
        assert(std::count_if(wide.begin(), wide.end(), [](auto c) {
                   return (c & 255) > 200 && ((c >> 16) & 255) > 200;
               }) > 300);
        auto uhd = render(3840, 2160, time);
        assert(uhd[1080 * 3840 + 1920] && uhd[100 * 3840 + 100]);
        auto odd = render(859, 541, time);
        assert(!odd.front() && !odd.back());
    }
    std::cout << "Debrief statistics and display checks passed\n";
}
