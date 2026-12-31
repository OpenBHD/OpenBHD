#pragma once
#include "gameplay.hpp"
#include "terrain.hpp"
#include "world.hpp"
#include <cstring>
#include <optional>

namespace bhd {
// Coordinates below are the retail 1024 x 768 draw positions. The two sides
// anchor independently so a wide field of view does not stretch the artwork.
class Hud {
    friend class Debrief;
    friend class SaveMenu;
    friend class FrontMenu;
    struct Image {
        Bytes bytes;
        int width, height;
        size_t offset;
        bool flip;
        Image(const std::filesystem::path &archive, const char *name, int w, int h)
            : bytes(member(archive, name)), width(w), height(h), offset(18), flip(false) {
            if (bytes.size() < 18 || bytes[1] || bytes[2] != 2 || bytes[16] != 32 ||
                bytes[12] + 256 * bytes[13] != w || bytes[14] + 256 * bytes[15] != h ||
                bytes.size() < 18u + bytes[0] + 4u * w * h)
                throw std::runtime_error(std::string("Unsupported HUD image ") + name);
            offset += bytes[0];
            flip = !(bytes[17] & 32);
        }
        // Retail Arial bold uses FNT0 with 224 glyph records and a BGRA page.
        Image(const std::filesystem::path &archive, const char *name, int pages = 1)
            : bytes(member(archive, name)), width(256), height(256 * pages), offset(4512),
              flip(false) {
            if (bytes.size() != offset + 256 * 256 * 4 * pages || std::memcmp(bytes.data(), "FNT0", 4))
                throw std::runtime_error("Unsupported HUD font");
        }
        // Debrief backdrops are uncompressed BGR, unlike the alpha HUD sprites.
        explicit Image(Bytes tga, int w = 640, int h = 480) : width(w), height(h), offset(0), flip(false) {
            if (tga.size() < 18 || tga[1] || tga[2] != 2 || tga[16] != 24 ||
                (tga[17] & 16) || tga[12] + 256 * tga[13] != width ||
                tga[14] + 256 * tga[15] != height ||
                tga.size() < 18u + tga[0] + 3u * width * height)
                throw std::runtime_error("Invalid menu backdrop");
            flip = !(tga[17] & 32);
            bytes.resize(std::size_t(4) * width * height, 255);
            for (size_t i = 0, j = 18 + tga[0]; i < bytes.size(); i += 4, j += 3)
                std::memcpy(bytes.data() + i, tga.data() + j, 3);
        }
        uint32_t sample(int x, int y) const {
            if (x < 0 || y < 0 || x >= width || y >= height)
                return 0;
            if (flip)
                y = height - 1 - y;
            uint32_t rgba;
            std::memcpy(&rgba, bytes.data() + offset + 4 * (y * width + x), 4);
            return rgba;
        }
        // Fixed-point bilinear sampling for the rotated ring and scaled labels.
        static uint32_t mix(uint32_t a, uint32_t b, unsigned f) {
            return ((((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8) & 0xff00ff) |
                   ((((a >> 8 & 0xff00ff) * (256 - f) + (b >> 8 & 0xff00ff) * f)) & 0xff00ff00);
        }
        uint32_t filtered(double x, double y) const {
            int i = int(std::floor(x)), j = int(std::floor(y));
            unsigned fx = unsigned((x - i) * 256), fy = unsigned((y - j) * 256);
            return mix(mix(sample(i, j), sample(i + 1, j), fx),
                       mix(sample(i, j + 1), sample(i + 1, j + 1), fx), fy);
        }
    };
    struct Glyph {
        int x, y, w, h;
    };
    Glyph glyphs[256]{}, noticeGlyphs[256]{};
    Image weapon, magazine, round, stance, crouched, prone, ring, damage, icons, indicator, font, noticeFont;
    Image satchelIcon, detonatorIcon;
    std::optional<Image> mountedSight;
    static constexpr uint32_t green = 0x00ff00;
    inline static thread_local uint32_t *overlay = nullptr;
    struct Frame {
        uint32_t *pixels;
        int w, h;
        double scale;
        void blend(int x, int y, uint32_t color, unsigned alpha) const {
            if (!alpha || x < 0 || x >= w || y < 0 || y >= h)
                return;
            auto &dst = pixels[y * w + x];
            unsigned inv = 256 - alpha;
            // A resident scene needs premultiplied RGB and accumulated coverage.
            unsigned coverage = pixels == overlay ? std::min(255u, alpha + (((dst >> 24) * inv) >> 8)) : 0;
            dst = (coverage << 24) | ((((color & 0xff00ff) * alpha + (dst & 0xff00ff) * inv) >> 8) & 0xff00ff) |
                  ((((color & 0xff00) * alpha + (dst & 0xff00) * inv) >> 8) & 0xff00);
        }
        void sprite(const Image &im, double x, double y, int opacity = 255,
                    uint32_t tint = 0xffffff, Glyph glyph = {0, 0, 0, 0},
                    double stretch = 1.) const {
            if (!glyph.w)
                glyph = {0, 0, im.width, im.height};
            int x0 = int(std::round(x)), y0 = int(std::round(y));
            int x1 = int(std::round(x + glyph.w * scale * stretch)),
                y1 = int(std::round(y + glyph.h * scale));
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i) {
                    uint32_t c = im.filtered(glyph.x + (i + .5 - x) / (scale * stretch) - .5,
                                             glyph.y + (j + .5 - y) / scale - .5);
                    auto color = c;
                    if (tint != 0xffffff) {
                        color = 0;
                        for (unsigned shift : {0u, 8u, 16u})
                            color |= (((c >> shift) & 255) * ((tint >> shift) & 255) / 255)
                                     << shift;
                    }
                    blend(i, j, color, (c >> 24) * opacity / 255);
                }
        }
    };

    void text(const Frame &f, double x, double y, const std::string &s, bool right = false,
              uint32_t tint = green) const {
        double span = 3;
        for (unsigned char c : s)
            span += glyphs[c].w - 3;
        if (right)
            x -= span * f.scale;
        x = std::max(x, 4. * f.scale);
        for (unsigned char c : s) {
            if (x > f.w)
                break;
            Glyph g = glyphs[c];
            if (g.w)
                f.sprite(font, x, y, 255, tint, g);
            x += (g.w - 3) * f.scale;
        }
    }

    void compass(const Frame &f, const Player &p, const Terrain &t,
                 const std::vector<Object> &objects, size_t actorStart, int x, int y,
                 const Object *waypoint, const World *world, double mapZoom = .2,
                 bool reverseNorth = false) const;

  public:
    class Overlay {
        uint32_t *before = overlay;
      public:
        explicit Overlay(uint32_t *layer) { overlay = layer; }
        ~Overlay() { overlay = before; }
        Overlay(const Overlay &) = delete;
        Overlay &operator=(const Overlay &) = delete;
    };
    template<class Match>
    void scoreboard(uint32_t *pixels, int w, int h, const Match &lan) const {
        const auto &a = lan.arena;
        const unsigned columns = lan.count > 16 ? 2 : 1;
        const unsigned rows = (lan.count + columns - 1) / columns;
        const int wide = 298 * columns, high = (rows + 1) * 24 + 12;
        double scale = std::min({std::max(1., h / 850.), w * .97 / wide, h * .84 / high});
        Frame f{pixels, w, h, scale};
        int x = int((w - wide * scale) / 2), y = int((h - high * scale) / 2);
        for (int j = 0; j < high * scale; ++j)
            for (int i = 0; i < wide * scale; ++i)
                f.blend(x + i, y + j, j < 29 * scale ? 0x58350e : 0x17190c, 220);
        for (unsigned col = 0; col < columns; ++col) {
            auto cell = [&](int dx, unsigned row, const std::string &s, bool highlight = true) {
                text(f, x + (298 * col + dx) * scale, y + (6 + row * 24) * scale, s, false,
                     highlight ? 0xffcf71 : 0xf6f3dd);
            };
            cell(10, 0, "Player");
            if (a.mode == 2) cell(100, 0, "Team");
            cell(164, 0, "Kills");
            cell(221, 0, "Deaths");
            for (unsigned row = 1; row <= rows; ++row) {
                unsigned i = col * rows + row - 1;
                if (i >= lan.count) break;
                bool you = i == lan.local;
                cell(10, row, "P" + std::to_string(i + 1) + (you ? " (you)" : ""), you);
                if (a.mode == 2) cell(110, row, std::to_string(a.team(i)), you);
                cell(169, row, std::to_string(a.frags[i]), you);
                cell(230, row, std::to_string(a.deaths[i]), you);
            }
        }
    }
    void caption(uint32_t *pixels, int w, int h, int row, const std::string &message) const {
        double scale = std::max(1., std::min(w / 1024., h / 768.));
        text({pixels, w, h, scale}, 16 * scale, (12 + row * 23) * scale, message, false, 0xffdf8b);
    }
    // Retail's numeric readout uses a fast planar distance estimate.
    // Keep true distance for radar placement, clipping and navigation.
    static int displayMetres(double dx, double dy) {
        dx = std::abs(dx);
        dy = std::abs(dy);
        return int(std::max(dx, dy) + std::min(dx, dy) * (11. / 32.));
    }
    static std::string grid(const Mission &m, const Player &p) {
        // MED 2043 marks the commander map center. Without it, a fresh
        // retail session uses world coordinates, including on Shore Patrol.
        auto anchor = std::find_if(m.objects.begin(), m.objects.end(),
                                   [](const Object &o) { return o.type == 2043; });
        // Retail probes put column A at 25 m. Rows include their upper
        // edge. The editor origin is truncated to whole cells toward zero.
        int column = int(std::floor((p.x - 25.) / 50.));
        int row = int(std::ceil(p.y / 50.)) - 1;
        if (anchor != m.objects.end()) {
            column -= int(anchor->x / 50.);
            row -= int(anchor->y / 50.);
        }
        constexpr int columns = 26 + 26 * 26;
        column = (column % columns + columns) % columns;
        std::string label = "(";
        if (column >= 26)
            label += char('A' + column / 26 - 1);
        label += char('A' + column % 26);
        return label + "," + std::to_string(row) + ")";
    }
    explicit Hud(const std::filesystem::path &archive,
                 const RifleProfile &profile = rifleProfile({}))
        : weapon(archive.parent_path() / profile.archive, profile.icon, 128, 64),
          magazine(archive, "h_clip.tga", 128, 16), round(archive, "h_round.tga", 4, 16),
          stance(archive, "stance_1.tga", 128, 128), crouched(archive, "stance_2.tga", 128, 128),
          prone(archive, "stance_3.tga", 128, 128), ring(archive, "compring.tga", 128, 128),
          damage(archive, "dmgslice.tga", 128, 128), icons(archive, "tsdicon.tga", 16, 304),
          indicator(archive, "wpindctr.tga", 32, 128), font(archive, "arial14b.fnt"),
          noticeFont(archive, "arial16b.fnt"), satchelIcon(archive, "h_satchl.tga", 128, 64),
          detonatorIcon(archive, "h_deton.tga", 128, 64) {
        if (profile.mounted())
            mountedSight.emplace(archive, "50cal.tga", 64, 64);
        auto readGlyphs = [](const Image &page, Glyph *out) {
            for (int i = 32; i < 256; i++) {
                float uv[4];
                std::memcpy(uv, page.bytes.data() + 36 + (i - 32) * 20, 16);
                for (float v : uv)
                    if (!(v >= 0 && v <= 1))
                        throw std::runtime_error("Invalid HUD font bounds");
                int x = int(uv[0] * 256), y = int(uv[1] * 256);
                out[i] = {x, y, int(uv[2] * 256) - x, int(uv[3] * 256) - y};
            }
        };
        readGlyphs(font, glyphs);
        readGlyphs(noticeFont, noticeGlyphs);
        // Bring the baked black outline and antialiased strokes up to
        // the opacity of the retail message overlay before filtering.
        for (size_t i = noticeFont.offset + 3; i < noticeFont.bytes.size(); i += 4)
            noticeFont.bytes[i] = uint8_t(std::min(255, 2 * int(noticeFont.bytes[i])));
    }

    void draw(uint32_t *pixels, int w, int h, const Mission &mission, const Player &p,
              const Terrain &t, const Rifle &rifle, const std::string &status,
              const std::vector<Object> *live = nullptr, const Object *waypoint = nullptr,
              const World *world = nullptr, GunPrompt prompt = {}, bool friendly = false,
              int satchels = -1, bool detonator = false,
              const std::vector<std::string> &saveMessages = {}) const {
        const double s = std::min(w / 1024., h / 768.);
        if (s <= 0)
            return;
        Frame f{pixels, w, h, s};
        if (p.alive && p.hurt > 0) {
            unsigned opacity = unsigned(60 * std::min(1., p.hurt * 2));
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i)
                    f.blend(i, j, 0xb40000, opacity);
        }
        if (p.alive && p.submerged) {
            // TS06 at 1024x768 has a 200x10 outline. Air drains from both ends.
            const int cx = w / 2, cy = int(std::round(85 * s));
            const int edge = std::max(1, int(std::round(s)));
            const int halfWidth = int(std::round(100 * s));
            const int halfHeight = std::max(2 * edge + 1, int(std::round(5 * s)));
            const int air =
                int(std::round((halfWidth - 2 * edge - 1) * std::clamp(double(p.breath), 0., 1.)));
            for (int j = -halfHeight; j < halfHeight; ++j)
                for (int i = -halfWidth; i < halfWidth; ++i) {
                    bool border = i < edge - halfWidth || i >= halfWidth - edge ||
                                  j < edge - halfHeight || j >= halfHeight - edge;
                    bool filled = i >= -air && i <= air && air > 0 && j >= 2 * edge - halfHeight &&
                                  j < halfHeight - 2 * edge;
                    f.blend(cx + i, cy + j, border || filled ? green : 0, 256);
                }
            text(f, cx - 20 * s, cy + 8 * s, "Breath");
        }
        if (prompt.visible && std::abs(prompt.x) * h + 32 * s < w * .5 &&
            std::abs(prompt.y) * h + 11 * s < h * .5 && p.alive && !p.usingGun &&
            !rifle.mounted() && rifle.aim < .1) {
            const std::string label = prompt.fifty ? ".50 Cal" : "Minigun";
            int span = 3;
            for (unsigned char c : label)
                span += glyphs[c].w - 3;
            int cx = int(std::round(w * .5 + prompt.x * h));
            int cy = int(std::round(h * .5 + prompt.y * h));
            int halfWidth = int(std::ceil((span * .5 + 2) * s)),
                halfHeight = int(std::ceil(10 * s));
            int edge = std::max(1, int(std::round(s)));
            for (int j = -halfHeight; j < halfHeight; ++j)
                for (int i = -halfWidth; i < halfWidth; ++i) {
                    bool border = i < edge - halfWidth || i >= halfWidth - edge ||
                                  j < edge - halfHeight || j >= halfHeight - edge;
                    f.blend(cx + i, cy + j, border ? green : 0, border ? 255 : 190);
                }
            text(f, cx - span * .5 * s, cy - 8 * s, label);
        }
        double left = w > h * 4 / 3 ? w * .025 : 12 * s;
        double right = w > h * 4 / 3 ? w * .025 : 18 * s;
        double bottom = w > h * 4 / 3 ? h * .025 - 6 * s : 0.;
        auto row = [&](double y) { return h - bottom - (768 - y) * s; };
        // The retail warning also appears over a magnified sight with
        // the four ordinary crosshair strokes hidden.
        int cx = w / 2, cy = h / 2;
        uint32_t sightColor = friendly ? 0xff0202 : 0xffffff;
        int stroke = std::max(1, int(std::round(s)));
        auto mark = [&](int x, int y, unsigned opacity) {
            for (int v = -stroke / 2; v < (stroke + 1) / 2; ++v)
                for (int u = -stroke / 2; u < (stroke + 1) / 2; ++u)
                    f.blend(cx + x + u, cy + y + v, sightColor, opacity);
        };
        if (p.alive && !rifle.mounted() && rifle.aim < .92) {
            // Measured against the flat night sky and a uniform wall
            // at 1024 by 768. Each arm brightens toward its outside end.
            constexpr unsigned opacity[] = {5, 73, 119, 157, 191, 207, 256, 249};
            int gap = std::max(1, int(std::round((5 - 4 * rifle.aim + 4 * rifle.kick) * s)));
            int length = std::max(1, int(std::round(8 * s)));
            mark(0, 0, 256);
            for (int sign : {-1, 1})
                for (int i = 0; i < length; ++i) {
                    int d = sign * (gap + i);
                    auto alpha = opacity[(i * 8 + 4) / length];
                    mark(d, 0, alpha);
                    mark(0, d, alpha);
                }
        }
        int hp = p.alive ? std::clamp(p.health, 0, 100) : 0;
        unsigned red = std::min(255, (100 - hp) * 255 / 50);
        unsigned greenLevel = std::min(255, hp * 255 / 50);
        auto silhouette = [&](Posture pose, int opacity) {
            const auto &icon = pose == Posture::Standing ? stance
                               : pose == Posture::Crouching ? crouched : prone;
            f.sprite(icon, left, row(471), opacity, (red << 16) | (greenLevel << 8));
        };
        // The previous silhouette lingers briefly behind the new one.
        double fade = std::clamp(1. - p.stanceAge / 1.5, 0., 1.);
        if (fade > 0)
            silhouette(p.previous, int(92 * fade));
        silhouette(p.posture, 162 + int(93 * fade));
        const auto &icon = detonator ? detonatorIcon : satchels >= 0 ? satchelIcon : weapon;
        f.sprite(icon, left, row(625), 242);
        if (detonator || satchels >= 0) {
            text(f, left, row(608), detonator ? "Detonator" : "Satchel Charge");
            if (!detonator)
                text(f, left + 102 * s, row(669), std::to_string(satchels), true);
        } else if (rifle.mounted()) {
            text(f, left, row(608), rifle.profile.label);
            if (p.alive && mountedSight)
                f.sprite(*mountedSight, w * .5 - 32 * s, h * .5 - 32 * s, 255, sightColor);
        } else {
            f.sprite(magazine, left, row(693), 76);
            const int slots = std::min(30, rifle.capacity);
            const int visible = (slots * rifle.magazine + rifle.capacity - 1) / rifle.capacity;
            const double spacing = 120. / slots;
            for (int i = 0; i < visible; i++)
                f.sprite(round, left + (4 + spacing * i) * s, row(693), 165, 0xffffff, {},
                         spacing / 4.);
            const char *state = rifle.reload     ? "Reloading"
                                : rifle.magazine ? rifle.profile.label
                                : rifle.reserve  ? "R   Reload"
                                                 : "Out of ammo";
            text(f, left, row(608), state);
            text(f, left + 102 * s, row(669), rifle.ammoText(), true);
        }
        if (p.alive && friendly) {
            int first = std::max(1, int(std::round(4 * s)));
            int last = std::max(first, int(std::round(13 * s)));
            for (int i = first; i <= last; ++i)
                for (int sign : {-1, 1}) {
                    mark(i, sign * i, 256);
                    mark(-i, sign * i, 256);
                }
        }
        compass(f, p, t, live ? *live : mission.objects, mission.actorStart,
                int(w - right - 90 * s), int(row(604)), waypoint, world, mission.mapZoom,
                mission.reverseNorth);
        auto label = grid(mission, p);
        text(f, w - right - 12 * s + 1, row(696) + 1, label, true, 0);
        text(f, w - right - 12 * s, row(696), label, true);
        text(f, w - right - 12 * s, row(746), "Mission: " + mission.title, true);
        if (!saveMessages.empty() || (!status.empty() && status != mission.title && status != "Campaign preview")) {
            // Retail mission messages use the larger outlined page.
            // The 83-character Radio Aidid instruction spans 522 pixels.
            constexpr double aspect = .86;
            double limit = ((w - left - right) / s - 198) / aspect;
            std::vector<std::string> lines;
            std::istringstream paragraphs(status == mission.title || status == "Campaign preview" ? "" : status);
            for (std::string paragraph; std::getline(paragraphs, paragraph);) {
                std::string line;
                double used = 0;
                std::istringstream words(paragraph);
                for (std::string word; words >> word;) {
                    double len = 0;
                    for (unsigned char c : word)
                        len += noticeGlyphs[c].w - 3;
                    if (!line.empty() && used + len > limit) {
                        lines.push_back(line);
                        line.clear();
                        used = 0;
                    }
                    if (!line.empty())
                        line += " ";
                    line += word;
                    used += len + noticeGlyphs[32].w - 3;
                }
                if (!line.empty())
                    lines.push_back(line);
            }
            size_t messages = std::min<size_t>(3, saveMessages.size());
            if (lines.size() > 3 - messages)
                lines.resize(3 - messages);
            auto normal = lines.size();
            lines.insert(lines.end(), saveMessages.end() - messages, saveMessages.end());
            for (size_t i = 0; i < lines.size(); ++i) {
                double y = row(711 + 19 * i), x = left + s;
                for (unsigned char c : lines[i]) {
                    auto g = noticeGlyphs[c];
                    if (!g.w)
                        continue;
                    f.sprite(noticeFont, x, y, 255, i < normal ? 0xffffff : 0xffd56b, g, aspect);
                    x += (g.w - 3) * s * aspect;
                }
            }
        }
    }
};
} // namespace bhd

#include "hud_radar.inl"
