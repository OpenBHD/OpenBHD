// The title screen is drawn in 800x600 font units on the 1024x768 canvas.
void drawTitle(Hud::Frame f) const {
    const auto items = choices();
    f.scale = 1.28;
    for (int i = 0; i < 5; ++i) {
        const auto tint = focus == i && highlighted ? 0xffbf56u : 0xd5d5d5u;
        double x = 51.2;
        const int y = 154 + 64 * i;
        int j = 0;
        for (unsigned char c : std::string(items[i].name)) {
            auto g = titleFace.glyphs[c];
            if (g.w)
                f.sprite(titleFace.sheet, x, y, 255, tint, g);
            if (j++ == (i == 4 ? 1 : 0))
                for (int u = int(x); u < int(x + g.w * f.scale); ++u)
                    f.blend(u, y + 49, tint, 255);
            x += (g.w - 1) * f.scale;
        }
    }
    f.scale = 1;
    heading.leftLabel(f, 602, 722, "Current Player: " + playerName, 410, 0xd5d5d5);
}
bool highlighted = false;
bool replaceField = true;
std::string address = "127.0.0.1", port = "17480", playerName = "Player";
int hostCode = 0, hostSlots = 2;
bool revive = false;
std::string *field() {
    if (page == Page::Network && focus == 0)
        return &address;
    if (page == Page::Network && focus == 1)
        return &port;
    if (page == Page::Profile && focus == 0)
        return &playerName;
    return nullptr;
}
void networkValue(int delta) {
    if (focus == 3)
        hostCode = (hostCode + delta + int(codes.size())) % int(codes.size());
    if (focus == 4)
        hostSlots = 2 + (hostSlots - 2 + delta + 3) % 3;
    if (focus == 5)
        revive = !revive;
}

public:
SessionRequest *pending = nullptr;
Action key(char c) {
    if (page == Page::Main) {
        const std::string keys = "SMPOX";
        auto at = keys.find(c);
        if (at != std::string::npos) {
            focus = int(at);
            return activate();
        }
    }
    if (auto value = field()) {
        if (c == '\b') {
            if (!value->empty())
                value->pop_back();
            replaceField = false;
        } else if ((c >= '0' && c <= '9') || (c == '.' && value == &address) ||
                   (value == &playerName && c >= 'A' && c <= 'Z')) {
            if (replaceField)
                value->clear();
            replaceField = false;
            if (value->size() < (value == &port ? 5u : 15u))
                value->push_back(c);
        }
    }
    return Action::None;
}

private:
Action connect(bool host) {
    if (!pending)
        return Action::None;
    unsigned number = 0;
    for (auto c : port)
        number = number * 10 + c - '0';
    if (number == 0 || number > 65535 || (!host && address.empty())) {
        notice = "Enter a server address and a port from 1 to 65535";
        return Action::None;
    }
    pending->host = host;
    pending->args.clear();
    if (host)
        pending->args = {codes[hostCode], std::to_string(hostSlots), port};
    else
        pending->args = {address, port};
    if (host && revive)
        pending->args.emplace_back("--revive");
    return Action::Quit;
}
std::string extraValue(int i) const {
    if (page == Page::Options && i == 2)
        return edgeFilter ? "On" : "Off";
    if (page == Page::Profile && i == 0)
        return playerName;
    if (page == Page::Network) {
        if (i == 0)
            return address;
        if (i == 1)
            return port;
        if (i == 3)
            return codes[hostCode];
        if (i == 4)
            return std::to_string(hostSlots);
        if (i == 5)
            return revive ? "On" : "Off";
    }
    return "";
}
