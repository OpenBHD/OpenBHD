#pragma once
#include "hud.hpp"
#include "save_slots.hpp"
#include <cstdio>

namespace bhd {
class SaveMenu {
    friend class FrontMenu;
    struct Typeface {
        Hud::Image sheet;
        Hud::Glyph glyphs[256]{};
        Typeface(const std::filesystem::path &root, const char *name, int pages)
            : sheet(root / "localres.pff", name, pages) {
            for (int i = 32; i < 256; ++i) {
                const auto *record = sheet.bytes.data() + 32 + (i - 32) * 20;
                uint32_t page;
                float uv[4];
                std::memcpy(&page, record, 4);
                std::memcpy(uv, record + 4, 16);
                for (auto v : uv)
                    if (!(v >= 0 && v <= 1))
                        throw std::runtime_error("Invalid save menu glyph");
                if (page >= unsigned(pages))
                    throw std::runtime_error("Invalid save menu font page");
                glyphs[i] = {int(uv[0]*256), int((uv[1]+page)*256),
                             int((uv[2]-uv[0])*256), int((uv[3]-uv[1])*256)};
            }
        }
        double measure(const std::string &s) const {
            int pixels = 0;
            for (unsigned char c : s) pixels += std::max(0, glyphs[c].w - 1);
            return pixels * 1.28;
        }
        void leftLabel(Hud::Frame f, int x, int y, const std::string &s, int span, uint32_t tint) const {
            f.scale = std::min(1.28, 1.28 * span / std::max(1., measure(s)));
            double pen = x;
            for (unsigned char c : s) {
                auto g = glyphs[c];
                if (g.w) f.sprite(sheet, pen, y, 255, tint, g);
                pen += std::max(0, g.w - 1) * f.scale;
            }
        }
        void label(Hud::Frame f, double x, int y, const std::string &s, uint32_t tint) const {
            int gap = sheet.height > 256 ? 3 : 1;
            f.scale = 1.28;
            int width = 0;
            for (unsigned char c : s)
                width += glyphs[c].w - gap;
            x -= width * f.scale / 2;
            for (unsigned char c : s) {
                auto g = glyphs[c];
                if (g.w)
                    f.sprite(sheet, x, y, 255, tint, g);
                x += (g.w - gap) * f.scale;
            }
        }
    };
    Hud::Image background;
    Typeface normal, button;
    std::array<slots::Slot, slots::count> entries;
    std::array<bool, slots::count> damaged{};
    static int left(int i) { return 168 + i%3*236; }
    static int top(int i) { return i < 3 ? 97 : i < 6 ? 315 : 530; }
  public:
    static constexpr int width = 1024, height = 768;
    int selected = -1;
    SaveMenu(const std::filesystem::path &root, const std::filesystem::path &base, const Mission &m)
        : background(member(root / (std::filesystem::exists(root / "EXP1.PFF") ?
                                    "EXP1.PFF" : "localres.pff"), "bhd_lgam.tga"), 800, 600),
          normal(root, "arial22.fnt", 1), button(root, "impac28b.fnt", 2) {
        for (int i = 0; i < slots::count; ++i) {
            auto path = slots::file(base, m.code, i+1);
            if (!std::filesystem::exists(path))
                continue;
            try {
                auto entry = slots::read(path);
                entries[i].number = entry.number;
                entries[i].seconds = entry.seconds;
                entries[i].image = std::move(entry.image);
                if (selected < 0)
                    selected = i;
            } catch (const std::runtime_error &) {
                damaged[i] = true;
            }
        }
    }
    bool select(int i) {
        if (i < 0 || i >= slots::count || !entries[i].number)
            return false;
        selected = i;
        return true;
    }
    void move(int delta) {
        for (int i = selected + delta; i >= 0 && i < slots::count; i += delta)
            if (select(i))
                break;
    }
    int hit(int x, int y) const {
        if (y >= 719 && y < 759) {
            if (x >= 16 && x < 149)
                return -2;
            if (x >= 874 && x < 1008)
                return -3;
        }
        for (int i = 0; i < slots::count; ++i)
            if (x >= left(i) && x < left(i)+216 && y >= top(i) && y < top(i)+193)
                return i;
        return -1;
    }
    void draw(std::vector<uint32_t> &pixels, const std::string &title) const {
        pixels.assign(width * height, 0);
        Hud::Frame f{pixels.data(), width, height, 1.28};
        f.sprite(background, 0, 0);
        f.scale = 1.;
        for (int i = 0; i < slots::count; ++i) {
            int x = left(i), y = top(i);
            const auto &slot = entries[i];
            if (slot.number)
                for (int j = 0; j < 165; ++j)
                    for (int k = 0; k < 216; ++k)
                        pixels[(y+j)*width+x+k] = slot.image[(j*slots::side/165)*slots::side+k*slots::side/216];
            for (int j = 0; j < 28; ++j)
                for (int k = 0; k < 215; ++k) {
                    int dy = std::min(j, 27 - j), dx = std::min(k, 214 - k);
                    if (dx + dy < 3)
                        continue;
                    bool edge = !dy || !dx || dx + dy == 3;
                    pixels[(y+165+j)*width+x+k+1] = edge ? 0xaa9058 :
                        selected == i ? (dx == 1 || dy == 1 ? 0x241307 : j < 5 ? 0xcb915a :
                                         j > 22 ? 0x65280f : 0x914923) : 0x312e19;
                }
            if (slot.number) {
                char stamp[48];
                unsigned s = slot.seconds;
                std::snprintf(stamp, sizeof(stamp), "%d. [%02uh %02um %02us]", i+1, s/3600, s/60%60, s%60);
                normal.label(f, x+108, y+166, stamp, selected == i ? 0xffb453 : 0xeeeeee);
            } else if (damaged[i])
                normal.label(f, x+108, y+166, "Unreadable", 0xeeaa77);
        }
        normal.label(f, 512, 728, title, 0xeeeeee);
        button.label(f, 80, 721, "BACK", 0xeeeeee);
        button.label(f, 946, 721, "OK", selected >= 0 ? 0xeeeeee : 0x888888);
    }
};
} // namespace bhd
