#pragma once
#include "actors.hpp"
#include "briefing.hpp"
#include "hud.hpp"
#include "scene.hpp"

namespace bhd {
struct MissionScore {
    int completed = 0, objectives = 0, destroyed = 0, enemies = 0, friendlies = 0, civilians = 0;

    int unused = 0;
    MissionScore() = default;
    MissionScore(const Mission &mission, const Briefing &info, const EventRuntime &events, int used = 0)
        : unused(std::max(0, mission.saveLimit - used)) {
        for (size_t i = 0; i < info.objectives.size(); ++i) {
            if (info.objectives[i].empty())
                continue;
            ++objectives;
            completed += events.completed[i];
        }
        // The BH18 retail total of 150 is the enemy People partition.
        // Exclude scenery, vehicles and wildlife. Vaporize is not a death.
        for (size_t i = mission.actorStart; i < mission.objects.size(); ++i) {
            const auto &o = mission.objects[i];
            auto unit = events.life.find(o.id);
            if (!unit || o.type == 1550 || actorModel(o.type).empty())
                continue;
            if (unit->team == 2) {
                ++enemies;
                destroyed += unit->dead;
            } else if (unit->dead) {
                if (unit->team == 1)
                    ++friendlies;
                else if (unit->team == 0)
                    ++civilians;
            }
        }
    }
};

class Debrief {
    Hud::Image backdrop, font;
    Hud::Glyph glyphs[128]{};
    bool victory, killed;
    static Bytes background(const std::filesystem::path &root, bool win) {
        // Team Sabre replaces the win page. The purple loss page is still
        // loaded from the base game in the combined 1.4.0.20 install.
        if (win && std::filesystem::exists(root / "EXP1.PFF"))
            return member(root / "EXP1.PFF", "bhd_epil.tga");
        return member(root / "localres.pff", win ? "bhd_epil.tga" : "bhd_epl2.tga");
    }

  public:
    double reveal() const { return victory ? 7. : killed ? 4.5 : 6.; }
    double ready() const { return victory ? 13. : killed ? 8. : 9.; }
    int stage(double age) const {
        if (age < reveal())
            return -1;
        if (age >= ready())
            return 6;
        return std::min(victory ? 5 : 1, int((age - reveal()) / .8));
    }
    // Estimate the Last Stand pan from the tire stack and the three
    // LAVs in the closing frames. The original end script is not read.
    bool closing(Scene &scene, const Terrain &terrain, const Mission &mission, double age, int w,
                 int h, uint32_t *pixels, const Player *player = nullptr, double pitch = 0) const {
        if (age >= reveal() || !pixels || w <= 0 || h <= 0)
            return false;
        if (killed && player && !player->alive) {
            scene.draw(terrain, *player, 0, 1., w, h, pixels, 0, true, nullptr, nullptr, true,
                       nullptr, false, age);
            // 1.4.0.20, BH01 and a range encounter. The bars darken in
            // place, then the live picture fades to white inside them.
            const int bars = std::max(0, (h - w * 9 / 16) / 2);
            const int dark = int(256 * std::clamp(age / 1.5, 0., 1.));
            const int white = int(256 * std::clamp((age - 3.9) / .6, 0., 1.));
            for (int y = 0; y < h; ++y) {
                bool edge = y < bars || y >= h - bars;
                int weight = edge ? dark : white;
                if (!weight) continue;
                for (int x = 0; x < w; ++x) {
                    auto &color = pixels[size_t(y) * w + x];
                    unsigned gain = 256 - weight;
                    color = (((color & 0xff00ff) * gain >> 8) & 0xff00ff) |
                            (((color & 0xff00) * gain >> 8) & 0xff00);
                    if (!edge) color += (255 * weight >> 8) * 0x010101;
                }
            }
            return true;
        }
        if (!victory)
            return false;
        if (mission.code == "BH00" && player) {
            // The flag and tower move 1.76 times farther from screen
            // centre when the range switches to its letterboxed view.
            scene.draw(terrain, *player, pitch, 1.18, w, h, pixels, 0, true);
        } else if (mission.code == "BH18") {
            Player camera(mission.start);
            camera.carrier = -1;
            double t = std::clamp(age / reveal(), 0., 1.);
            camera.x = 2256.8 + 3. * t;
            camera.y = 2260. + 1.5 * t;
            camera.z = 35. + 1.9 * (1. - t);
            camera.heading = 143. + 78. * t;
            scene.draw(terrain, camera, -10. + 6. * t, .80 + .14 * t, w, h, pixels, 0, true);
        } else
            return false;
        int bars = std::max(0, (h - w * 9 / 16) / 2);
        std::fill_n(pixels, size_t(bars) * w, 0u);
        std::fill_n(pixels + size_t(h - bars) * w, size_t(bars) * w, 0u);
        return true;
    }
    Debrief(const std::filesystem::path &root, bool win, bool dead = false)
        : backdrop(background(root, win)), font(root / "localres.pff", "impac22b.fnt", 2),
          victory(win), killed(dead && !win) {
        for (int i = 32; i < 127; ++i) {
            auto *record = font.bytes.data() + 32 + (i - 32) * 20;
            uint32_t page;
            std::memcpy(&page, record, 4);
            float uv[4];
            std::memcpy(uv, record + 4, 16);
            for (float v : uv)
                if (!(v >= 0 && v <= 1))
                    throw std::runtime_error("Invalid debrief font");
            if (page >= 2 || uv[2] < uv[0] || uv[3] < uv[1])
                throw std::runtime_error("Invalid debrief glyph");
            glyphs[i] = {int(uv[0] * 256), int(uv[1] * 256 + page * 256),
                         int((uv[2] - uv[0]) * 256), int((uv[3] - uv[1]) * 256)};
        }
    }
    void draw(uint32_t *pixels, int w, int h, const MissionScore &stats, double age) const {
        if (!pixels || w <= 0 || h <= 0)
            return;
        // Both 640 by 480 pages have 60 black rows at each edge.
        // Fit the active 16:9 picture once, keeping retail coordinates.
        double scale = std::min(w / 1024., h / 576.);
        int left = int((w - 1024 * scale) * .5), first = int((h - 576 * scale) * .5);
        std::fill_n(pixels, size_t(w) * h, 0u);
        for (int y = 0; y < int(576 * scale); ++y)
            for (int x = 0; x < int(1024 * scale); ++x)
                pixels[size_t(y + first) * w + left + x] =
                    backdrop.filtered(std::clamp((x + .5) * .625 / scale - .5, 0., 639.),
                                      std::clamp((y + .5) * .625 / scale + 59.5, 60., 419.)) &
                    0xffffff;
        Hud::Frame f{pixels, w, h, 1.28 * scale};
        auto label = [&](double x, double y, const std::string &text, double anchor = 0.) {
            constexpr double spacing = 1.09;
            for (unsigned char c : text)
                x -= anchor * spacing * (glyphs[c].w - 3);
            for (unsigned char c : text) {
                auto g = glyphs[c];
                // Quantize before adding the viewport offset so moving the
                // page by whole pixels preserves bilinear sample weights.
                auto subpixel = [](double v) { return std::round(v * 256.) / 256.; };
                f.sprite(font, left + subpixel(scale * x), first + subpixel(scale * (y - 96)),
                         killed ? int(255 * std::clamp(age - reveal() - (y > 500 ? 2. : .7), 0., 1.)) : 255,
                         0xffffff, g, spacing / 1.28);
                x += spacing * (g.w - 3);
            }
        };
        if (victory) {
            int line = 0;
            auto row = [&](const char *title, const std::string &value) {
                int y = 159 + 48 * line++;
                if (stage(age) < line)
                    return;
                label(194, y, title);
                label(694, y, value, 1.);
            };
            row("Objectives",
                std::to_string(stats.completed) + "/" + std::to_string(stats.objectives));
            row("Enemy Targets Destroyed",
                std::to_string(stats.destroyed) + "/" + std::to_string(stats.enemies));
            row("Friendlies lost", std::to_string(stats.friendlies));
            row("Non-Combatants Lost", std::to_string(stats.civilians));
            row("Unused Save Games", std::to_string(stats.unused));
        } else if (stage(age) >= 1)
            label(512, 118, "Game Over.  Mission Incomplete.", .5);
        if (stage(age) == 6)
            label(512, victory ? 619 : 599, "Press ENTER to continue, or R to restart mission.",
                  .5);
    }
};
} // namespace bhd
