void showPause() {
    releaseMouse();
    front.show(FrontMenu::Page::Pause);
    ShowWindow(picker, SW_HIDE);
    SetFocus(window);
    refresh(true);
}
void menuAction(FrontMenu::Action action) {
    using A = FrontMenu::Action;
    if (action == A::Quit) {
        DestroyWindow(window);
        return;
    }
    if (action == A::Fullscreen) {
        placeWindow(!options.borderless);
        storeOptions();
    } else if (action == A::Load) {
        try {
            quickLoad(0);
            front.show(FrontMenu::Page::Closed);
        } catch (const std::exception &e) {
            front.notice = e.what();
        }
    } else if (action == A::Save) {
        checkpointKey(true);
        if (!saveMessages.empty())
            front.notice = saveMessages.back();
    } else if (action == A::Start || action == A::Restart || action == A::Resume) {
        const size_t index = action == A::Start ? size_t(front.focus) : current;
        front.show(FrontMenu::Page::Closed);
        if (action != A::Resume) {
            choose(index);
            if (!preview)
                mode(true);
        }
    }
    if (!front.open()) {
        ShowWindow(picker, preview ? SW_HIDE : SW_SHOWNA);
        last = Clock::now();
        captureMouse();
    }
    refresh(true);
}
bool frontMessage(UINT msg, WPARAM key, LPARAM value) {
    if (!front.open() || settings)
        return false;
    if (msg == WM_KEYDOWN) {
        if (key == VK_LEFT || key == VK_RIGHT)
            front.horizontal(key == VK_LEFT ? -1 : 1);
        if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') || key == VK_BACK ||
            key == VK_OEM_PERIOD || key == VK_DECIMAL || (key >= VK_NUMPAD0 && key <= VK_NUMPAD9)) {
            char c = key == VK_OEM_PERIOD || key == VK_DECIMAL ? '.'
                     : key >= VK_NUMPAD0                       ? char('0' + key - VK_NUMPAD0)
                                                               : char(key);
            menuAction(front.key(c));
            return true;
        }
        if (key == VK_UP || key == VK_DOWN)
            front.move(key == VK_UP ? -1 : 1);
        if (key == VK_PRIOR || key == VK_NEXT)
            front.move(key == VK_PRIOR ? -9 : 9);
        if (!(value & (1L << 30))) {
            if (key == VK_F11)
                menuAction(FrontMenu::Action::Fullscreen);
            if (key == VK_ESCAPE)
                menuAction(front.back());
            if (key == VK_SPACE || key == VK_RETURN)
                menuAction(front.activate());
        }
        if (IsWindow(window))
            refresh(true);
        return true;
    }
    if (msg == WM_MOUSEWHEEL) {
        front.move(GET_WHEEL_DELTA_WPARAM(key) > 0 ? -1 : 1);
        refresh(true);
    }
    if (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN) {
        int old = front.focus;
        auto result = front.pointer(GET_X_LPARAM(value), GET_Y_LPARAM(value), width, height,
                                    msg == WM_LBUTTONDOWN);
        if (msg == WM_LBUTTONDOWN || old != front.focus)
            menuAction(result);
    }
    return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_COMMAND;
}
