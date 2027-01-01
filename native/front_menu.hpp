#pragma once
#include "audio_options.hpp"
#include "briefing.hpp"
#include "save_menu.hpp"
#include <sstream>
#include <utility>

namespace bhd {
// Both clients use the same logical canvas and hit regions. Never stretch
// the installed 4:3 artwork to fit a widescreen viewport.
class FrontMenu {
  public:
    enum class Action { None, Start, Load, Save, Resume, Restart, Fullscreen, Sound, Quit };
    enum class Page { Closed, Main, Missions, Pause, Sound, Network, Profile, Options };

  private:
    Page page = Page::Closed;
    const std::vector<std::string> &codes;
    const std::filesystem::path root;
#include "front_missions.inl"
#include "front_sound.inl"
    std::vector<uint32_t> background;
    SaveMenu::Typeface label, heading, titleFace;
#include "front_title.inl"
    bool online = false, custom = false;
    int first = 0;
    struct Choice {
        const char *name;
        Action action;
    };
    std::vector<Choice> choices() const {
        using A = Action;
        if (page == Page::Sound)
            return {{"OUTPUT", A::None},     {"MASTER", A::None},   {"EFFECTS", A::None},
                    {"VOICE", A::None},      {"AMBIENCE", A::None}, {"REVERB", A::None},
                    {"NIGHT MODE", A::None}, {"MUSIC", A::None}, {"BACK", A::None}};
        if (page == Page::Main)
            return {{"SINGLE PLAYER", A::None},
                    {"MULTIPLAYER", A::None},
                    {"PLAYER INFO", A::None},
                    {"OPTIONS", A::None},
                    {"EXIT GAME", A::Quit}};
        if (page == Page::Profile)
            return {{"NAME", A::None}, {"LOAD LATEST", A::Load}, {"BACK", A::None}};
        if (page == Page::Options)
            return {{"SOUND", A::Sound},
                    {"FULLSCREEN", A::Fullscreen},
                    {"EDGE FILTER", A::None},
                    {"BACK", A::None}};
        if (page == Page::Network)
            return {{"ADDRESS", A::None},    {"PORT", A::None},    {"JOIN LAN", A::None},
                    {"MISSION", A::None},    {"PLAYERS", A::None}, {"REVIVE", A::None},
                    {"HOST CO-OP", A::None}, {"BACK", A::None}};
        if (online)
            return {{"RESUME", A::Resume},
                    {"FULLSCREEN", A::Fullscreen},
                    {"SOUND", A::Sound},
                    {"DISCONNECT", A::Quit}};
        if (custom)
            return {{"RESUME", A::Resume},
                    {"RESTART", A::Restart},
                    {"FULLSCREEN", A::Fullscreen},
                    {"SOUND", A::Sound},
                    {"EXIT TEST", A::Quit}};
        return {{"RESUME", A::Resume},   {"SAVE GAME", A::Save},        {"LOAD LATEST", A::Load},
                {"RESTART", A::Restart}, {"FULLSCREEN", A::Fullscreen}, {"MAIN MENU", A::None},
                {"SOUND", A::Sound},     {"EXIT GAME", A::Quit}};
    }
    static constexpr int rows = 9, left = 55, top = 210, wide = 410, step = 46;
    int count() const { return page == Page::Missions ? int(codes.size()) : int(choices().size()); }
    void reveal() {
        first = std::max(0, std::min(first, focus));
        if (focus >= first + rows)
            first = focus - rows + 1;
    }

  public:
    static constexpr int width = 1024, height = 768;
    int focus = 0;
    bool edgeFilter = true;
    std::string notice;
    FrontMenu(const std::filesystem::path &dir, const std::vector<std::string> &names, bool lan,
              bool test)
        : codes(names), root(dir), details(names.size()), label(dir, "arial22.fnt", 1),
          heading(dir, "impac28b.fnt", 2), titleFace(dir, "impact50.fnt", 3), online(lan), custom(test) {
        const auto archive =
            dir / (std::filesystem::exists(dir / "EXP1.PFF") ? "EXP1.PFF" : "localres.pff");
        Hud::Image art(member(archive, "bhd_main.tga"), 800, 600);
        background.resize(width * height);
        Hud::Frame{background.data(), width, height, 1.28}.sprite(art, 0, 0);
        if (codes.empty())
            throw std::runtime_error("No missions available");
    }
    bool open() const { return page != Page::Closed; }
    bool titleMusic() const {
        return open() && page != Page::Pause && !(page == Page::Sound && previous == Page::Pause);
    }
    bool picker() const { return page == Page::Missions; }
    void show(Page next) {
        if (next == Page::Sound)
            previous = page;
        if (next == Page::Missions)
            campaign = offset = 0;
        if (playerName.empty())
            playerName = "Player";
        replaceField = true;
        highlighted = false;
        page = next;
        first = focus = 0;
        notice.clear();
    }
    void move(int n) {
        replaceField = highlighted = true;
        focus = std::clamp(focus + n, 0, count() - 1);
        notice.clear();
        if (picker())
            revealMission();
        else
            reveal();
    }
    void horizontal(int delta) {
        if (picker())
            cycleCampaign(delta);
        else if (page == Page::Sound)
            adjustSound(delta);
        else if (page == Page::Network)
            networkValue(delta);
    }
    Action back() {
        if (page == Page::Sound) {
            show(previous);
            return Action::None;
        }
        if (picker() || page == Page::Network || page == Page::Profile || page == Page::Options) {
            show(Page::Main);
            return Action::None;
        }
        if (page == Page::Pause)
            return Action::Resume;
        highlighted = true;
        focus = count() - 1;
        return Action::None;
    }
    Action activate() {
        if (page == Page::Options && focus == 2) {
            edgeFilter = !edgeFilter;
            return Action::None;
        }
        if (picker())
            return Action::Start;
        if (page == Page::Sound) {
            if (focus == 8)
                return back();
            adjustSound(1);
            return Action::None;
        }
        if (page == Page::Main && focus != 4) {
            constexpr Page pages[] = {Page::Missions, Page::Network, Page::Profile, Page::Options};
            show(pages[focus]);
            return Action::None;
        }
        if (page == Page::Network) {
            if (focus == 7)
                return back();
            if (focus == 2 || focus == 6)
                return connect(focus == 6);
            if (focus < 2)
                move(1);
            else
                networkValue(1);
            return Action::None;
        }
        if (page == Page::Profile && focus == 0) {
            move(1);
            return Action::None;
        }
        auto action = choices().at(focus).action;
        if (action == Action::Sound) {
            show(Page::Sound);
            return Action::None;
        }
        if (action == Action::None)
            show(page == Page::Main ? Page::Missions : Page::Main);
        return action;
    }
    Action pointer(int x, int y, int w, int h, bool click) {
        if (w <= 0 || h <= 0)
            return Action::None;
        double scale = std::min(w / double(width), h / double(height));
        x = int((x - (w - width * scale) * .5) / scale);
        y = int((y - (h - height * scale) * .5) / scale);
        if (picker())
            return missionHit(x, y, click);
        if (page == Page::Main) {
            if (x < 51 || x >= 312 || y < 153 || y >= 473)
                return Action::None;
            int i = (y - 153) / 64;
            constexpr int spans[] = {250, 229, 208, 150, 176};
            if (x >= 51 + spans[i] || (y - 153) % 64 > 51)
                return Action::None;
            highlighted = true;
            focus = i;
            return click ? activate() : Action::None;
        }
        if (x < left || x >= left + wide)
            return Action::None;
        if (y < top || y >= top + rows * step)
            return Action::None;
        int index = first + (y - top) / step;
        if (index >= count())
            return Action::None;
        if (index != focus || click)
            replaceField = true;
        focus = index;
        if (field())
            return Action::None;
        if (click && page == Page::Sound && focus != 8) {
            adjustSound(x < left + wide / 2 ? -1 : 1);
            return Action::None;
        }
        return click ? activate() : Action::None;
    }
    void draw(std::vector<uint32_t> &pixels) {
        if (picker()) {
            drawMissions(pixels);
            return;
        }
        pixels = background;
        Hud::Frame f{pixels.data(), width, height, 1};
        if (page == Page::Main) {
            drawTitle(f);
            return;
        }
        auto panel = [&](int x, int y, int w, int h, uint32_t color) {
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i) {
                    bool edge = !i || !j || i == w - 1 || j == h - 1;
                    f.blend(x + i, y + j, edge ? 0xb09555 : color, edge ? 238 : 219);
                }
        };
        int cx = left + wide / 2;
        auto items = choices();
        const auto title = page == Page::Sound     ? "SOUND OPTIONS"
                           : page == Page::Profile ? "PLAYER INFO"
                           : page == Page::Options ? "OPTIONS"
                           : page == Page::Network ? "MULTIPLAYER"
                           : online                ? "ONLINE GAME"
                                                   : "PAUSED";
        panel(left, top - 52, wide, 47, 0x18170b);
        heading.label(f, cx, top - 48, title, 0xf4ca72);
        for (int i = 0; i < rows && i + first < count(); ++i) {
            int k = i + first, y = top + i * step;
            panel(left, y, wide, 42, k == focus ? 0x893c12 : 0x241f0e);
            std::string text = items[k].name;
            if (page == Page::Sound && k != 8)
                text += "     " + soundValue(k);
            auto value = extraValue(k);
            if (!value.empty())
                text += "    " + value;
            label.label(f, cx, y + 7, text, k == focus ? 0xffcd73 : 0xf5f0d9);
        }
        if (page == Page::Sound)
            label.label(f, cx, top + 9 * step, "Left and Right to adjust", 0xffe0a3);
        if (!notice.empty()) {
            panel(35, 674, 950, 43, 0x151508);
            label.label(f, 510, 681, notice.substr(0, 60), 0xfad47c);
        }
    }
};
} // namespace bhd
