#include "impact.hpp"
#include "weapon.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;
int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    std::filesystem::path root = argv[1];
    constexpr int w = 512, h = 320;
    constexpr uint32_t background = 0x394655;
    std::vector<uint32_t> image(w * h, background);
    std::vector<float> depth(w * h);
    Raster r{w, h, 360., h * .5, image.data(), depth.data(), {}, {1, 0, 0}, {0, 1, 0}};
    Impact fx;
    fx.load(root);
    auto clear = [&]() { std::fill(image.begin(), image.end(), background); };
    auto changes = [&]() {
        return std::count_if(image.begin(), image.end(), [](auto c) { return c != background; });
    };
    struct Ground {
        double water;
        double height(double, double) const { return 0; }
    };
    auto wash = [&](double water, double height) {
        fx.downwash(Ground{water}, {0, 8, height}, 8, 3, 1., .2);
        fx.draw(r, 1.5);
    };
    wash(1, 4);
    wash(0, 26);
    assert(!changes());
    wash(0, 4);
    assert(changes() > 100);
    auto plume = image;
    clear();
    fx.draw(r, 1.5);
    assert(image == plume);
    clear();
    std::fill(depth.begin(), depth.end(), 1.f);
    fx.draw(r, 1.5);
    assert(!changes());
    std::fill(depth.begin(), depth.end(), 0.f);
    fx.draw(r, 3.5);
    assert(!changes());
    fx.load(root);
    for (bool hard : {false, true}) {
        clear();
        fx.hit(0, {0, 3, 0}, {0, -1, 0}, hard);
        fx.draw(r, .075);
        assert(changes() > 10);
        auto first = image;
        clear();
        fx.draw(r, .075);
        assert(first == image);
        clear();
        std::fill(depth.begin(), depth.end(), 1.f);
        fx.draw(r, .075);
        assert(!changes());
        std::fill(depth.begin(), depth.end(), 0.f);
        fx.draw(r, 1.);
        assert(!changes());
        fx.load(root);
    }
    // A 10 Hz tick must leave smoke along the entire nine metre path.
    fx.rocket(1, {-4.5, 10, 0}, {4.5, 10, 0});
    fx.draw(r, .99);
    assert(!changes());
    fx.draw(r, 1.04);
    for (int x = w / 2 - 144; x < w / 2 + 144; ++x)
        assert(image[h / 2 * w + x] != background);
    auto wake = image;
    clear();
    fx.draw(r, 1.04);
    assert(image == wake);
    clear();
    std::fill(depth.begin(), depth.end(), .2f);
    fx.draw(r, 1.04);
    assert(!changes());
    std::fill(depth.begin(), depth.end(), 0.f);
    fx.draw(r, 1.81);
    assert(!changes());

    // Zero travel at launch still has a hot exhaust. A blast has a bright
    // core followed by a rising cloud, both clipped against scene depth.
    fx.rocket(2, {0, 10, 0}, {0, 10, 0});
    fx.draw(r, 2);
    assert(changes() > 5);
    clear();
    fx.blast(3, {0, 10, 0});
    for (double age : {.04, .65}) {
        fx.draw(r, 3 + age);
        assert(changes() > 200);
        if (age < .1)
            assert((image[h / 2 * w + w / 2] >> 16) > 210);
        auto frame = image;
        clear();
        for (int y = 0; y < h; ++y)
            std::fill_n(depth.data() + y * w, w / 2, .5f);
        fx.draw(r, 3 + age);
        for (int i = 0; i < w * h; ++i)
            assert(image[i] == (i % w < w / 2 ? background : frame[i]));
        std::fill(depth.begin(), depth.end(), 0.f);
        clear();
    }
    // The satchel glow lasts longer than an RPG flash. It still clips
    // against an opaque wall and expires without affecting scene depth.
    Impact charge;
    charge.load(root);
    charge.blast(0, {0, 10, 0}, true);
    charge.draw(r, .48);
    assert(std::count_if(image.begin(), image.end(), [](uint32_t c) {
               return (c & 255) > 190 && ((c >> 16) & 255) > 190;
           }) > 1000);
    clear();
    std::fill(depth.begin(), depth.end(), .5f);
    charge.draw(r, .48);
    assert(!changes());
    std::fill(depth.begin(), depth.end(), 0.f);
    charge.draw(r, 2.);
    assert(!changes());
    // A surface 1 cm behind the particle should soften the intersection.
    std::fill(depth.begin(), depth.end(), 1.f / 10.01f);
    fx.draw(r, 3.04);
    auto near = image[h / 2 * w + w / 2] >> 16;
    std::fill(depth.begin(), depth.end(), 0.f);
    clear();
    fx.draw(r, 3.04);
    assert(near < (image[h / 2 * w + w / 2] >> 16));
    clear();
    fx.draw(r, 4.61);
    assert(!changes());
    // Recycle both pools without losing a live weapon effect.
    fx.shot(5, {0, 2, 0}, {0, 2, 0}, {1, 0, 0});
    for (int i = 0; i < 500; ++i) {
        fx.rocket(5, {0, -4, 0}, {0, -6, 0});
        fx.blast(5, {0, -6, 0});
    }
    fx.draw(r, 5.01);
    assert(changes() > 30);
    fx.load(root);
    clear();
    fx.draw(r, 5.01);
    assert(!changes());
    fx.trail(0, {0, 4, 0}, {1, 0, 0}, 1);
    fx.draw(r, .2);
    assert(!changes());
    fx.trail(0, {0, 4, 0}, {1, 0, 0}, 9);
    fx.draw(r, .2);
    assert(changes() > 100);
    clear();
    fx.draw(r, 1.5);
    assert(!changes());
    fx.load(root);
    fx.shot(1, {0, 2, 0}, {0, 2, 0}, {1, 0, 0});
    fx.draw(r, 1.01);
    assert(changes() > 30);
    clear();
    fx.draw(r, 1.12);
    assert(changes() > 0);
    clear();
    fx.draw(r, 2);
    assert(!changes());
    for (int i = 0; i < 150; ++i)
        fx.hit(3, {0, -3, 0}, {}, true);
    fx.draw(r, 3.02);
    assert(!changes());
    for (auto name :
         {"cr15_1st", "cr203_1st", "m16_1st", "m203_1st", "m249_1st", "m60_1st", "mp5_1st",
          "m21_1st", "m82_1st", "g3_1st", "g36_1st", "h50cal", "ug50cal", "minigun"}) {
        if (name[0] == 'g' && !std::filesystem::exists(root / "EXP1.PFF"))
            continue;
        fx.gun(root, std::string(name) + ".3di");
        fx.fire(4);
        int calls = 0;
        fx.local(r, 4.01, [&](Vertex) {
            ++calls;
            return Vertex{0, 0, 1};
        });
        assert(calls == 2 && changes() > 30);
        clear();
        fx.draw(r, 4.01);
        assert(!changes());
    }
    fx.gun(root, "cr15_1st.3di");
    fx.fire(5);
    WeaponPose pose("WPN_CAR15AUTO", 0, 0, 0, 0, .08);
    fx.local(r, 5.01, [&](Vertex v) { return pose.project(v); });
    assert(changes() > 100);
    std::cout << "Impact tests passed\n";
}
