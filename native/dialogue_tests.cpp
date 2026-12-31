#include "dialogue.hpp"
#include <cassert>
#include <iostream>
using namespace bhd;
int main(int argc, char **argv) {
    Dialogue d;
    assert(!d.decode({}));
    Bytes b = {'R', 'I', 'F', 'F', 42,  0,   0, 0,    'W',  'A', 'V', 'E', 'f', 'm', 't',  ' ', 16,
               0,   0,   0,   17,  0,   1,   0, 0x22, 0x56, 0,   0,   0,   0,   0,   0,    6,   0,
               4,   0,   'd', 'a', 't', 'a', 6, 0,    0,    0,   0,   0,   0,   0,   0x71, 0x8f};
    assert(d.decode(b) && d.rate == 22050);
    assert(d.samples == std::vector<int16_t>({0, 1, 12, -18, -22}));
    b[46] = 89;
    assert(!d.decode(b));
    b.pop_back();
    assert(!d.decode(b));
    if (argc < 2)
        return 0;
    auto file = std::filesystem::path(argv[1]) / "EXP1.PFF";
    if (!std::filesystem::exists(file))
        return 0;
    auto clip = member(file, "TDltC013.wav");
    assert(d.decode(clip) && d.rate == 22050 && d.samples.size() == 112212);
    assert(*std::max_element(d.samples.begin(), d.samples.end()) > 1000);
    std::cout << "TS04 first voice " << d.samples.size() << " samples at " << d.rate << " Hz\n";
}
