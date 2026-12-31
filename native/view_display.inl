    DisplayOptions options;
    bool settings = false, resizing = false, absoluteMouse = false, switching = false;
    int settingRow = 0;
    WINDOWPLACEMENT previousPlacement{};
    std::wstring config;
    bool hasFocus() const {
        return !front.open() && !settings && !resizing && !switching && GetForegroundWindow() == window &&
               GetFocus() == window && !IsIconic(window);
    }
    void loadOptions() {
        wchar_t folder[32768];
        DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, 32768);
        if (!length || length >= 32768 || !std::filesystem::path(folder).is_absolute())
            return;
        config = std::wstring(folder) + L"\\OpenBHD-display.ini";
        auto get = [&](const wchar_t *key, int fallback) {
            return int(GetPrivateProfileIntW(L"Display", key, fallback, config.c_str()));
        };
        options.preset = std::clamp(get(L"Preset", 0), 0, int(options.lines.size()) - 1);
        options.borderless = get(L"Borderless", 0) != 0;
        options.rawInput = get(L"RawInput", 1) != 0;
        options.magnifyNight = get(L"NightMagnification", 1) != 0;
        options.sampleSide = std::clamp(get(L"SampleSide", 1), 1, 4);
        options.sensitivity = std::clamp(get(L"Sensitivity", 100), 10, 300);
    }
    void storeOptions() const {
        if (config.empty()) return;
        auto put = [&](const wchar_t *key, int value) {
            WritePrivateProfileStringW(L"Display", key, std::to_wstring(value).c_str(), config.c_str());
        };
        put(L"Preset", options.preset);
        put(L"Borderless", options.borderless);
        put(L"RawInput", options.rawInput);
        put(L"NightMagnification", options.magnifyNight);
        put(L"SampleSide", options.sampleSide);
        put(L"Sensitivity", options.sensitivity);
    }
    void placeWindow(bool borderless) {
        switching = true;
        releaseMouse();
        if (borderless) {
            if (!previousPlacement.length) {
                previousPlacement.length = sizeof previousPlacement;
                GetWindowPlacement(window, &previousPlacement);
                if (IsZoomed(window)) ShowWindow(window, SW_RESTORE);
            }
            MONITORINFO monitor{};
            monitor.cbSize = sizeof monitor;
            if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                const auto &r = monitor.rcMonitor;
                SetWindowLongPtrW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
                SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                             SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
                options.borderless = true;
            }
        } else if (previousPlacement.length) {
            SetWindowLongPtrW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN);
            SetWindowPlacement(window, &previousPlacement);
            SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE |
                         SWP_NOZORDER | SWP_NOACTIVATE);
            previousPlacement.length = 0;
            options.borderless = false;
        }
        switching = false;
        captureMouse();
        refresh(true);
    }
    void openSettings(bool show) {
        settings = show;
        if (show) {
            releaseMouse();
            if (dragging) ReleaseCapture();
            ShowWindow(picker, SW_HIDE);
            SetFocus(window);
        } else {
            storeOptions();
            ShowWindow(picker, (front.open() || preview) ? SW_HIDE : SW_SHOWNA);
            last = Clock::now();
            captureMouse();
        }
        refresh(true);
    }
    void changeOption(int direction) {
        switch (settingRow) {
        case 0: placeWindow(!options.borderless); break;
        case 1: {
            int n = int(options.lines.size());
            options.preset = (options.preset + direction + n) % n;
            break;
        }
        case 2: options.rawInput = !options.rawInput; absoluteMouse = false; break;
        case 3: options.sensitivity = std::clamp(options.sensitivity + 10 * direction, 10, 300); break;
        case 4: options.magnifyNight = !options.magnifyNight; break;
        case 5: options.sampleSide = 1 + (options.sampleSide + 3 + direction) % 4; break;
        case 6: openSettings(false); return;
        }
        refresh(true);
    }
    void drawOptions(HDC dc) {
        int x = width / 2 - 242, y = height / 2 - 198;
        fill(dc, {x - 2, y - 2, x + 486, y + 398}, edge);
        fill(dc, {x, y, x + 484, y + 396}, panel);
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, bold);
        label(dc, x + 20, y + 12, 430, "DISPLAY AND MOUSE", amber);
        SelectObject(dc, body);
        auto size = options.renderSize(width, height);
        int limit = options.lines[options.preset];
        string preset = !limit ? "Auto" : limit < 0 ? "Native" : to_string(limit) + "p";
        int side = options.sampleSide;
        bool limited = side > 1 && !ssaa::fits(size.w, size.h, side);
        string sampling = side == 1 ? "Off" : to_string(side * side) + "x";
        if (limited) sampling += "   Inactive";
        else if (side > 1) sampling += "   " + to_string(size.w * side) + " x " + to_string(size.h * side);
        string values[] = {options.borderless ? "Borderless" : "Windowed",
                           preset + "   " + to_string(size.w) + " x " + to_string(size.h),
                           !options.rawInput ? "Cursor" : !raw || absoluteMouse ? "Cursor fallback" : "Raw",
                           to_string(options.sensitivity) + "%",
                           options.magnifyNight ? "Classic   1.764x" : "Normal view   1x", sampling, ""};
        const char *names[] = {"Window mode", "Render resolution", "Mouse input", "Sensitivity",
                               "Night vision", "Supersampling", "Return to game"};
        for (int i = 0; i < 7; ++i) {
            int row = y + 48 + 36 * i;
            fill(dc, {x + 16, row, x + 468, row + 34}, i == settingRow ? edge : RGB(44, 48, 37));
            label(dc, x + 26, row + 5, 188, names[i], paper);
            label(dc, x + 224, row + 5, 230, values[i] + " ", paper, DT_RIGHT);
        }
        label(dc, x + 20, y + 311, 444, limited ? "Lower render resolution to stay within 8.29 million samples."
              : side > 1 || settingRow == 5 ? "SSAA increases CPU load. Start with 4x at 720p."
              : "Click or use the arrow keys. Esc closes this panel.", muted);
        label(dc, x + 20, y + 343, 444, lan ? "Online play continues while this panel is open."
              : "F10   Options        F11   Toggle borderless", amber);
    }
    bool optionMessage(UINT msg, WPARAM key, LPARAM value) {
        bool press = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
        if (press && (key == VK_F11 || (key == VK_RETURN && (value & (1L << 29))))) {
            if (!(value & (1L << 30))) {
                placeWindow(!options.borderless);
                storeOptions();
            }
            return true;
        }
        if (press && key == VK_F10) {
            if (!(value & (1L << 30))) openSettings(!settings);
            return true;
        }
        if (!settings) return false;
        if (msg == WM_KEYDOWN) {
            if (key == VK_ESCAPE) openSettings(false);
            else if (key == VK_UP || key == VK_DOWN)
                settingRow = (settingRow + (key == VK_UP ? 6 : 1)) % 7;
            else if (key == VK_RETURN && !(value & (1L << 30))) changeOption(1);
            else if ((key == VK_LEFT || key == VK_RIGHT) && settingRow != 6)
                changeOption(key == VK_LEFT ? -1 : 1);
            refresh();
            return true;
        }
        if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MOUSEMOVE) {
            int x = GET_X_LPARAM(value) - width / 2, y = GET_Y_LPARAM(value) - height / 2 + 150;
            if (x >= -226 && x < 226 && y >= 0 && y < 252) {
                settingRow = y / 36;
                if (msg != WM_MOUSEMOVE) changeOption(msg == WM_RBUTTONDOWN ? -1 : 1);
                refresh();
            }
        }
        return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_COMMAND;
    }
