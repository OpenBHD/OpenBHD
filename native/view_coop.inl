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
        if (lan->arena.finished) {
            releaseMouse();
            return;
        }
        bool focused = hasFocus();
        auto down = [&](int key) { return focused && (GetAsyncKeyState(key) & 0x8000); };
        if (focused && !captured && !watching)
            captureMouse();
        if (focused) cursorLook();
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
        if (watching || finished() || lan->arena.finished) releaseMouse();
        if (focused) {
            gunfire.tick(player, scene.shots());
            speak();
            gunfire.weapon(fired && !watching, rifle.held && !watching);
        }
        refresh(true);
    }

    void teamHud(HDC dc) {
        auto &a = lan->arena;
        string line = (a.enabled() ? (a.mode == 2 ? "TDM    " : "DM    ") : "CO-OP    ") +
                      map.code + "    ";
        if (!lan->tick)
            line += !lan->authority ? "Waiting for host" :
                "Waiting for players    " + to_string(lan->connected) + " of " + to_string(lan->count) +
                "    Port " + to_string(lan->port);
        else if (a.enabled()) {
            if (a.finished) {
                line += !a.winner ? "Draw" :
                    (a.mode == 2 ? "Team " : "P") + to_string(a.winner) + " wins";
                line += "    Esc  Leave";
            } else {
                int seconds = int(std::ceil(a.remaining));
                line += to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") +
                        to_string(seconds % 60) + "    First to " + to_string(a.fragLimit);
                if (a.mode == 2) {
                    int scores[2]{};
                    for (unsigned i = 0; i < lan->count; ++i) scores[i % 2] += a.frags[i];
                    line += "    Team " + to_string(a.team(lan->local)) + "    " +
                            to_string(scores[0]) + " : " + to_string(scores[1]);
                }
                else line += "    Kills " + to_string(a.frags[lan->local]);
                if (watching) line += "    Respawn " + to_string(int(std::ceil(a.respawn[lan->local])));
                else line += "    Tab  Scores";
            }
        }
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
