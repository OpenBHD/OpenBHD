    checkpoint::Journal history;
    int usedSaves = 0;
    std::optional<SaveMenu> saves;
    std::vector<uint32_t> saveScreen;
    std::vector<string> saveMessages;
    void notifySave(const string &message) {
        if (saveMessages.size() == 3)
            saveMessages.erase(saveMessages.begin());
        saveMessages.push_back(message);
    }
    Clock::time_point saveUntil{};
    bool command(Action action, double dt = 0, int f = 0, int s = 0, int turn = 0, int lean = 0) {
        if (lan) {
            if (action == Action::Release) rifle.release();
            lan->actions |= 1u << int(action);
            return true;
        }
        auto c = input(action, dt, f, s, turn, lean);
        if (!test)
            history.record(c);
        auto before = rifle.profile.primary;
        bool result = apply(*terrain, c);
        if (before != rifle.profile.primary)
            equipmentAudio();
        return result;
    }
    void quickLoad(int number) {
        auto path = quickSavePath();
        auto slot = slots::read(number ? slots::file(path.parent_path(), map.code, number)
                                       : slots::latest(path, codes));
        const auto &payload = slot.payload;
        auto code = checkpoint::mission(payload);
        auto it = std::find(codes.begin(), codes.end(), code);
        if (it == codes.end())
            throw std::runtime_error("Saved mission is not installed");
        Mission next = load(root, code);
        if (slot.number > next.saveLimit)
            throw std::runtime_error("The save slot exceeds this mission's limit");
        auto details = loadBriefing(root, next);
        next.title = details.title;
        auto groundData = loadTerrain(root, next);
        checkpoint::Journal restored;
        auto session = checkpoint::restore(payload, restored, root, next, groundData, enhanced);

        // Keep the current game intact until reconstruction and state checks succeed.
        releaseMouse();
        dialogue.stop();
        current = size_t(it - codes.begin());
        map = std::move(next);
        info = std::move(details);
        terrain = std::move(groundData);
        resetMeshes();
        static_cast<Session &>(*this) = std::move(session);
        history = std::move(restored);
        usedSaves = slot.number;
        saves.reset();
        equipmentAudio();
        debrief.reset();
        endAge = 0;
        briefing = false;
        loaded = preview = true;
        ShowWindow(picker, SW_HIDE);
        SendMessageA(picker, CB_SETCURSEL, current, 0);
        SetFocus(window);
        captureMouse();
        focus();
    }
    void checkpointKey(bool save, int number = 0) {
        try {
            if (save) {
                if (!preview || finished())
                    return;
                if (usedSaves >= map.saveLimit) {
                    notifySave("You have used up all of the available save games.");
                    notifySave("Unable to save game");
                } else {
                    std::vector<uint32_t> image(320 * 240);
                    scene.draw(*terrain, player, rifle.angle(pitch), rifle.zoom(), 320, 240, image.data(),
                               rifle.reload / Rifle::reloadTime);
                    auto payload = checkpoint::save(*this, history, map, root);
                    usedSaves = slots::write(quickSavePath().parent_path(), payload, usedSaves,
                                             map.saveLimit, image, 320, 240);
                    notifySave("The game has been saved.  (Saves left: " + to_string(map.saveLimit - usedSaves) + ")");
                }
            } else {
                quickLoad(number);
                saveMessages = {"Game loaded"};
            }
            saveUntil = Clock::now() + std::chrono::seconds(6);
            refresh(true);
        } catch (const std::exception &e) {
            releaseMouse();
            MessageBoxA(window, e.what(), save ? "Cannot save game" : "Cannot load game", MB_ICONWARNING);
        }
        last = Clock::now();
    }
    void toggleSaves() {
        if (saves) {
            saves.reset();
            ShowWindow(picker, preview ? SW_HIDE : SW_SHOWNA);
            SetFocus(window);
            captureMouse();
        } else {
            try {
                saves.emplace(root, quickSavePath().parent_path(), map);
            } catch (const std::exception &e) {
                MessageBoxA(window, e.what(), "Cannot open saved missions", MB_ICONWARNING);
                return;
            }
            releaseMouse();
            ShowWindow(picker, SW_HIDE);
            SetFocus(window);
        }
        last = Clock::now();
        refresh(true);
    }
    RECT saveBounds() const {
        int w = std::min(width, height * 4 / 3), h = w * 3 / 4;
        int x = (width - w) / 2, y = (height - h) / 2;
        return {x, y, x + w, y + h};
    }
    void saveClick(int x, int y) {
        auto r = saveBounds();
        if (!PtInRect(&r, POINT{x, y}))
            return;
        auto hit = saves->hit((x - r.left) * SaveMenu::width / (r.right - r.left),
                              (y - r.top) * SaveMenu::height / (r.bottom - r.top));
        if (hit == -2)
            toggleSaves();
        else if (hit == -3 && saves->selected >= 0)
            checkpointKey(false, saves->selected + 1);
        else if (saves->select(hit))
            refresh(true);
    }
    void saveKey(WPARAM key) {
        if (key == VK_ESCAPE || key == VK_F8) {
            toggleSaves();
            return;
        }
        if (key == VK_RETURN && saves->selected >= 0) {
            checkpointKey(false, saves->selected + 1);
            return;
        }
        if (key >= '1' && key <= '9')
            saves->select(int(key - '1'));
        if (key == VK_LEFT || key == VK_RIGHT)
            saves->move(key == VK_LEFT ? -1 : 1);
        if (key == VK_UP || key == VK_DOWN)
            saves->move(key == VK_UP ? -3 : 3);
        refresh(true);
    }
    void drawSaves(HDC dc) {
        if (dirty) {
            if (front.open()) front.draw(saveScreen);
            else saves->draw(saveScreen, map.title);
            dirty = false;
        }
        auto r = saveBounds();
        fill(dc, {0, 0, width, height}, RGB(0, 0, 0));
        BITMAPINFO bmp{};
        bmp.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmp.bmiHeader.biWidth = SaveMenu::width;
        bmp.bmiHeader.biHeight = -SaveMenu::height;
        bmp.bmiHeader.biPlanes = 1;
        bmp.bmiHeader.biBitCount = 32;
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchDIBits(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0,
                      SaveMenu::width, SaveMenu::height, saveScreen.data(), &bmp, DIB_RGB_COLORS, SRCCOPY);
    }
