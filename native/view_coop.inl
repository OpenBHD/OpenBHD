    bool watching = false, victoryPlayed = false;
    void teamFilm() {
        if (!film) return;
        auto play = [&](const auto &cue) { playEntry(cue); };
        if (lan->introFrame && lan->tick == 1) {
            releaseMouse();
            startFilm(false);
        }
        const auto &events = scene.missionEvents();
        if (!victoryPlayed && events.result == EventRuntime::Result::BlueWin) {
            victoryPlayed = true;
            startFilm(true);
        }
        if (playback.active) {
            shot = playback.advance(*film, lan->frameSeconds, play);
            if (!playback.active || (lan->introFrame && !lan->introRemaining))
                finishFilm();
        } else if (!lan->introFrame && !finished()) {
            playback.mission(*film, lan->frameSeconds,
                             [&](int event) { return events.triggered.at(event); }, play);
        }
    }

    void teamTick(double dt) {
        bool focused = GetFocus() == window && !IsIconic(window);
        auto down = [&](int key) { return focused && (GetAsyncKeyState(key) & 0x8000); };
        if (focused && !captured && !watching)
            captureMouse();
        if (!raw && captured) {
            POINT center{width / 2, height / 2}, pos{};
            ClientToScreen(window, &center);
            GetCursorPos(&pos);
            look(pos.x - center.x, pos.y - center.y);
            SetCursorPos(center.x, center.y);
        }
        coop::Input input{player.heading, pitch, down('W') - down('S'), down('D') - down('A'),
                          down(VK_RIGHT) - down(VK_LEFT), down('E') - down('Q'),
                          focused && rifle.held, focused && rifle.pressed, focused && rifle.sight, down('H') && !watching};
        auto old = lan->connected;
        bool fired = false;
        if (!lan->update(*terrain, dt, input, fired)) {
            if (old != lan->connected) refresh(false);
            return;
        }
        auto slot = lan->camera();
        auto *camera = &lan->players[slot];
        watching = !lan->players[lan->local].player.alive;
        scene.participant(slot);
        auto primary = rifle.profile.primary;
        static_cast<Session &>(*this) = *camera;
        teamFilm();
        if (primary != rifle.profile.primary)
            equipmentAudio();
        if (watching || finished()) releaseMouse();
        if (focused) {
            gunfire.tick(player, scene.shots());
            speak();
            if (fired && !audio.empty() && !watching)
                PlaySoundA(reinterpret_cast<const char *>(audio.data()), nullptr,
                           SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        }
        refresh(true);
    }

    void teamHud(HDC dc) {
        string line = "CO-OP    " + map.code + "    ";
        if (!lan->tick)
            line += !lan->authority ? "Waiting for host" :
                "Waiting for players    " + to_string(lan->connected) + " of " + to_string(lan->count) +
                "    Port " + to_string(lan->port);
        else if (finished())
            line += scene.missionEvents().result == EventRuntime::Result::BlueWin ?
                "Mission complete    Esc  Leave" : "Mission failed    Esc  Leave";
        else {
            if (watching) line += "Spectating P" + to_string(lan->camera() + 1) + "    ";
            for (unsigned i = 0; i < lan->count; ++i) {
                auto &p = lan->players[i].player;
                line += (i == lan->local ? "You" : "P" + to_string(i + 1)) +
                        " " + (p.alive ? to_string(p.health) : "KIA") + "    ";
            }
        }
        if (lan->revive && !finished()) {
            const auto &a = lan->aid[lan->local];
            if (a.target) {
                line += "Hold H to revive P" + to_string(a.target);
                if (a.time > 0)
                    line += "    " + to_string(int(a.time * 100 / coop::Match::hold)) + "%";
            } else if (watching) {
                for (unsigned i = 0; i < lan->count; ++i) {
                    auto &help = lan->aid[i];
                    if (help.target == lan->local + 1 && help.time > 0) {
                        line += "P" + to_string(i + 1) + " reviving you    " +
                                to_string(int(help.time * 100 / coop::Match::hold)) + "%";
                        break;
                    }
                }
            } else
                line += "Revives on";
        }
        SIZE size{};
        GetTextExtentPoint32A(dc, line.c_str(), int(line.size()), &size);
        int left = (width - size.cx) / 2;
        fill(dc, {left - 8, 6, left + size.cx + 8, 14 + size.cy}, panel);
        label(dc, left, 10, size.cx + 4, line, amber);
    }
