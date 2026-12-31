#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace bhd {
// Pixel coordinates in the 2048-wide working sheet. Keep transparent
// regions, insignia, skin, equipment markings and UV borders intact.
struct Tailoring {
    enum Layout { None, Operator, Head, Hide, Tail, Fin, Cloth } layout = None;
    explicit Tailoring(std::string name) {
        for (char &c : name)
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        if (name == "a_c_skn1.dds")
            layout = Hide;
        else if (name == "a_c_tail.dds")
            layout = Tail;
        else if (name == "a_c_fin.dds")
            layout = Fin;
        else if (name == "adltatan.dds" || name == "cdltbdy.dds" || name == "cdltbdy2.dds")
            layout = Operator;
        else if (name == "a_rngr01.dds" || name == "a_tenth.dds" || name == "a_medc01.dds")
            layout = Cloth;
        else if (name.rfind("idltf0", 0) == 0 || name == "a_face.dds" ||
                 name.rfind("cdlthd", 0) == 0)
            layout = Head;
    }
    static float noise(unsigned x, unsigned y) {
        auto hash = x * 0x7feb352du + y * 0x9e3779b9u;
        hash ^= hash >> 16;
        hash *= 0x846ca68bu;
        hash ^= hash >> 15;
        return float(hash >> 8) / 16777216.f - .5f;
    }
    float textile(int x, int y) const {
        // Alternating warp, weft and double ripstop threads.
        const bool warp = ((x / 3 + y / 3) & 1) == 0;
        float weave = (((warp ? x : y) % 3) - 1) * .054f;
        float ripstop = (x % 44 < 2 || y % 44 < 2)     ? .055f
                        : (x % 44 == 2 || y % 44 == 2) ? -.045f
                                                       : 0.f;
        return weave + ripstop + noise(x, y) * .09f;
    }
    float vest(int x, int y) const {
        float gain = textile(x, y);
        // The two vertical straps and horizontal waist band are already
        // inked on the back of the vest. Follow their existing seams.
        if (x > 573 && x < 1048 && y > 1232 && y < 2012) {
            int left = 639 + (y - 1232) / 14, right = 957 - (y - 1232) / 12;
            int d = std::min(std::abs(y - 1708), std::abs(y - 1749));
            if (y < 1708)
                d = std::min({d, std::abs(x - left), std::abs(x - left - 40), std::abs(x - right),
                              std::abs(x - right - 40)});
            if (d < 4)
                gain += d == 0 ? -.23f : ((x + y) % 10 < 7 ? .22f : -.06f);
            if (y > 1320 && y < 1650 && x > left + 55 && x < right - 15) {
                // Three rows of folded nylon webbing with bar tacks.
                int row = (y - 1320) % 106;
                if (row < 67) {
                    gain += row < 6 ? .21f : row > 58 ? -.23f : .08f;
                    if ((x - 700) % 78 < 4)
                        gain -= .19f;
                    if ((row == 11 || row == 53) && x % 10 < 6)
                        gain += .24f;
                } else if (row < 78)
                    gain -= .16f;
            }
        }
        return gain;
    }
    float scales(int x, int y) const {
        // Broad ventral plates taper into staggered flank scutes. Match
        // the centerline and direction of the stock body and tail UVs.
        int band = std::abs(x - 1024);
        bool belly = layout == Hide && band < 336;
        int w = belly ? 250 : layout == Tail ? 44 : 32, h = belly ? 26 : layout == Tail ? 55 : 24;
        int j = y / h, i = (x + (j & 1) * (w / 2)) / w;
        float u = float((x + (j & 1) * (w / 2)) % w + .5f) / w * 2 - 1;
        float v = float(y % h + .5f) / h * 2 - 1;
        float q = u * u * u * u + v * v * v * v;
        float ridge = std::clamp((q - .48f) * 2.4f, 0.f, 1.f);
        return -.26f * ridge + .08f * (1 - q) - .13f * v + .13f * noise(i, j) + .10f * noise(x, y);
    }
    unsigned texel(unsigned rgba, int x, int y) const {
        float gain = 0;
        switch (layout) {
        case Head:
            gain = .045f * noise(x / 2, y / 2) + .028f * noise(x / 8, y / 8);
            break;
        case Operator:
            if (x > 1090 && y > 100 && y < 1400)
                gain = textile(x, y);
            if (x < 1060 && y > 1160)
                gain = vest(x, y);
            break;
        case Cloth:
            gain = textile(x, y) * .72f;
            break;
        case Hide:
        case Tail:
        case Fin:
            gain = scales(x, y);
            break;
        default:
            break;
        }
        auto c = [&](int s) {
            float v = float((rgba >> s) & 255);
            return unsigned(std::clamp(v + (v + 12) * gain + .5f, 0.f, 255.f)) << s;
        };
        return (rgba & 0xff000000) | c(16) | c(8) | c(0);
    }
};
} // namespace bhd
