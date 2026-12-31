// The installed single-player backdrop contains the list wells and buttons.
std::vector<uint32_t> missionArt;
std::vector<Briefing> details;
int campaign = 0, offset = 0;
static constexpr int visible = 3, instantRows = 7;
int group(int i) const {
    if (codes[i].compare(0, 2, "TS"))
        return 0;
    return codes[i] < "TS06" ? 1 : 2;
}
std::vector<int> missions(int which) const {
    std::vector<int> list;
    for (int i = 0; i < int(codes.size()); ++i)
        if (codes[i] != "BH00" && group(i) == which)
            list.push_back(i);
    return list;
}
void revealMission() {
    if (codes[focus] == "BH00")
        return;
    campaign = group(focus);
    auto list = missions(campaign);
    int pos = int(std::find(list.begin(), list.end(), focus) - list.begin());
    offset = std::clamp(offset, std::max(0, pos - visible + 1), pos);
}
void cycleCampaign(int dir) {
    for (int n = 1; n <= 3; ++n) {
        int next = (campaign + dir * n + 3) % 3;
        auto list = missions(next);
        if (!list.empty()) {
            campaign = next;
            offset = 0;
            focus = list.front();
            return;
        }
    }
}
Action missionHit(int x, int y, bool click) {
    if (!click)
        return Action::None;
    if (y >= 719 && y < 759) {
        if (x >= 16 && x < 149)
            return back();
        if (x >= 874 && x < 1008)
            return Action::Start;
    }
    if (x < 36 || x >= 394)
        return Action::None;
    if (y >= 152 && y < 197)
        cycleCampaign(x < 215 ? -1 : 1);
    if (y >= 230 && y < 356) {
        auto list = missions(campaign);
        int i = offset + (y - 230) / 42;
        if (i < int(list.size()))
            focus = list[i];
    }
    if (y >= 390 && y < 679) {
        if (x >= 366)
            move(y < 535 ? -instantRows : instantRows);
        else {
            int i = instantFirst() + (y - 390) / 41;
            if (i < count()) {
                focus = i;
                revealMission();
            }
        }
    }
    return Action::None;
}
int instantFirst() const { return std::clamp(focus - 3, 0, std::max(0, count() - instantRows)); }
const Briefing &detail(int i) {
    auto &entry = details[i];
    if (entry.title.empty()) {
        try {
            entry = loadBriefing(root, load(root, codes[i]));
        } catch (const std::exception &e) {
            entry.briefing = e.what();
        }
        if (entry.title.empty())
            entry.title = codes[i];
    }
    return entry;
}
void drawMissions(std::vector<uint32_t> &pixels) {
    if (missionArt.empty()) {
        const auto archive =
            root / (std::filesystem::exists(root / "EXP1.PFF") ? "EXP1.PFF" : "localres.pff");
        Hud::Image art(member(archive, "bhd_sply.tga"), 800, 600);
        missionArt.resize(width * height);
        Hud::Frame{missionArt.data(), width, height, 1.28}.sprite(art, 0, 0);
    }
    pixels = missionArt;
    Hud::Frame f{pixels.data(), width, height, 1};
    auto line = [&](int x, int y, const std::string &s, int span = 330, uint32_t color = 0xfff7dc) {
        label.leftLabel(f, x, y, s, span, color);
    };
    line(46, 121, "CAMPAIGN");
    const char *names[] = {"Black Hawk Down", "Team Sabre: Colombia", "Team Sabre: Iran"};
    line(46, 159, "<");
    line(70, 159, names[campaign], 291);
    line(367, 159, ">");
    line(46, 199, "CAMPAIGN MISSION");
    line(46, 358, "INSTANT ACTION");
    auto item = [&](int i, int y, int span) {
        bool active = i == focus;
        for (int x = 38; x < span; ++x) {
            f.blend(x, y + 39, 0xd49742, 182);
            if (active)
                for (int j = 1; j < 39; ++j)
                    f.blend(x, y + j, 0xc44909, 191);
        }
        line(47, y + 5, detail(i).title, span - 53, active ? 0xffde82 : 0xfff7dc);
    };
    auto list = missions(campaign);
    for (int i = 0; i < visible && offset + i < int(list.size()); ++i)
        item(list[offset + i], 230 + i * 42, 393);
    int start = instantFirst();
    for (int i = 0; i < instantRows && start + i < count(); ++i)
        item(start + i, 390 + i * 41, 366);
    for (int y = 391; y < 677; ++y)
        for (int x = 368; x < 390; ++x) {
            int thumb = std::min(286, 286 * instantRows / count());
            f.blend(x, y, 0xbb3900,
                    (y - 391 - 286 * start / count() >= 0 && y - 391 - 286 * start / count() < thumb)
                        ? 248
                        : 100);
        }
    label.label(f, 693, 127, "MISSION BRIEFING", 0xfff7dc);
    const auto &selected = detail(focus);
    line(414, 168, selected.title, 558, 0xffd179);
    std::istringstream words(selected.briefing.empty() ? selected.opening : selected.briefing);
    std::string word, buffer;
    int y = 210;
    while (words >> word && y < 644) {
        auto next = buffer.empty() ? word : buffer + " " + word;
        if (label.measure(next) > 555 && !buffer.empty()) {
            line(414, y, buffer, 555);
            y += 31;
            buffer = word;
        } else
            buffer = std::move(next);
    }
    if (y < 644 && !buffer.empty())
        line(414, y, buffer, 555);
    heading.label(f, 82, 718, "BACK", 0xffffff);
    heading.label(f, 942, 718, "OK", 0xffffff);
}
