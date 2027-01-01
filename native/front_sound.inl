Page previous = Page::Main;
void adjustSound(int delta) {
    auto &s = audio::settings();
    if (focus == 0)
        s.mode = (s.mode + delta + 6) % 6;
    else if (focus <= 5) {
        int *values[] = {&s.master, &s.effects, &s.voice, &s.ambience, &s.reverb};
        auto &value = *values[focus - 1];
        value = std::clamp(value + delta * 5, 0, 100);
    } else if (focus == 6)
        s.night = !s.night;
    else if (focus == 7)
        s.music = std::clamp(s.music + delta * 5, 0, 100);
}
std::string soundValue(int focus) const {
    const auto &s = audio::settings();
    const int values[] = {s.master, s.effects, s.voice, s.ambience, s.reverb};
    if (focus == 0)
        return audio::modeNames[s.mode];
    if (focus <= 5)
        return std::to_string(values[focus - 1]) + "%";
    if (focus == 7)
        return std::to_string(s.music) + "%";
    return focus == 6 ? (s.night ? "On" : "Off") : "";
}
