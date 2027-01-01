#include "front_menu.hpp"
#include "briefing.hpp"
#include "debrief.hpp"
#include "coop.hpp"
#include "hud.hpp"
#include "linux_display.hpp"
#include "crash.hpp"
#include "save_slots.hpp"
#include <climits>

namespace bhd {
namespace {
using namespace desktop;
namespace fs = std::filesystem;

Action binding(SDL_Scancode key) {
    switch (key) {
    case SDL_SCANCODE_N:
        return Action::Night;
    case SDL_SCANCODE_Z:
        return Action::Prone;
    case SDL_SCANCODE_X:
        return Action::Crouch;
    case SDL_SCANCODE_C:
        return Action::Stand;
    case SDL_SCANCODE_SPACE:
        return Action::Jump;
    case SDL_SCANCODE_E:
        return Action::Board;
    case SDL_SCANCODE_G:
        return Action::Mount;
    case SDL_SCANCODE_R:
        return Action::Reload;
    case SDL_SCANCODE_3:
        return Action::Primary;
    case SDL_SCANCODE_7:
        return Action::Charge;
    case SDL_SCANCODE_8:
        return Action::Detonator;
    default:
        return Action::View;
    }
}

struct Game {
    fs::path root;
    Mission map;
    Terrain ground;
    Session game;
    checkpoint::Journal history;
    int saves = 0;
    std::optional<Debrief> failure;
    double endAge = 0;
    bool results() const { return failure && endAge >= failure->reveal(); }
    void advanceEnd(double dt) {
        // Death rules may trigger speech several ticks after the fatal hit.
        game.scene.move(game.player, ground, dt, 0, 0, 0);
        if (!endAge && game.scene.missionEvents().result != EventRuntime::Result::BlueWin) {
            try {
                failure.emplace(root, false, !game.player.alive);
            } catch (const std::exception &e) {
                std::cerr << "Cannot load failure screen: " << e.what() << '\n';
            }
        }
        endAge += dt;
    }
    std::optional<Hud> hud;
    std::vector<uint32_t> scenePixels;
    std::string equipped;
    void equipment() {
        equipped = game.rifle.profile.primary;
        hud.emplace(root / "localres.pff", game.rifle.profile);
    }
    void start(const fs::path &dir, const std::string &code, bool enhanced, const Playtest *test,
               coop::Match *lan, const slots::Slot *slot = nullptr) {
        root = dir;
        map = lan ? lan->map : test ? test->load() : load(root, code);
        ground = loadTerrain(root, map);
        if (lan) {
            lan->begin(root, ground);
            game = lan->players[lan->local];
        } else if (slot) {
            if (slot->number > map.saveLimit)
                throw std::runtime_error("Invalid save number");
            game = checkpoint::restore(slot->payload, history, root, map, ground, enhanced);
            saves = slot->number;
        } else {
            game.begin(root, map, ground, enhanced);
        }
        equipment();
    }
    void save() {
        if (saves >= map.saveLimit)
            throw std::runtime_error("No saves remaining");
        auto payload = checkpoint::save(game, history, map, root);
        std::vector<uint32_t> thumb(320 * 240);
        game.scene.draw(ground, game.player, game.rifle.angle(game.pitch), game.rifle.zoom(), 320, 240,
                        thumb.data(), game.rifle.reload / Rifle::reloadTime);
        saves =
            slots::write(quickSavePath().parent_path(), payload, saves, map.saveLimit, thumb, 320, 240);
    }
    void render(uint32_t *pixels, int w, int h, bool mapView, bool filter, Display &display) {
        auto meshes = display.meshes();
        auto &s = game.scene;
        auto &p = game.player;
        auto &gun = game.rifle;
        if (mapView) {
            const double scale = 800. / std::min(w, h);
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i)
                    pixels[size_t(j) * w + i] =
                        ground.color(p.x + (i - w / 2) * scale, p.y - (j - h / 2) * scale);
            auto mark = [&](double x, double y, uint32_t c) {
                int u = int((x - p.x) / scale + w / 2), v = int((p.y - y) / scale + h / 2);
                for (int j = std::max(0, v - 4); j < std::min(h, v + 5); ++j)
                    for (int i = std::max(0, u - 4); i < std::min(w, u + 5); ++i)
                        pixels[size_t(j) * w + i] = c;
            };
            if (auto target = s.waypoint())
                mark(target->x, target->y, 0xffdd44);
            mark(p.x, p.y, 0x38fc61);
            hud->caption(pixels, w, h, 1, map.title + "    F  Resume    PgUp or PgDn  Mission");
            return;
        }
        s.draw(ground, p, gun.angle(game.pitch), gun.zoom(), w, h, pixels,
               gun.reload / Rifle::reloadTime, false, nullptr, nullptr, true, meshes);
        Hud::Overlay overlay(display.resident() ? pixels : nullptr);
        if (display.resident())
            std::fill_n(pixels, size_t(w) * h, 0);
        else if (filter)
            scenePixels.assign(pixels, pixels + size_t(w) * h);
        hud->draw(
            pixels, w, h, map, p, ground, gun, s.status, &s.positions(), s.waypoint(), s.world(),
            s.gunPrompt(p, gun.angle(game.pitch)), s.friendlyInSight(ground, p, gun.angle(game.pitch)),
            s.slot() == Scene::Slot::Primary ? -1 : s.charges(), s.slot() == Scene::Slot::Detonator);
    }
};

std::string teamStatus(const coop::Match &lan) {
    using std::to_string;
    if (!lan.tick)
        return "Waiting for players    " + to_string(lan.connected) + " of " + to_string(lan.count);
    const auto &a = lan.arena;
    if (a.finished)
        return !a.winner ? "Draw" : (a.mode == 2 ? "Team " : "Player ") + to_string(a.winner) + " wins";
    std::string line = a.enabled() ? (a.mode == 2 ? "TDM" : "DM") : "Co-op";
    if (a.enabled()) {
        line += "  " + to_string(int(a.remaining)) + "s";
        if (a.mode == 2) {
            int scores[2]{};
            for (unsigned i = 0; i < lan.count; ++i) scores[i % 2] += a.frags[i];
            line += "    Team " + to_string(a.team(lan.local)) + "    " +
                    to_string(scores[0]) + " : " + to_string(scores[1]);
        }
        return line + "    Kills " + to_string(a.frags[lan.local]) + "    Tab  Scores";
    }
    for (unsigned i = 0; i < lan.count; ++i) {
        line += (i == lan.local ? "    You " : "    P" + to_string(i + 1) + " ");
        line += a.enabled() ? to_string(a.frags[i]) : to_string(lan.players[i].player.health);
    }
    if (lan.camera() != lan.local)
        line += "   Spectating P" + to_string(lan.camera() + 1);
    if (lan.aid[lan.local].target)
        line += "   Hold H to revive";
    return line;
}
} // namespace

int view(const fs::path &root, const std::vector<std::string> &codes, size_t initial, bool enhanced,
         const Playtest *test, coop::Match *lan, bool startMenu, SessionRequest *request) {
    Runtime runtime;
    Display display;
    Audio audio(root);
    auto *window = display.window();
    if (crash::pending()) {
        const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Later"},
            {0, 1, "Discard"}, {0, 2, "Send report"}};
        auto message = crash::preview() +
            "\n\nSend only this summary to Sentry? The service sees your network IP.";
        const SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING, window, "OpenBHD crash report",
                                     message.c_str(), 3, buttons, nullptr};
        int choice = 0;
        if (SDL_ShowMessageBox(&box, &choice)) {
            if (choice == 1) crash::discard();
            if (choice == 2 && !crash::send())
                SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenBHD",
                                         "Report not sent. Kept locally.", window);
        }
    }
    auto state = std::make_unique<Game>();
    size_t current = initial;
    std::vector<uint32_t> pixels;
    std::string notice;
    Uint64 expires = 0, last = 0;
    bool full = option("BHD_FULLSCREEN"), mapView = false, held = false, pressed = false, sight = false;
    FrontMenu front(root, codes, lan != nullptr, test != nullptr);
    bool quit = false;
    auto capture = [&] {
        SDL_SetWindowRelativeMouseMode(window, !front.open() && !mapView && SDL_GetKeyboardFocus() == window);
    };
    auto change = [&](size_t index, const slots::Slot *slot = nullptr) {
        auto next = std::make_unique<Game>();
        next->start(root, codes.at(index), enhanced, test, lan, slot);
        state = std::move(next);
        audio.reset();
        audio.equip(root, state->game.rifle.profile);
        // Session::begin emits time-zero dialogue before the first live tick clears it.
        if (!slot && !lan) {
            audio.sync(SDL_GetKeyboardFocus() != window);
            const auto &s = state->game;
            audio.speak(s.player, s.scene.positions(), s.scene.voices());
        }
        display.resetMeshes();
        current = index;
        mapView = held = pressed = sight = false;
        SDL_SetWindowTitle(window, ("OpenBHD   " + state->map.code + "   " + state->map.title).c_str());
        capture();
        last = SDL_GetTicksNS();
    };
    front.pending = request;
    front.edgeFilter = enhanced;
    if (startMenu) {
        front.show(FrontMenu::Page::Main);
        if (request && !request->error.empty()) {
            front.show(FrontMenu::Page::Network);
            front.notice = std::exchange(request->error, std::string{});
        }
    }
    else change(initial);
    auto command = [&](Action action) {
        if (!lan && state->game.ended())
            return;
        if (lan)
            lan->actions |= 1u << unsigned(action);
        else {
            auto c = state->game.input(action);
            if (!test)
                state->history.record(c);
            state->game.apply(state->ground, c);
        }
    };
#include "linux_menu.inl"
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return 0;
            if (e.type == SDL_EVENT_WINDOW_FOCUS_GAINED)
                capture();
            if (front.open()) {
                menuEvent(e);
                if (quit) return 0;
                continue;
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                held = pressed = sight = false;
                command(Action::Release);
                capture();
            }
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                auto k = e.key.scancode;
                if (k == SDL_SCANCODE_ESCAPE) {
                    held = pressed = sight = false;
                    command(Action::Release);
                    front.show(FrontMenu::Page::Pause);
                    capture();
                    continue;
                }
                if (k == SDL_SCANCODE_F11)
                    SDL_SetWindowFullscreen(window, full = !full);
                if (!lan && state->results()) {
                    if (k == SDL_SCANCODE_R) {
                        change(current);
                        continue;
                    }
                    if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) {
                        if (test) return 0;
                        front.show(FrontMenu::Page::Missions);
                        front.focus = current;
                        capture();
                        continue;
                    }
                }
                if (!lan && !state->game.ended() && k == SDL_SCANCODE_F) {
                    mapView = !mapView;
                    held = pressed = sight = false;
                    command(Action::Release);
                    capture();
                }
                if (!lan && k == SDL_SCANCODE_F6)
                    change(current);
                if (!lan && !test) {
                    if (k == SDL_SCANCODE_PAGEDOWN)
                        change((current + 1) % codes.size());
                    if (k == SDL_SCANCODE_PAGEUP)
                        change((current + codes.size() - 1) % codes.size());
                    if (k == SDL_SCANCODE_F5 || k == SDL_SCANCODE_F9) {
                        try {
                            if (k == SDL_SCANCODE_F5) {
                                state->save();
                                notice = "Game saved";
                            } else {
                                auto saved = slots::read(slots::latest(quickSavePath(), codes));
                                auto code = checkpoint::mission(saved.payload);
                                change(std::find(codes.begin(), codes.end(), code) - codes.begin(),
                                       &saved);
                                notice = "Game loaded";
                            }
                        } catch (const std::exception &ex) {
                            notice = ex.what();
                        }
                        std::cout << notice << std::endl;
                        expires = SDL_GetTicks() + 4000;
                        last = SDL_GetTicksNS();
                    }
                }
                auto a = binding(k);
                if (!mapView && a != Action::View)
                    command(a);
            }
            if (mapView || (!lan && state->game.ended()) || SDL_GetKeyboardFocus() != window)
                continue;
            auto &s = state->game;
            if (e.type == SDL_EVENT_MOUSE_MOTION && SDL_GetWindowRelativeMouseMode(window)) {
                double speed = .115 / s.rifle.zoom();
                s.player.heading = std::fmod(360 + s.player.heading + speed * e.motion.xrel, 360.);
                s.pitch = std::clamp(s.pitch - speed * e.motion.yrel, -45., 45.);
            }
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                if (e.button.button == SDL_BUTTON_RIGHT)
                    sight = down;
                if (e.button.button == SDL_BUTTON_LEFT) {
                    if (down && s.scene.slot() != Scene::Slot::Primary)
                        command(Action::Use);
                    else {
                        held = down;
                        pressed |= down;
                    }
                }
            }
        }
        audio.frame(root, test ? std::string_view{} : audio::missionCue(state->game, state->map.code),
                    front.titleMusic(), (front.open() && !front.titleMusic()) || mapView ||
                                            SDL_GetKeyboardFocus() != window);
        if (front.open() && !lan) {
            menuDraw();
            if (!SDL_WaitEvent(nullptr)) throw std::runtime_error(SDL_GetError());
            continue;
        }
        Uint64 now = SDL_GetTicksNS();
        double dt = std::min(.1, (now - last) * 1.e-9);
        if (dt < .001) {
            SDL_Delay(1);
            continue;
        }
        last = now;
        const bool *keys = SDL_GetKeyboardState(nullptr);
        auto down = [&](SDL_Scancode key) { return !front.open() && SDL_GetKeyboardFocus() == window && keys[key]; };
        auto &s = state->game;
        int f = down(SDL_SCANCODE_W) - down(SDL_SCANCODE_S),
            r = down(SDL_SCANCODE_D) - down(SDL_SCANCODE_A);
        int turn = down(SDL_SCANCODE_RIGHT) - down(SDL_SCANCODE_LEFT),
            lean = down(SDL_SCANCODE_E) - down(SDL_SCANCODE_Q);
        bool fired = false, advanced = false;
        if (lan && !lan->arena.finished) {
            coop::Input input{s.player.heading,    s.pitch, f, r, turn, lean, held, pressed, sight,
                              down(SDL_SCANCODE_H)};
            advanced = lan->update(state->ground, dt, input, fired);
            if (advanced) {
                auto slot = lan->camera();
                s.scene.participant(slot);
                s = lan->players[slot];
            } else if (lan->tick) {
                SDL_Delay(1);
                continue;
            }
        } else if (!lan && s.ended()) {
            state->advanceEnd(dt);
            audio.speak(s.player, s.scene.positions(), s.scene.voices());
        } else if (!lan && !mapView) {
            auto c = s.input(Action::Frame, dt, f, r, turn, lean);
            c.held = held;
            c.pressed = pressed;
            c.sight = sight;
            if (!test)
                state->history.record(c);
            fired = s.apply(state->ground, c);
            advanced = true;
        }
        if (advanced) {
            pressed = false;
            if (state->equipped != s.rifle.profile.primary) {
                state->equipment();
                audio.equip(root, s.rifle.profile);
            }
            audio.tick(s.player, s.scene.shots());
            bool local = !lan || lan->camera() == lan->local;
            audio.weapon(fired && local, local && s.rifle.held && !s.ended());
            audio.speak(s.player, s.scene.positions(), s.scene.voices());
        }
        if (front.open()) { menuDraw(); SDL_Delay(12); continue; }
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        if (w < 1 || h < 1) {
            SDL_Delay(20);
            continue;
        }
        double ratio = std::max({1., w / 5120., h / 2160.});
        w = std::max(1, int(w / ratio));
        h = std::max(1, int(h / ratio));
        pixels.resize(size_t(w) * h);
        if (!lan && state->failure && (state->results() || !s.player.alive)) {
            display.beginFrame();
            if (!state->failure->closing(s.scene, state->ground, state->map, state->endAge,
                                         w, h, pixels.data(), &s.player))
                state->failure->draw(pixels.data(), w, h, MissionScore{}, state->endAge);
            display.present(pixels.data(), w, h, false);
            SDL_Delay(12);
            continue;
        }
        bool filter = front.edgeFilter && !mapView;
        display.beginFrame();
        state->render(pixels.data(), w, h, mapView, filter, display);
        Hud::Overlay overlay(display.resident() ? pixels.data() : nullptr);
        if (lan) {
            state->hud->caption(pixels.data(), w, h, 0, teamStatus(*lan));
            if (lan->arena.enabled() && (lan->arena.finished || down(SDL_SCANCODE_TAB) ||
                                        !lan->players[lan->local].player.alive))
                state->hud->scoreboard(pixels.data(), w, h, *lan);
        }
        else if (s.ended() && !state->failure)
            state->hud->caption(pixels.data(), w, h, 0,
                                s.scene.missionEvents().result == EventRuntime::Result::BlueWin
                                    ? "Mission complete    PgDn  Next mission"
                                    : "Mission failed    F6  Restart");
        else if (SDL_GetTicks() < expires)
            state->hud->caption(pixels.data(), w, h, 0, notice);
        if (filter && !display.resident()) {
            for (size_t i = 0; i < pixels.size(); ++i) {
                auto rgb = pixels[i] & 0xffffff;
                pixels[i] = rgb | ((state->scenePixels[i] & 0xffffff) != rgb ? 0xff000000u : 0u);
            }
        }
        display.present(pixels.data(), w, h, filter);
    }
}
} // namespace bhd
