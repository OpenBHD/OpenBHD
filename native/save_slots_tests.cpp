#include "save_menu.hpp"
#include <cassert>
#include <chrono>
#include <iostream>

using namespace bhd;
namespace fs = std::filesystem;

template <class F> void reject(F fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    assert(false);
}

int main(int argc, char **argv) {
    auto token = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = fs::temp_directory_path() / ("BHD64 slot test " + std::to_string(token));
    if (!fs::create_directory(dir))
        throw std::runtime_error("Cannot reserve scratch directory");
    auto legacy = dir / "quick.bhd64";
    checkpoint::Journal journal;
    Session s;
    for (int i = 0; i < 150; ++i)
        journal.record(s.input(Action::Frame, .1));
    journal.record(s.input(Action::View));
    auto sample = std::string("TS01") + std::string(16, 0) + journal.records;
    writeSave(legacy, sample);
    assert(slots::read(legacy).payload == sample);
    fs::last_write_time(legacy, fs::last_write_time(legacy) - std::chrono::hours(1));
    std::vector<uint32_t> image(320 * 240, 0x123456);
    auto first = slots::file(dir, "TS01", 1);
    auto second = slots::file(dir, "TS01", 2);
    reject([&] { slots::file(dir, "../A", 1); });
    reject([&] { slots::file(dir, "BH00", 10); });
    reject([&] { slots::write(dir, sample, 0, 1, image, 10, 10); });
    assert(slots::write(dir, sample, 0, 3, image, 320, 240) == 1);
    assert(slots::latest(legacy, {"BH00", "TS01"}) == first);
    auto slot = slots::read(first);
    assert(slot.number == 1 && slot.seconds == 15 && slot.payload == sample);
    assert(slot.image.size() == 128*128 && slot.image[0] == 0x123456);
    fs::copy_file(first, second);
    reject([&] { slots::read(second); });
    fs::remove(second);
    assert(slots::write(dir, sample, 1, 3, image, 320, 240) == 2);
    assert(slots::write(dir, sample, 2, 3, image, 320, 240) == 3);
    reject([&] { slots::write(dir, sample, 3, 3, image, 320, 240); });
    assert(!fs::exists(slots::file(dir, "TS01", 4)));
    image.assign(image.size(), 0x8899aa);
    assert(slots::write(dir, sample, slot.number, 3, image, 320, 240) == 2);
    assert(slots::read(second).image.back() == 0x8899aa);
    assert(slots::read(first).image.back() == 0x123456);
    if (argc > 1) {
        auto root = fs::path(argv[1]);
        int total = 0;
        for (auto &code : catalog(root)) {
            auto map = load(root, code);
            assert(map.saveLimit >= 1 && map.saveLimit <= 9);
            total += map.saveLimit;
        }
        assert(load(root, "BH00").saveLimit == 1);
        assert(load(root, "BH01").saveLimit == 2);
        assert(load(root, "BH02").saveLimit == 3);
        assert(load(root, "BH03").saveLimit == 5);
        auto map = load(root, "TS01");
        assert(map.saveLimit == 3);
        SaveMenu menu(root, dir, map);
        assert(menu.selected == 0 && !menu.select(3));
        assert(menu.hit(194, 125) == 0 && menu.hit(501, 272) == 1 && menu.hit(724, 154) == 2);
        assert(menu.hit(50, 735) == -2 && menu.hit(942, 735) == -3);
        std::vector<uint32_t> pixels;
        menu.draw(pixels, "Drug Smuggling Harbor");
        assert(pixels[130*1024+201] == 0x123456 && pixels[130*1024+441] == 0x8899aa);
        auto firstLabel = pixels[270*1024+175];
        menu.move(1);
        menu.draw(pixels, "Drug Smuggling Harbor");
        assert(menu.selected == 1 && pixels[270*1024+175] != firstLabel);
        std::cout << total << " authored save slots" << std::endl;
    }
    fs::remove(legacy);
    for (int i = 1; i <= 3; ++i)
        fs::remove(slots::file(dir, "TS01", i));
    fs::remove(dir);
    std::cout << "Save menu and slot tests passed" << std::endl;
}
