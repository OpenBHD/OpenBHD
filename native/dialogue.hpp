#pragma once
#include "runtime.hpp"
#include <algorithm>
#include <cstring>

namespace bhd {
// Decode retail mono IMA blocks to PCM16. The output format works on
// waveOut devices without relying on a system ADPCM codec.
struct Dialogue {
    unsigned rate = 0;
    std::vector<int16_t> samples;
    bool decode(const Bytes &b) {
        samples.clear();
        auto tag = [&](size_t p, const char *id) { return !std::memcmp(b.data() + p, id, 4); };
        auto word = [&](size_t p) { return unsigned(b[p]) | (unsigned(b[p + 1]) << 8); };
        auto size = [&](size_t p) { return word(p) | (word(p + 2) << 16); };
        if (b.size() < 12 || !tag(0, "RIFF") || !tag(8, "WAVE") || size(4) > b.size() - 8)
            return false;
        size_t end = 8ull + size(4), data = 0, length = 0, limit = 0, block = 0;
        unsigned format = 0, bits = 0;
        for (size_t pos = 12; pos + 8 <= end;) {
            size_t n = size(pos + 4), p = pos + 8;
            if (n > end - p)
                return false;
            if (tag(pos, "fmt ")) {
                if (n < 16 || word(p + 2) != 1)
                    return false;
                format = word(p);
                rate = size(p + 4);
                block = word(p + 12);
                bits = word(p + 14);
            } else if (tag(pos, "data")) {
                data = p;
                length = n;
            } else if (tag(pos, "fact") && n >= 4)
                limit = size(p);
            pos = p + n + (n & 1);
        }
        if (!data || !length || rate < 4000 || rate > 96000 || length > 16 * 1024 * 1024)
            return false;
        if (format == 1 && bits == 8) {
            samples.reserve(length);
            for (size_t i = 0; i < length; ++i)
                samples.push_back(int16_t((int(b[data + i]) - 128) * 256));
            return true;
        }
        if (format == 1 && bits == 16 && !(length & 1)) {
            samples.resize(length / 2);
            std::memcpy(samples.data(), b.data() + data, length);
            return true;
        }
        if (format != 17 || bits != 4 || block < 5)
            return false;
        constexpr int stepTable[] = {
            7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,
            23,    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,
            73,    80,    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,
            230,   253,   279,   307,   337,   371,   408,   449,   494,   544,   598,   658,
            724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
            2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
            7132,  7845,  8630,  9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
            22385, 24623, 27086, 29794, 32767};
        constexpr int adjust[] = {-1, -1, -1, -1, 2, 4, 6, 8};
        samples.reserve(length * 2);
        for (size_t p = data; p < data + length; p += block) {
            size_t stop = std::min(p + block, data + length);
            if (stop - p < 4 || b[p + 2] > 88)
                return false;
            int v = int16_t(word(p)), index = b[p + 2];
            samples.push_back(int16_t(v));
            for (size_t i = p + 4; i < stop; ++i) {
                for (int shift : {0, 4}) {
                    int code = (b[i] >> shift) & 15;
                    int step = stepTable[index];
                    int delta = (step >> 3) + ((code & 1) ? step >> 2 : 0) +
                                ((code & 2) ? step >> 1 : 0) + ((code & 4) ? step : 0);
                    v = std::clamp(v + ((code & 8) ? -delta : delta), -32768, 32767);
                    index = std::clamp(index + adjust[code & 7], 0, 88);
                    samples.push_back(int16_t(v));
                }
            }
        }
        if (limit && limit < samples.size())
            samples.resize(limit);
        return !samples.empty();
    }
};
} // namespace bhd
