#include "front_menu.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
using A = FrontMenu::Action;
using Page = FrontMenu::Page;

struct TestMatch {
    unsigned count = 32, local = 31;
    struct {
        int mode = 2;
        int team(int i) const { return 1 + i % 2; }
        int frags[32]{}, deaths[32]{};
    } arena;
};

int main(int argc, char **argv) {
    if (argc != 2)
        return 0; // Title and mission fonts come from the installed game.
    auto root = std::filesystem::path(argv[1]);
    const auto codes = catalog(root);
    FrontMenu menu(root, codes, false, false);
    SessionRequest pending;
    menu.pending = &pending;
    menu.show(Page::Main);
    std::vector<uint32_t> frame;
    menu.draw(frame);
    assert(frame.size() == 1024 * 768);
    assert(menu.pointer(32, 175, 1920, 768, true) == A::None && !menu.picker());
    menu.pointer(448 + 108, 175, 1920, 768, true);
    assert(menu.picker());
    for (int i = 0; i < int(codes.size()); ++i) {
        menu.draw(frame);
        assert(menu.focus == i && menu.activate() == A::Start);
        menu.move(1);
    }
    menu.horizontal(1);
    assert(codes[menu.focus].substr(0, 2) == "BH");
    menu.back();
    menu.key('O');
    menu.activate();
    const int mode = audio::settings().mode;
    menu.horizontal(1);
    assert(audio::settings().mode == (mode + 1) % 6);
    menu.horizontal(-1);
    assert(menu.titleMusic());
    menu.move(7);
    audio::settings().music = 50;
    menu.horizontal(1);
    assert(audio::settings().music == 55);
    menu.move(1);
    assert(menu.activate() == A::None);
    menu.back();
    menu.key('M');
    for (char c : std::string("10.0.0.1"))
        menu.key(c);
    menu.move(1);
    menu.key('0');
    menu.move(1);
    assert(menu.activate() == A::None && pending.args.empty());
    menu.move(-1);
    for (char c : std::string("17480"))
        menu.key(c);
    menu.move(1);
    assert(menu.activate() == A::Quit && !pending.host && pending.args.at(0) == "10.0.0.1");
    menu.move(2);
    menu.horizontal(-1);
    menu.move(1);
    menu.activate();
    menu.move(1);
    assert(menu.activate() == A::Quit && pending.host && pending.args.at(1) == "4" &&
           pending.args.at(3) == "--revive");
    menu.show(Page::Pause);
    assert(!menu.titleMusic());
    menu.show(Page::Sound);
    assert(!menu.titleMusic());
    menu.back();
    assert(menu.activate() == A::Resume);
    menu.move(1);
    assert(menu.activate() == A::Save);
    menu.move(1);
    assert(menu.activate() == A::Load);
    FrontMenu lan(root, codes, true, false);
    lan.show(Page::Pause);
    for (int i = 0; i < 10; ++i) {
        auto a = lan.activate();
        assert(a != A::Save && a != A::Load && a != A::Restart);
        if (a == A::None)
            lan.back();
        lan.move(1);
    }
    Hud hud(root / "localres.pff");
    TestMatch match;
    for (int w : {640, 1280, 2560}) {
        std::vector<uint32_t> before(w * 480), after(w * 480);
        match.arena.frags[31] = 0;
        hud.scoreboard(before.data(), w, 480, match);
        match.arena.frags[31] = 9;
        hud.scoreboard(after.data(), w, 480, match);
        assert(!std::equal(before.begin() + 400 * w, before.end(), after.begin() + 400 * w));
    }
    std::cout << codes.size() << " mission rows, main menu, audio, session settings and P32 passed\n";
}
