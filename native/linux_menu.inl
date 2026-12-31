using MenuAction = FrontMenu::Action;
auto menuAction = [&](MenuAction action) {
    try {
        if (action == MenuAction::None)
            return;
        if (action == MenuAction::Quit) {
            quit = true;
            return;
        }
        if (action == MenuAction::Fullscreen) {
            SDL_SetWindowFullscreen(window, full = !full);
            return;
        }
        if (action == MenuAction::Start)
            change(front.focus);
        if (action == MenuAction::Restart)
            change(current);
        if (action == MenuAction::Load) {
            auto saved = slots::read(slots::latest(quickSavePath(), codes));
            auto code = checkpoint::mission(saved.payload);
            change(std::find(codes.begin(), codes.end(), code) - codes.begin(), &saved);
        }
        if (action == MenuAction::Save) {
            state->save();
            front.notice = "Game saved";
            return;
        }
        front.show(FrontMenu::Page::Closed);
        capture();
        last = SDL_GetTicksNS();
    } catch (const std::exception &ex) {
        front.notice = ex.what();
    }
};
auto menuEvent = [&](const SDL_Event &e) {
    if (e.type == SDL_EVENT_KEY_DOWN) {
        auto k = e.key.scancode;
        if (e.key.key >= 'a' && e.key.key <= 'z')
            menuAction(front.key(char(e.key.key - 'a' + 'A')));
        if ((e.key.key >= '0' && e.key.key <= '9') || e.key.key == '.' || e.key.key == SDLK_BACKSPACE)
            menuAction(front.key(char(e.key.key)));
        if (k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN)
            front.move(k == SDL_SCANCODE_UP ? -1 : 1);
        if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT)
            front.horizontal(k == SDL_SCANCODE_LEFT ? -1 : 1);
        if (e.key.repeat)
            return;
        if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_SPACE)
            menuAction(front.activate());
        if (k == SDL_SCANCODE_ESCAPE)
            menuAction(front.back());
        if (k == SDL_SCANCODE_PAGEUP || k == SDL_SCANCODE_PAGEDOWN)
            front.move(k == SDL_SCANCODE_PAGEUP ? -9 : 9);
        if (k == SDL_SCANCODE_F11)
            menuAction(MenuAction::Fullscreen);
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL)
        front.move(e.wheel.y > 0 ? -1 : 1);
    else if (e.type == SDL_EVENT_MOUSE_MOTION ||
             (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT)) {
        int w, h;
        SDL_GetWindowSize(window, &w, &h);
        bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        menuAction(front.pointer(int(click ? e.button.x : e.motion.x),
                                 int(click ? e.button.y : e.motion.y), w, h, click));
    }
};
std::vector<uint32_t> menuImage;
auto menuDraw = [&] {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w < 1 || h < 1)
        return;
    const double downscale = std::max({1., w / 5120., h / 2160.});
    w = std::max(1, int(w / downscale));
    h = std::max(1, int(h / downscale));
    pixels.assign(size_t(w) * h, 0);
    front.draw(menuImage);
    int width = std::min(w, h * 4 / 3), height = width * 3 / 4;
    for (int y = 0; y < height; y++) {
        auto row = pixels.data() + size_t(y + (h - height) / 2) * w + (w - width) / 2;
        auto src = menuImage.data() + size_t(y * FrontMenu::height / height) * FrontMenu::width;
        for (int x = 0; x < width; x++)
            row[x] = src[x * FrontMenu::width / width];
    }
    display.beginFrame();
    display.present(pixels.data(), w, h, false);
    if (!lan) {
        // Static menus sleep until input, so drain a pending swap before waiting.
        display.present(pixels.data(), w, h, false);
        display.finishMenu();
    }
};
