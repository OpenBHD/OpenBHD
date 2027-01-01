#include "navigator.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;

static void malformed() {
    // A second start shifts the table relative to the solo map.
    constexpr size_t start = 616, marker = start + 2 * 176, end = marker + 176;
    Bytes b(end + 20096 + 16);
    b[0] = 'B';
    b[1] = 'M';
    b[2] = 'S';
    b[3] = 17;
    b[164] = 2;
    b[172] = 1;
    for (int j = 0; j < 2; ++j) {
        size_t p = start + 176 * j;
        b[p] = 6001 & 255;
        b[p + 1] = 6001 >> 8;
        b[p + 8] = j + 1;
    }
    b[marker] = 6005 & 255;
    b[marker + 1] = 6005 >> 8;
    b[marker + 73] = 3;
    b[marker + 88] = 1;
    size_t offset = end + 3 * 136;
    b[offset] = 3;
    b[offset + 4] = 1;
    auto path = [&] {
        auto map = parse(b, "TS01", MapMode::Playtest);
        return navigator_detail::path(map, {{"STRWPNAME001", "Alpha"}});
    };
    assert(path().size() == 1 && path()[0].model == "Alpha");
    b[offset + 8] = 1;
    assert(path().empty());
    b[offset + 8] = 0;
    b[offset + 4] = 33;
    assert(path().empty());
    b[offset + 4] = 2;
    assert(path().empty());
    b[offset + 4] = 1;
    b[offset + 4] = 1;
    b[marker + 73] = 4;
    assert(path().empty());
    b.pop_back();
    try {
        path();
        assert(false);
    } catch (const std::runtime_error &) {
    }
}

int main(int argc, char **argv) {
    malformed();
    if (argc < 2)
        return 0;
    auto lan = std::filesystem::path(argv[1]) / "CampaignCoop" / "LAN";
    if (std::filesystem::exists(lan / "ccts01.bms")) {
        auto m = loadCoop(lan, "TS01");
        Navigator nav(argv[1], m);
        Player p(m.start);
        EventRuntime events(m);
        for (int n = 0; n <= 8; ++n) {
            // The helicopter script hides the HUD while the route is active.
            auto marker = std::find_if(m.objects.begin(), m.objects.end(), [&](const Object &o) {
                return o.type == 6005 && o.route == 124 && o.waypoint == n;
            });
            assert(marker != m.objects.end());
            p.x = marker->x;
            p.y = marker->y;
            assert(nav.reached(124, n, p));
            nav.step(.1, p, m.objects, events);
            assert(nav.reached(124, n, p));
        }
        std::cout << "TS01 LAN path reached India\n";
    }
    for (auto &code : catalog(argv[1])) {
        auto m = load(argv[1], code);
        Player p(m.start);
        EventRuntime events(m);
        Navigator nav(argv[1], m);
        auto marker = nav.waypoint();
        std::string stem = "cc" + code;
        stem[2] += 'a' - 'A';
        stem[3] += 'a' - 'A';
        if (std::filesystem::exists(lan / (stem + ".bms"))) {
            auto coop = loadCoop(lan, code);
            Navigator other(argv[1], coop);
            auto guest = other.waypoint();
            assert(bool(marker) == bool(guest));
            if (marker)
                assert(marker->id == guest->id && marker->model == guest->model);
        }
        if (code == "BH00") {
            assert(!marker);
            continue;
        }
        assert(marker);
        if (code == "TS03")
            assert(marker->id == 64 && marker->model.empty());
        else
            assert(!marker->model.empty());
        if (code == "BH01")
            assert(marker->route == 100 && marker->waypoint == 3 && marker->model == "Charlie");
        if (code == "TS01")
            assert(marker->route == 124 && marker->model == "Alpha");
        nav.step(0, p, m.objects, events);
        std::cout << code << " " << (nav.waypoint() ? nav.waypoint()->model : "hidden") << "\n";
        if (code == "TS02") {
            // The opening Alpha line disappears on the delayed hide order.
            nav.step(3.99, p, m.objects, events);
            assert(nav.waypoint() && nav.waypoint()->model == "Alpha");
            nav.step(.01, p, m.objects, events);
            assert(!nav.waypoint());
        }
        if (code == "BH18") {
            assert(nav.waypoint() && nav.waypoint()->model == "Alpha");
            events.triggered[22] = true;
            nav.step(.05, p, m.objects, events);
            assert(nav.waypoint()->model == "Alpha");
            events.triggered[30] = true;
            nav.step(.05, p, m.objects, events);
            assert(nav.waypoint() && nav.waypoint()->model == "Pickup Point");
            assert(!nav.reached(4, 15, p));
            p.x = nav.waypoint()->x;
            p.y = nav.waypoint()->y;
            nav.step(.05, p, m.objects, events);
            nav.step(.05, p, m.objects, events);
            assert(!nav.waypoint() && nav.reached(4, 16, p));
        }
        if (code == "BH08") {
            // Wait for the advancement event even after reaching Echo.
            for (int id = 0; id <= 4; ++id) {
                auto w = nav.waypoint();
                assert(w && w->waypoint == id);
                p.x = w->x;
                p.y = w->y;
                nav.step(.01, p, m.objects, events);
            }
            assert(nav.waypoint()->waypoint == 4);
            events.triggered[158] = true;
            nav.step(.01, p, m.objects, events);
            assert(nav.waypoint()->waypoint == 5);
        }
        if (code == "TS04") {
            assert(nav.waypoint() && nav.waypoint()->model == "Alpha" &&
                   nav.waypoint()->id == 1356);
            p.x = marker->x;
            p.y = marker->y;
            nav.step(.01, p, m.objects, events);
            assert(nav.waypoint() && nav.waypoint()->model == "Bravo");
        }
        if (code == "TS01") {
            assert(!nav.waypoint());
            // Event 2 depends on the insertion helicopter reaching 1-6.
            auto helo = std::find_if(m.objects.begin(), m.objects.end(),
                                     [](auto &o) { return o.id == 69; });
            auto mark = std::find_if(m.objects.begin(), m.objects.end(),
                                     [](auto &o) { return o.id == 668; });
            assert(helo != m.objects.end() && mark != m.objects.end());
            helo->route = 1;
            helo->waypoint = 7;
            nav.step(4, p, m.objects, events);
            assert(!nav.waypoint());
            helo->x = mark->x;
            helo->y = mark->y;
            nav.step(2.99, p, m.objects, events);
            assert(!nav.waypoint());
            nav.step(.01, p, m.objects, events);
            assert(nav.waypoint() && nav.waypoint()->model == "Alpha");
        }
    }
}
