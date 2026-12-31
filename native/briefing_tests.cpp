#include "briefing.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
namespace {
void expectInvalid(const Bytes &data) {
    try {
        briefing_detail::readText(data);
        assert(false);
    } catch (const std::runtime_error &) {
    }
}

void parserTests() {
    // One group, one row, one short string. Group offsets are relative
    // to the group directory and text offsets are relative to the pool.
    Bytes b = {'R', 'T', 'X', 'T', 36,  0,   0,   0, 19,  0,   0,   0,   1,   0, 0,
               0,   0,   0,   0,   0,   0,   0,   0, 0,   0,   0,   0,   0,   0, 0,
               0,   0,   'T', 'e', 's', 0,   1,   0, 0,   0,   13,  0,   0,   0, 1,
               0,   0,   0,   'I', 'n', 'f', 'o', 0, 'T', 'i', 't', 'l', 'e', 0};
    auto parsed = briefing_detail::readText(b);
    assert(parsed.size() == 1 && parsed.at("TITLE") == "Tes");
    for (size_t i = 0; i < b.size(); ++i)
        expectInvalid(Bytes(b.begin(), b.begin() + i));
    for (size_t i : {0, 4, 8, 12, 16, 24, 35, 36, 40, 44, 52, 58}) {
        Bytes broken = b;
        broken[i] = 255;
        expectInvalid(broken);
    }

    Mission m;
    Briefing info;
    info.objectives[0] = "First";
    info.objectives[1] = "Second";
    EventRuntime events(m);
    assert(info.current(events).empty());
    events.visible[0] = events.visible[1] = true;
    assert(info.current(events) == "First");
    events.completed[0] = true;
    assert(info.current(events) == "Second");
    events.visible[1] = false;
    assert(info.current(events).empty());
}

void retail(const std::filesystem::path &root) {
    size_t goals = 0, losses = 0, openings = 0;
    for (const auto &code : catalog(root)) {
        auto m = load(root, code);
        auto info = loadBriefing(root, m);
        auto file = (code[0] == 'T' ? "tsbhd_" : "spbhd_") + code.substr(2) + ".bms";
        auto header = member(root / (code[0] == 'T' ? "EXP1.PFF" : "localres.pff"), file);
        assert(!info.title.empty() && !info.briefing.empty());
        for (size_t i = 0; i < 8; ++i) {
            auto present = [](int id) { return id != 0 && id != 255; };
            assert(present(header[188 + i]) == !info.objectives[i].empty());
            assert(present(header[196 + i]) == !info.losses[i].empty());
            goals += !info.objectives[i].empty();
            losses += !info.losses[i].empty();
        }
        if (code == "BH00") {
            ObjectiveNotice notice;
            EventRuntime events(m);
            assert(notice.failures(info, events, 0).empty());
            events.failed[0] = true;
            assert(notice.failures(info, events, 5) == info.failureMessages[0]);
            assert(notice.failures(info, events, 15).empty());
            events.failed[1] = true;
            assert(notice.failures(info, events, 20) == info.failureMessages[1]);
            events.failed[2] = true;
            assert(notice.failures(info, events, 30) == info.failureMessages[2]);
        }
        if (code == "BH08" || code == "BH06") {
            ObjectiveNotice notice;
            EventRuntime events(m);
            events.visible[0] = true;
            if (code == "BH08") {
                events.lossVisible[0] = true;
                auto expected =
                    "Your team must survive!\nAn objective has been added.\n" + info.directives[0];
                assert(notice.update(info, events, 0) == expected);
                assert(notice.update(info, events, 1) == expected);
                events.lossVisible[0] = false;
                assert(notice.update(info, events, 2).find("survive") == std::string::npos);
                events.lossVisible[0] = true;
                assert(notice.update(info, events, 3).find("survive") != std::string::npos);
                assert(notice.update(info, events, 13).empty());
            } else {
                notice.update(info, events, 0);
                events.lossVisible[1] = events.lossVisible[3] = true;
                assert(notice.update(info, events, 2) ==
                       "Don't shoot any civilians!\nAn objective has been added.\nAvoid friendly "
                       "casualties!");
            }
        }
        if (code == "BH01") {
            assert(header[188] == 2 && info.opening == info.objectives[0]);
            assert(info.opening.find(".50") != std::string::npos);
            ObjectiveNotice notice;
            EventRuntime events(m);
            auto message = notice.update(info, events, 0);
            assert(message ==
                   "An objective has been added.\nProtect the relief convoy with the .50 cal "
                   "machine gun. Prioritize enemy vehicles and troops with RPGs.");
            events.visible[0] = true;
            assert(notice.update(info, events, 9.99) == message);
            assert(notice.update(info, events, 10).empty());
            events.completed[0] = true;
            events.visible[1] = true;
            assert(!notice.update(info, events, 12).empty());
        }
        if (code == "BH02" || code == "BH18") {
            assert(info.notice(1.99).empty());
            assert(!info.notice(2).empty() && info.notice(12).empty());
        }
        if (code == "BH13")
            assert(info.title != m.title && info.opening == info.objectives[1]);
        if (code == "TS01")
            assert(header[188] == 4 && info.opening.empty() && !info.directives[3].empty());
        if (code == "TS03")
            assert(info.title != m.title && info.opening == info.objectives[0]);
        if (code == "TS05")
            assert(info.opening == info.objectives[5]);
        if (code == "TS10")
            assert(info.opening == info.objectives[0]);
        openings += !info.opening.empty();
        std::cout << code << " title " << info.title << " opening "
                  << (info.opening.empty() ? "pending" : "available") << std::endl;
    }
    std::cout << goals << " objectives, " << losses << " loss conditions, " << openings
              << " opening displays\n";
}
} // namespace
int main(int argc, char **argv) {
    parserTests();
    if (argc == 2)
        retail(argv[1]);
}
