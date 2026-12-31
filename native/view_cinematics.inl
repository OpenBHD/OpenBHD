// Included in Viewer. Camera tracks are local to a loose mission.
std::optional<cine::Film> film;
cine::Playback playback;
cine::Pose shot{};
Voice narration{gunfire, audio::Bus::Narration};

void playEntry(const cine::Entry &entry) {
    playback.subtitle = entry.subtitle;
    if (!entry.voice.empty())
        narration.play(film->sounds.at(entry.voice));
}

void startFilm(bool victory) {
    if (!film)
        return;
    narration.stop();
    if (!victory) {
        playback = {};
        for (auto &cue : film->cues) {
            cue.fired = false;
            cue.due = -1;
        }
    }
    playback.start(*film, victory, [&](const auto &entry) { playEntry(entry); });
    if (playback.active) {
        dialogue.pause(true);
        shot = (victory ? film->outro : film->intro).front().pose;
    }
}

void finishFilm() {
    narration.stop();
    playback.active = false;
    playback.subtitle.clear();
    dialogue.pause(false);
    captureMouse();
    last = Clock::now();
    refresh(true);
}

void filmCamera(int w, int h) {
    Player camera(map.start);
    camera.x = shot.x;
    camera.y = shot.y;
    camera.carrier = -1;
    camera.z = shot.z - camera.eyeHeight();
    camera.heading = shot.yaw;
    scene.draw(*terrain, camera, shot.pitch, 1., w, h, pixels.data(), 0., true, nullptr, nullptr, true, meshes());
}

void filmText(HDC dc) {
    auto panel = [&](RECT rect) {
        fill(dc, rect, 0);
#ifdef BHD_VULKAN
        gpu.blackPanel(rect, width, height);
#endif
    };
    int band = std::max(30, height / 12);
    if (playback.active) {
        panel({0, 0, width, band});
        panel({0, height - band, width, height});
        if (!lan) label(dc, width - 150, (band - 24) / 2, 130, "Space to skip", paper, DT_RIGHT);
    }
    if (playback.subtitle.empty())
        return;
    wchar_t text[241] = {};
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, playback.subtitle.c_str(), -1, text, 241);
    auto previous = SelectObject(dc, bold);
    const UINT flags = DT_CENTER | DT_WORDBREAK | DT_NOPREFIX;
    int bottom = playback.active ? height - 8 : height - band * 2;
    const int maxWidth = playback.active ? width * 3 / 4 : width / 2;
    RECT box{0, 0, maxWidth, bottom};
    DrawTextW(dc, text, -1, &box, flags | DT_CALCRECT);
    const int left = (width - box.right) / 2;
    box = {left, bottom - box.bottom, left + box.right, bottom};
    panel({box.left - 6, box.top - 4, box.right + 6, box.bottom + 4});
    SetTextColor(dc, RGB(252, 248, 225));
    DrawTextW(dc, text, -1, &box, flags);
    SelectObject(dc, previous);
}
