#include "discovery.hpp"
#include <cassert>
#include <iostream>

using namespace bhd::lan;
using Bytes = std::array<uint8_t, replySize>;

static void put(Bytes &data, size_t i, uint32_t v) {
    for (int n = 0; n < 4; ++n)
        data[i + n] = uint8_t(v >> (8 * n));
}

// Synthetic packets. Only fields relevant to discovery are populated.
static Bytes reply() {
    Bytes b{};
    put(b, 4, 0x011d1011);
    put(b, 36, 4);
    put(b, 40, 1);
    put(b, 268, 2);
    put(b, 276, 0x01040014);
    b[44] = 'A';
    return b;
}

int main() {
    auto b = reply();
    auto read = [&] { return parse(b.data(), b.size()); };
    assert(read() && read()->cooperative() && !read()->full() && !read()->dedicated);
    assert(!parse(nullptr, replySize));
    for (size_t n = 0; n < replySize; ++n)
        assert(!parse(b.data(), n));
    assert(!parse(b.data(), replySize + 1));
    for (size_t i : {4, 5, 6, 7, 276, 277, 278, 279}) {
        b[i] ^= 0x80;
        assert(!read());
        b[i] ^= 0x80;
    }
    for (int c : {0, 1, 9, 27, 31, 127}) {
        b[44] = uint8_t(c);
        assert(!read());
    }
    std::fill(b.begin() + 44, b.begin() + 108, 'x');
    b[108] = 'y';
    assert(read()->name == std::string(64, 'x'));
    b[45] = 0;
    b[46] = 1;
    assert(read()->name == "x");
    b = reply();
    put(b, 36, 256);
    put(b, 40, 256);
    assert(read()->full());
    put(b, 40, 257);
    assert(!read());
    put(b, 36, 257);
    assert(!read());
    put(b, 272, 1);
    assert(read()->dedicated && read()->full() && read()->players == 256);
    put(b, 40, 0);
    assert(!read());
    put(b, 36, 1);
    put(b, 40, 1);
    assert(!read());
    put(b, 36, 5);
    put(b, 272, 2);
    assert(!read());
    put(b, 272, 0);
    put(b, 36, 0);
    put(b, 40, 0);
    assert(!read());

    Results results;
    auto accept = [&](const std::string &address, unsigned ms) {
        return results.accept(address, port, b.data(), b.size(), ms, true);
    };
    b = reply();
    assert(!results.accept("127.0.0.1", port + 1, b.data(), b.size(), 0));
    put(b, 268, 1);
    assert(!accept("127.0.0.1", 1));
    put(b, 268, 2);
    assert(accept("127.0.0.1", 2));
    put(b, 40, 4);
    assert(accept("127.0.0.1", 4));
    assert(results.servers().size() == 1 && results.servers().front().game.full());
    assert(results.servers().front().elapsedMs == 2);
    for (size_t i = 2; i <= Results::capacity; ++i)
        assert(accept("127.0.0." + std::to_string(i), 5));
    assert(!accept("127.0.0.250", 6));
    assert(results.servers().size() == Results::capacity);
    std::cout << "Discovery parser checks passed\n";
}
