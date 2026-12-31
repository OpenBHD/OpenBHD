#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "coop.hpp"
#include "briefing.hpp"
#include "dialogue.hpp"
#include "gunfire.hpp"
#include "hud.hpp"
#include "display_options.hpp"
#include "supersample.hpp"
#include "debrief.hpp"
#include "runtime.hpp"
#include "playtest.hpp"
#include "cinematics.hpp"
#include "checkpoint.hpp"
#include "save_menu.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <windows.h>
#include <windowsx.h>

#include <mmsystem.h>
#include "windows_display.hpp"

namespace bhd {

namespace {
using std::string;
using std::to_string;
constexpr int top = 67, bottom = 72;
constexpr COLORREF paper = RGB(238, 233, 204), amber = RGB(255, 190, 79),
                   muted = RGB(193, 197, 164);
constexpr COLORREF panel = RGB(30, 34, 24), edge = RGB(120, 116, 78), blue = RGB(119, 220, 248);
using Clock = std::chrono::steady_clock;

void fill(HDC dc, RECT r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}
void line(HDC dc, int x, int y, int x2, int y2, COLORREF c) {
    SetDCPenColor(dc, c);
    MoveToEx(dc, x, y, nullptr);
    LineTo(dc, x2, y2);
}
void label(HDC dc, int x, int y, int w, const string &s, COLORREF c, UINT align = DT_LEFT) {
    SetTextColor(dc, c);
    RECT r{x, y, x + w, y + 24};
    DrawTextA(dc, s.c_str(), -1, &r,
              align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}
HFONT font(int px, int weight) {
    return CreateFontA(-px, 0, 0, 0, weight, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, "Tahoma");
}

// Dialogue has its own output so a rifle shot or loop cannot interrupt it.
// Each prepared buffer owns its PCM storage until waveOut releases it.
class Voice {
    HWAVEOUT device = nullptr;
    WAVEHDR header{};
    Dialogue pcm;

  public:
    Voice() = default;
    Voice(const Voice &) = delete;
    Voice &operator=(const Voice &) = delete;
    ~Voice() { stop(); }
    void stop() {
        if (!device)
            return;
        waveOutReset(device);
        if (header.dwFlags & WHDR_PREPARED)
            waveOutUnprepareHeader(device, &header, sizeof(header));
        waveOutClose(device);
        device = nullptr;
    }
    void pause(bool paused) {
        if (!device)
            return;
        if (paused)
            waveOutPause(device);
        else
            waveOutRestart(device);
    }
    void play(const cine::Audio &clip) {
        stop();
        pcm.rate = clip.rate;
        pcm.samples = clip.samples;
        submit();
    }
    void play(const Bytes &bytes) {
        stop();
        if (!pcm.decode(bytes))
            return;
        submit();
    }
  private:
    void submit() {
        WAVEFORMATEX fmt{WAVE_FORMAT_PCM, 1, pcm.rate, pcm.rate * 2, 2, 16, 0};
        if (waveOutOpen(&device, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            device = nullptr;
            return;
        }
        header = {};
        header.lpData = reinterpret_cast<LPSTR>(pcm.samples.data());
        header.dwBufferLength = DWORD(pcm.samples.size() * 2);
        if (waveOutPrepareHeader(device, &header, sizeof(header)) != MMSYSERR_NOERROR ||
            waveOutWrite(device, &header, sizeof(header)) != MMSYSERR_NOERROR)
            stop();
    }
};

class GunOutput {
    Gunfire mix;
    HWAVEOUT device = nullptr;
    struct Buffer {
        WAVEHDR header{};
        Gunfire::Block pcm{};
    };
    std::array<Buffer, 4> buffers;
    bool failed = false;

  public:
    explicit GunOutput(const std::filesystem::path &root) : mix(root) {}
    GunOutput(const GunOutput &) = delete;
    GunOutput &operator=(const GunOutput &) = delete;
    ~GunOutput() { stop(); }
    void stop() {
        mix.clear();
        if (!device)
            return;
        waveOutReset(device);
        for (auto &b : buffers) {
            if (b.header.dwFlags & WHDR_PREPARED)
                waveOutUnprepareHeader(device, &b.header, sizeof(b.header));
            b.header = {};
        }
        waveOutClose(device);
        device = nullptr;
    }
    void tick(const Player &p, const std::vector<Object> &actors) {
        if (failed)
            return;
        mix.water(p.waterSound);
        for (const auto &actor : actors)
            mix.add(p, actor);
        if (!mix.active())
            return;
        if (!device) {
            WAVEFORMATEX fmt{WAVE_FORMAT_PCM, 2, Gunfire::rate, 4 * Gunfire::rate, 4, 16, 0};
            if (waveOutOpen(&device, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
                device = nullptr;
                failed = true;
                return;
            }
        }
        for (auto &b : buffers) {
            if (!mix.active())
                break;
            auto &h = b.header;
            if (h.dwFlags & WHDR_INQUEUE)
                continue;
            mix.mix(b.pcm);
            h.lpData = reinterpret_cast<LPSTR>(b.pcm.data());
            h.dwBufferLength = DWORD(sizeof(b.pcm));
            if ((!(h.dwFlags & WHDR_PREPARED) &&
                 waveOutPrepareHeader(device, &h, sizeof(h)) != MMSYSERR_NOERROR) ||
                waveOutWrite(device, &h, sizeof(h)) != MMSYSERR_NOERROR) {
                stop();
                failed=true;
                return;
            }
        }
    }
};

struct Viewer : Session {
    GunOutput gunfire;
    Voice dialogue;
    void speak() {
        for (const auto &request : scene.voices()) {
            if (!request.bytes)
                continue;
            if (request.distance > 0 && request.target != 10000) {
                const auto &objects = scene.positions();
                auto it = std::find_if(objects.begin(), objects.end(),
                                       [&](const Object &o) { return o.id == request.target; });
                if (it == objects.end() || std::hypot(it->x - player.x, it->y - player.y,
                                                      it->z - player.z) > request.distance)
                    continue;
            }
            dialogue.play(*request.bytes);
        }
    }
    const std::filesystem::path &root;
    const std::vector<string> &codes;
    size_t current;
    const Playtest *test;
    coop::Match *lan;
    Mission map;
    Briefing info;
    bool briefing = false;
    int scroll = 0;
    std::optional<Terrain> terrain;
    std::optional<Hud> display;
    std::optional<Debrief> debrief;
    double endAge = 0;
    bool finished() const {
        return loaded && (!player.alive || scene.missionEvents().result != EventRuntime::Result::Running);
    }
    Bytes audio, loop, tail;
    bool looping = false;
    void stopLoop(bool finish) {
        if (!looping)
            return;
        looping = false;
        if (finish && !tail.empty())
            PlaySoundA(reinterpret_cast<const char *>(tail.data()), nullptr,
                       SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        else
            PlaySoundA(nullptr, nullptr, 0);
    }
#include "view_checkpoint.inl"
    bool enhanced = false;
    bool loaded = false, captured = false, raw = false;
    HWND window = nullptr, picker = nullptr;
    HFONT body = font(15, FW_NORMAL), bold = font(19, FW_BOLD);
    int width = 0, height = 0;
    double cx = 0, cy = 0, zoom = 2;
    POINT cursor{-1, -1};
    bool dragging = false, dirty = true, preview = false;
    Clock::time_point last = Clock::now();
    std::vector<uint32_t> pixels;
#ifdef BHD_VULKAN
    WindowsDisplay gpu;
    uint32_t *frameBits = nullptr;
#endif
    MeshSink *meshes() {
#ifdef BHD_VULKAN
        return gpu.meshes();
#else
        return nullptr;
#endif
    }
    void resetMeshes() {
#ifdef BHD_VULKAN
        gpu.reset();
#endif
    }

#include "view_cinematics.inl"
#include "view_display.inl"

    Viewer(const std::filesystem::path &dir, const std::vector<string> &names, size_t i,
           const Playtest *source, coop::Match *network)
        : gunfire(dir), root(dir), codes(names), current(i), test(source), lan(network),
          map(lan ? lan->map : test ? test->load() : load(root, codes.at(i))) {
        player = Player(map.start);
    }
    ~Viewer() {
        releaseMouse();
        PlaySoundA(nullptr, nullptr, 0);
        DeleteObject(body);
        DeleteObject(bold);
    }

    int midY() const { return (height + top - bottom) / 2; }
    double worldX(int x) const { return cx + (x - width / 2) / zoom; }
    double worldY(int y) const { return cy - (y - midY()) / zoom; }
    void refresh(bool ground = false) {
        dirty |= ground;
        InvalidateRect(window, nullptr, FALSE);
    }
    void focus() {
        cx = player.x;
        cy = player.y;
        refresh(true);
    }
    void fit() {
        double l = player.x, r = l, b = player.y, t = b;
        for (const auto &o : loaded ? scene.positions() : map.objects) {
            l = std::min(l, o.x);
            r = std::max(r, o.x);
            b = std::min(b, o.y);
            t = std::max(t, o.y);
        }
        cx = (l + r) / 2;
        cy = (b + t) / 2;
        zoom = std::clamp(std::min((width - 90) / std::max(1., r - l),
                                   (height - top - bottom - 100) / std::max(1., t - b)),
                          .005, 12.);
        refresh(true);
    }
    void scale(int x, int y, double factor) {
        double a = worldX(x), b = worldY(y);
        zoom = std::clamp(zoom * factor, .005, 24.);
        cx += a - worldX(x);
        cy += b - worldY(y);
        refresh(true);
    }
    void releaseMouse() {
        if (captured) {
            ClipCursor(nullptr);
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
        }
        captured = false;
        narration.pause(true);
        dialogue.pause(true);
        gunfire.stop();
        stopLoop(false);
        if (loaded && terrain && !finished())
            command(Action::Release);
        else
            rifle.release();
    }
    void captureMouse() {
        if (!hasFocus() || watching) return;
        if (preview)
            narration.pause(false);
        if (playback.active || saves || !preview || !player.alive || scene.missionEvents().result != EventRuntime::Result::Running || !width || !height)
            return;
        RECT r{};
        GetClientRect(window, &r);
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&r), 2);
        if (!ClipCursor(&r)) {
            captured = false;
            return;
        }
        if (!captured && cursorMode())
            SetCursorPos(r.left + width / 2, r.top + height / 2);
        dialogue.pause(false);
        captured = true;

        SetCursor(nullptr);
    }
    bool cursorMode() const { return !raw || !options.rawInput || absoluteMouse; }
    void cursorLook() {
        if (!captured || !hasFocus() || !cursorMode()) return;
        POINT c{width / 2, height / 2}, p{};
        if (!ClientToScreen(window, &c) || !GetCursorPos(&p)) return;
        if (SetCursorPos(c.x, c.y)) look(p.x - c.x, p.y - c.y);
    }
    void look(int x, int y) {
        if (!player.alive || (preview && scene.missionEvents().result != EventRuntime::Result::Running))
            return;
        double speed = .115 * (options.sensitivity / 100.) / rifle.zoom();
        player.heading = std::fmod(player.heading + speed * x, 360.);
        if (player.heading < 0)
            player.heading += 360.;
        pitch = std::clamp(pitch - speed * y, -45., 45.);
    }
    void equipmentAudio() {
        PlaySoundA(nullptr, nullptr, 0);
        looping = false;
        loop.clear();
        tail.clear();
        if (rifle.profile.loop && rifle.profile.tail) {
            try {
                loop = member(root / rifle.profile.archive, rifle.profile.loop);
                tail = member(root / rifle.profile.archive, rifle.profile.tail);
            } catch (const std::exception &) {
                loop.clear();
                tail.clear();
            }
        }
        try {
            audio = member(root / rifle.profile.archive, rifle.profile.sound);
        } catch (const std::exception &) {
            audio.clear();
        }
        try {
            display.emplace(root / "localres.pff", rifle.profile);
        } catch (const std::exception &) {
            display.reset();
        }
    }
    void mode(bool play) {
        releaseMouse();
        if (dragging)
            ReleaseCapture();
        preview = false;
        if (play)
            briefing = false;
        if (play && terrain && terrain->hasHeight) {
            try {
                if (!loaded) {
                    history = {};
                    if (lan) {
                        lan->begin(root, *terrain);
                        static_cast<Session &>(*this) = lan->players[lan->local];
                    } else
                        begin(root, map, *terrain, enhanced);
                    equipmentAudio();
                    speak();
                    loaded = true;
                    if (!lan) startFilm(false);
                }
                preview = true;
            } catch (const std::exception &e) {
                MessageBoxA(window, e.what(), "Cannot start mission", MB_ICONWARNING);
            }
        }
        ShowWindow(picker, preview ? SW_HIDE : SW_SHOWNA);
        SetFocus(window);
        if (preview)
            captureMouse();
        last = Clock::now();
        focus();
    }
    void choose(size_t i) {
        if (i >= codes.size())
            return;
        try {
            Mission next = lan ? lan->map : test ? test->load() : load(root, codes[i]);
            std::optional<Terrain> ground;
            std::optional<cine::Film> nextFilm;
            if (test) {
                nextFilm.emplace(cine::Film::load(test->bms, next.events.size()));
                ground.emplace(loadTerrain(root, next));
                if (!ground->hasHeight || !ground->hasColor)
                    throw std::runtime_error("Incomplete playtest terrain");
            }
            info = loadBriefing(root, next);
            if (test && !next.title.empty())
                info.title = next.title;
            else
                next.title = info.title;
            briefing = false;
            releaseMouse();
            dialogue.stop();
            narration.stop();
            if (lan) film = std::move(lan->film);
            else film = std::move(nextFilm);
            playback = {};
            loaded = false;
            usedSaves = 0;
            saveMessages.clear();
            debrief.reset();
            endAge = 0;
            resetMeshes();
            scene = Scene{};
            pitch = Scene::entryPitch;
            map = std::move(next);
            current = i;
            player = Player(map.start);
            terrain = std::move(ground);
            if (!test) {
                try {
                    terrain.emplace(loadTerrain(root, map));
                } catch (const std::exception &) { /* The object map works without terrain. */ }
            }
            zoom = 2;
            mode(lan || test || map.code == "BH00");
        } catch (const std::exception &e) {
            MessageBoxA(window, e.what(), "Cannot load mission", MB_ICONWARNING);
        }
        SendMessageA(picker, CB_SETCURSEL, current, 0);
        SetFocus(window);
    }
    void create() {
        picker =
            CreateWindowExA(0, "COMBOBOX", "",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST |
                                CBS_NOINTEGRALHEIGHT,
                            20, 19, 320, 430, window, nullptr, GetModuleHandleW(nullptr), nullptr);
        SendMessageA(picker, WM_SETFONT, (WPARAM)body, TRUE);
        for (size_t i = 0; i < codes.size(); ++i) {
            string title = codes[i];
            try {
                string name = test ? "Playtest    " + test->base + "    Start " + to_string(test->start)
                                   : loadBriefing(root, i == current ? map : load(root, codes[i])).title;
                if (!name.empty())
                    title = name;
            } catch (const std::exception &) {
            }
            SendMessageA(picker, CB_ADDSTRING, 0, (LPARAM)title.c_str());
        }
        RAWINPUTDEVICE mouse{1, 2, 0, window};
        raw = RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) != FALSE;
        choose(current);
        SetTimer(window, 1, 16, nullptr);
    }
#include "view_coop.inl"
    void tick() {
        auto now = Clock::now();
        const auto previousTick = last;
        double dt = std::min(.1, std::chrono::duration<double>(now - last).count());
        last = now;
        if (lan && preview && loaded) {
            teamTick(dt);
            return;
        }
        if (saves || !hasFocus() || dragging)
            return;
        auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
        int f = down('W') - down('S'), s = down('D') - down('A'),
            turn = down(VK_RIGHT) - down(VK_LEFT);
        if (!preview)
            return;
        if (playback.active) {
            shot = playback.advance(*film, std::chrono::duration<double>(now - previousTick).count(),
                                    [&](const auto &entry) { playEntry(entry); });
            if (!playback.active)
                finishFilm();
            else
                refresh(true);
            return;
        }
        if (now >= saveUntil)
            saveMessages.clear();
        if (finished()) {
            scene.move(player, *terrain, dt, 0, 0, 0);
            speak();
            if (!debrief && !endAge) {
                try {
                    debrief.emplace(root, scene.missionEvents().result == EventRuntime::Result::BlueWin);
                } catch (const std::exception &) {
                    // Keep the status and F6 restart available on incomplete installs.
                }
            }
            int before = debrief ? debrief->stage(endAge) : 0;
            endAge += dt;
            if (debrief && (before != debrief->stage(endAge) ||
                            (before < 0 && (map.code == "BH18" || map.code == "BH00") && player.alive)))
                refresh(true);
            return;
        }
        if (!captured)
            captureMouse();
        cursorLook();
        bool fired = command(Action::Frame, dt, f, s, turn, down('E') - down('Q'));
        if (!player.alive || scene.missionEvents().result != EventRuntime::Result::Running) {
            releaseMouse();
            speak();
            PlaySoundA(nullptr, nullptr, 0);
            rifle.reload = rifle.hit = rifle.kick = 0;
            if (film) {
                narration.stop();
                playback.subtitle.clear();
                if (scene.missionEvents().result == EventRuntime::Result::BlueWin)
                    startFilm(true);
            }
            refresh(true);
            return;
        }
        if (film)
            playback.mission(*film, dt, [&](int event) { return scene.missionEvents().triggered.at(event); },
                             [&](const auto &entry) { playEntry(entry); });
        gunfire.tick(player, scene.shots());
        speak();
        if (!rifle.held)
            stopLoop(true);
        if (fired) {
            if (!loop.empty() && rifle.held) {
                if (!looping)
                    looping = PlaySoundA(reinterpret_cast<const char *>(loop.data()), nullptr,
                                         SND_MEMORY | SND_ASYNC | SND_NODEFAULT | SND_LOOP);
            } else if (!audio.empty())
                PlaySoundA(reinterpret_cast<const char *>(audio.data()), nullptr,
                           SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        }
        refresh(true);
    }

    void hud(HDC dc) {
        int x = width / 2, y = height / 2;
        int gap = 3 + int(4 * (1. - rifle.aim) + rifle.kick * 4);
        for (int sign : {-1, 1}) {
            if (player.alive && rifle.aim < .92 && !display) {
                line(dc, x + sign * gap, y + 1, x + sign * (gap + 7), y + 1, panel);
                line(dc, x + sign * gap, y, x + sign * (gap + 7), y, paper);
                line(dc, x + 1, y + sign * gap, x + 1, y + sign * (gap + 7), panel);
                line(dc, x, y + sign * gap, x, y + sign * (gap + 7), paper);
            }
            if (rifle.hit > 0)
                for (int side : {-1, 1})
                    line(dc, x + sign * 7, y + side * 7, x + sign * 15, y + side * 15, amber);
        }
        if (!display) {
            label(dc, 18, height - 40, 230, rifle.ammoText(), paper);
            label(dc, 18, 18, width - 36, scene.status, paper);
        }
    }

    void ground(HDC dc) {
        auto size = options.renderSize(width, height);
        int w = preview ? size.w : (width + 1) / 2;
        int h = preview ? size.h : (height - top - bottom + 1) / 2;
        if (!terrain || (!terrain->hasColor && !terrain->hasHeight)) {
            fill(dc, {0, top, width, height - bottom}, RGB(42, 49, 36));
            return;
        }
        if (dirty) {
#ifdef BHD_VULKAN
            gpu.begin(preview && playback.active);
#endif
            pixels.resize(size_t(w) * h);
            bool closing = preview && debrief &&
                           debrief->closing(scene, *terrain, map, endAge, w, h, pixels.data(), &player, pitch);
            bool results = preview && debrief && debrief->stage(endAge) >= 0;
            if (preview && playback.active)
                filmCamera(w, h);
            else if (results)
                debrief->draw(pixels.data(), w, h, MissionScore(map, info, scene.missionEvents(), usedSaves), endAge);
            else if (preview && !closing) {
                int side = ssaa::fits(w, h, options.sampleSide) ? options.sampleSide : 1;
                if (side > 1) pixels.resize(size_t(w) * h * side * side);
#ifdef BHD_VULKAN
                gpu.begin(true);
#endif
                scene.draw(*terrain, player, rifle.angle(pitch), rifle.zoom(), w * side, h * side,
                           pixels.data(), rifle.reload / Rifle::reloadTime, false, nullptr, nullptr,
                           options.magnifyNight, meshes());
                if (side > 1) {
#ifdef BHD_VULKAN
                    if (gpu.resident()) {
                        gpu.supersample(w, h, side);
                        pixels.resize(size_t(w) * h);
                    } else
#endif
                        ssaa::resolve(pixels, w, h, side);
                }
            }
            else if (!preview)
                for (int j = 0; j < h; j++)
                    for (int i = 0; i < w; i++) {
                        double x = worldX(i * 2), y = worldY(top + j * 2);
                        uint32_t color;
                        if (terrain->hasColor)
                            color = terrain->color(x, y);
                        else {
                            int v = int(std::clamp(78. + terrain->height(x, y) * .45, 35., 170.));
                            color = (v << 16) | ((v + 12) << 8) | (v * 3 / 4);
                        }
                        pixels[size_t(j) * w + i] = color;
                    }
#ifdef BHD_VULKAN
            Hud::Overlay overlay(gpu.resident() ? pixels.data() : nullptr);
            if (gpu.resident()) std::fill_n(pixels.data(), size_t(w) * h, 0);
            gpu.beforeHud(dc, frameBits, width, height, pixels.data(), w, h,
                          enhanced && preview && !closing && !results && !playback.active);
#endif
            if (preview && !playback.active && display && !closing && !results)
                display->draw(pixels.data(), w, h, map, player, *terrain, rifle, scene.status,
                              &scene.positions(), scene.waypoint(), scene.world(),
                              scene.gunPrompt(player, rifle.angle(pitch)),
                              scene.friendlyInSight(*terrain, player, rifle.angle(pitch)),
                              scene.slot() == Scene::Slot::Primary ? -1 : scene.charges(),
                              scene.slot() == Scene::Slot::Detonator, saveMessages);
            dirty = false;
        }
#ifdef BHD_VULKAN
        if (gpu.drawLayer(frameBits, width, height, pixels.data(), w, h)) return;
#endif
        BITMAPINFO info{};
        auto &b = info.bmiHeader;
        b.biSize = sizeof(b);
        b.biWidth = w;
        b.biHeight = -h;
        b.biPlanes = 1;
        b.biBitCount = 32;
        StretchDIBits(dc, 0, preview ? 0 : top, preview ? width : 2 * w, preview ? height : 2 * h, 0, 0, w, h, pixels.data(),
                      &info, DIB_RGB_COLORS, SRCCOPY);
    }

    void draw(HDC dc) {
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, body);
        SelectObject(dc, GetStockObject(DC_PEN));
        SelectObject(dc, GetStockObject(DC_BRUSH));
        if (saves) {
#ifdef BHD_VULKAN
            gpu.begin(false);
#endif
            drawSaves(dc);
            return;
        }
        if (preview) {
            ground(dc);
            if (!playback.active && !finished())
                hud(dc);
            if (film)
                filmText(dc);
            if (lan && !playback.active) teamHud(dc);
            return;
        }
        int base = height - bottom;
        int saved = SaveDC(dc);
        IntersectClipRect(dc, 0, top, width, base);
        ground(dc);
        if (!preview) {
            double step = std::pow(10., std::floor(std::log10(135. / zoom)));
            if (step * zoom < 28)
                step *= 5;
            else if (step * zoom < 68)
                step *= 2;
            int scaleWidth = int(std::round(step * zoom));
            for (double x = std::ceil(worldX(0) / step) * step; x < worldX(width); x += step) {
                int px = int(width / 2 + (x - cx) * zoom);
                line(dc, px, top, px, base, RGB(85, 89, 65));
            }
            for (double y = std::ceil(worldY(base) / step) * step; y < worldY(top); y += step) {
                int py = int(midY() - (y - cy) * zoom);
                line(dc, 0, py, width, py, RGB(85, 89, 65));
            }
            const Object *nearest = nullptr;
            double distance = 100;
            for (int pass = 0; pass < 2; ++pass)
                for (const auto &o : loaded ? scene.positions() : map.objects) {
                    bool wp = o.type == 6005;
                    if (wp != bool(pass))
                        continue;
                    double dx = (o.x - cx) * zoom, dy = (cy - o.y) * zoom;
                    if (std::abs(dx) > width / 2 + 9 || std::abs(dy) > (base - top) / 2 + 9)
                        continue;
                    int x = width / 2 + int(std::round(dx)), y = midY() + int(std::round(dy));
                    double d = double(x - cursor.x) * (x - cursor.x) +
                               double(y - cursor.y) * (y - cursor.y);
                    if (d < distance && cursor.y >= top && cursor.y < base) {
                        distance = d;
                        nearest = &o;
                    }
                    SetDCPenColor(dc, RGB(22, 26, 20));
                    SetDCBrushColor(dc, wp ? blue : o.type == 6001 ? amber : paper);
                    if (wp) {
                        POINT points[] = {{x, y - 6}, {x + 6, y}, {x, y + 6}, {x - 6, y}};
                        Polygon(dc, points, 4);
                    } else {
                        int radius = zoom < 1 ? 2 : 3;
                        Rectangle(dc, x - radius, y - radius, x + radius + 1, y + radius + 1);
                    }
                }
            double dx = (player.x - cx) * zoom, dy = (cy - player.y) * zoom;
            if (std::abs(dx) < width && std::abs(dy) < height) {
                double a = player.heading * 3.141592653589793 / 180.;
                auto point = [&](double f, double r) {
                    return POINT{LONG(width / 2 + dx + f * std::sin(a) + r * std::cos(a)),
                                 LONG(midY() + dy - f * std::cos(a) + r * std::sin(a))};
                };
                POINT arrow[] = {point(18, 0), point(-12, 11), point(-6, 0), point(-12, -11)};
                SetDCPenColor(dc, RGB(21, 19, 11));
                SetDCBrushColor(dc, amber);
                Polygon(dc, arrow, 4);
            }
            fill(dc, {14, base - 42, scaleWidth + 88, base - 12}, panel);
            line(dc, 24, base - 27, 24 + scaleWidth, base - 27, paper);
            for (int x : {24, 24 + scaleWidth})
                line(dc, x, base - 32, x, base - 21, paper);
            label(dc, 34 + scaleWidth, base - 39, 52, to_string(int(step)) + " m", paper);
            if (nearest) {
                string detail =
                    nearest->model.empty() ? "Type " + to_string(nearest->type) : nearest->model;
                detail +=
                    "   #" + to_string(nearest->id) + "   " + to_string(int(nearest->z)) + " m";
                int x = std::clamp(int(cursor.x) + 16, 8, width - 260);
                int y = std::clamp(int(cursor.y) - 35, top + 4, base - 34);
                fill(dc, {x, y, x + 250, y + 29}, panel);
                label(dc, x + 8, y + 2, 232, detail, paper);
            }
        }
        if (briefing) {
            int x = std::max(24, (width - 720) / 2);
            RECT box{x, top + 18, width - x, height - bottom - 18};
            fill(dc, box, panel);
            SelectObject(dc, bold);
            label(dc, x + 20, box.top + 12, width - 2 * x - 40, info.title, amber);
            SelectObject(dc, body);
            RECT contents{x + 20, box.top + 50, width - x - 20, box.bottom - 18};
            auto bodyText = info.briefing;
            if (!info.briefing2.empty())
                bodyText += "\n\n" + info.briefing2;
            if (bodyText.empty())
                bodyText = info.opening;
            for (string tag : {"<cFC8932>", "<ucFC8932>", "<-co>", "<-uco>"}) {
                size_t pos = 0;
                while ((pos = bodyText.find(tag, pos)) != string::npos)
                    bodyText.erase(pos, tag.size());
            }
            auto bounds = contents;
            constexpr UINT format = DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS;
            DrawTextA(dc, bodyText.c_str(), -1, &bounds, format | DT_CALCRECT);
            int limit = std::max(0, int(bounds.bottom - contents.bottom));
            scroll = std::clamp(scroll, 0, limit);
            if (limit) {
                label(dc, x + 20, box.top + 12, width - 2 * x - 40, "Wheel  Scroll", muted,
                      DT_RIGHT);
                int track = contents.bottom - contents.top;
                int thumb = std::max(12, track * track / (track + limit));
                int y = contents.top + scroll * (track - thumb) / limit;
                fill(dc, {box.right - 10, y, box.right - 7, y + thumb}, muted);
            }
            IntersectClipRect(dc, contents.left, contents.top, contents.right, contents.bottom);
            contents.top -= scroll;
            SetTextColor(dc, paper);
            DrawTextA(dc, bodyText.c_str(), -1, &contents, format | DT_NOCLIP);
        }
        RestoreDC(dc, saved);
        fill(dc, {0, 0, width, top}, panel);
        fill(dc, {0, base, width, height}, panel);
        line(dc, 0, top - 1, width, top - 1, edge);
        line(dc, 0, base, width, base, edge);
        SelectObject(dc, bold);
        label(dc, 20, 8, 320, "BLACK HAWK DOWN", amber);
        SelectObject(dc, body);
        label(dc, 20, 33, width - 370,
              map.code + "    " + to_string(map.objects.size()) + " objects    " +
                  to_string(map.events.size()) + " events",
              muted);
        label(dc, 18, base + 7, width - 365,
              "Position   " + to_string(int(player.x)) + " E    " + to_string(int(player.y)) +
                  " N      Heading   " + to_string(int(player.heading)) + " deg",
              paper);
        label(dc, width - 346, base + 7, 326,
              terrain && (terrain->hasColor || terrain->hasHeight) ? map.terrain
                                                                   : "Object map only",
              muted, DT_RIGHT);
        string controls = "Drag  Pan    Wheel  Zoom    Home  Center    Space  Fit    B  Briefing    F10  Options";
        if (terrain && terrain->hasHeight)
            controls += "    F  Play";
        controls += test ? "    F6  Reload files    Esc  Exit"
                         : "    F8  Load    PgUp  PgDn  Mission    Esc  Exit";
        label(dc, 18, base + 36, width - 36, controls, muted);
    }

    LRESULT handle(UINT msg, WPARAM key, LPARAM value) {
        if (!saves && optionMessage(msg, key, value)) return 0;
        if (saves) {
            if (msg == WM_KEYDOWN) {
                if (!(value & (1L << 30)))
                    saveKey(key);
                return 0;
            }
            if (msg == WM_LBUTTONDOWN) {
                saveClick(GET_X_LPARAM(value), GET_Y_LPARAM(value));
                return 0;
            }
            if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_COMMAND)
                return 0;
        }
        switch (msg) {
        case WM_CREATE:
            create();
            return 0;
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO *>(value)->ptMinTrackSize = {860, 540};
            return 0;
        case WM_DISPLAYCHANGE:
            if (options.borderless && !switching) placeWindow(true);
            return 0;
        case WM_MOVE:
            if (captured) captureMouse();
            return 0;
        case WM_SIZE:
            if (key == SIZE_MINIMIZED) releaseMouse();
            width = LOWORD(value);
            height = HIWORD(value);
            if (captured) captureMouse();
            MoveWindow(picker, width - 340, 21, 320, 420, TRUE);
            refresh(true);
            return 0;
        case WM_COMMAND:
            if (HWND(value) == picker && HIWORD(key) == CBN_SELCHANGE)
                choose(size_t(SendMessageA(picker, CB_GETCURSEL, 0, 0)));
            return 0;
        case WM_SETFOCUS:
            last = Clock::now();
            captureMouse();
            return 0;
        case WM_ACTIVATEAPP:
            if (!key) releaseMouse();
            return 0;
        case WM_ENTERSIZEMOVE:
            resizing = true;
            releaseMouse();
            return 0;
        case WM_KILLFOCUS:
            releaseMouse();
            return 0;
        case WM_EXITSIZEMOVE:
            resizing = false;
            captureMouse();
            return 0;
        case WM_SETCURSOR:
            if (captured && LOWORD(value) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_INPUT:
            if (captured && preview && raw && options.rawInput && hasFocus()) {
                RAWINPUT data{};
                UINT n = sizeof(data);
                if (GetRawInputData(HRAWINPUT(value), RID_INPUT, &data, &n,
                                    sizeof(RAWINPUTHEADER)) == sizeof(data) &&
                    data.header.dwType == RIM_TYPEMOUSE) {
                    const auto &mouse = data.data.mouse;
                    if (mouse.usFlags & MOUSE_MOVE_ABSOLUTE) {
                        if (!absoluteMouse) {
                            absoluteMouse = true;
                            POINT c{width / 2, height / 2};
                            if (ClientToScreen(window, &c)) SetCursorPos(c.x, c.y);
                        }
                    } else if (mouse.lLastX || mouse.lLastY) {
                        absoluteMouse = false;
                        look(mouse.lLastX, mouse.lLastY);
                    }
                }
            }
            break;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            if (playback.active)
                return 0;
            if (preview && player.alive && scene.slot() == Scene::Slot::Primary)
                rifle.sight = msg == WM_RBUTTONDOWN;
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(window);
            if (preview && (playback.active || finished()))
                return 0;
            if (preview && terrain && scene.slot() != Scene::Slot::Primary) {
                command(Action::Use);
                return 0;
            }
            if (preview)
                rifle.held = rifle.pressed = true;
            else {
                cursor = {GET_X_LPARAM(value), GET_Y_LPARAM(value)};
                dragging = true;
                SetCapture(window);
            }
            return 0;
        case WM_LBUTTONUP:
            rifle.held = false;
            if (dragging)
                ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            dragging = false;
            return 0;
        case WM_MOUSEMOVE: {
            if (preview)
                return 0;
            POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
            if (dragging) {
                cx -= (p.x - cursor.x) / zoom;
                cy += (p.y - cursor.y) / zoom;
            }
            cursor = p;
            refresh(dragging);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            if (briefing) {
                scroll -= GET_WHEEL_DELTA_WPARAM(key) / 2;
                refresh();
                return 0;
            }
            if (preview)
                return 0;
            POINT p{GET_X_LPARAM(value), GET_Y_LPARAM(value)};
            ScreenToClient(window, &p);
            if (p.y >= top && p.y < height - bottom)
                scale(p.x, p.y, std::pow(1.25, GET_WHEEL_DELTA_WPARAM(key) / 120.));
            return 0;
        }
        case WM_KEYDOWN:
            if (preview && playback.active) {
                if (lan) {
                    if (key == VK_ESCAPE) DestroyWindow(window);
                    return 0;
                }
                if (!(value & (1L << 30)) && (key == VK_SPACE || key == VK_ESCAPE || key == VK_RETURN))
                    finishFilm();
                return 0;
            }
            if (lan) {
                if (key == VK_ESCAPE) {
                    DestroyWindow(window);
                    return 0;
                }
                if (key == 'B' || key == 'F' || key == VK_F5 || key == VK_F6 || key == VK_F8 ||
                    key == VK_F9 || key == VK_PRIOR || key == VK_NEXT || watching || finished())
                    return 0;
            }
            if (test && (key == VK_F5 || key == VK_F8 || key == VK_F9)) {
                saveMessages = {"Campaign saves disabled during playtest"};
                saveUntil = Clock::now() + std::chrono::seconds(3);
                return 0;
            }
            if (key == VK_F8 && !(value & (1L << 30))) {
                toggleSaves();
                return 0;
            }
            if (key == VK_ESCAPE && !(value & (1L << 30))) {
                if (test) {
                    DestroyWindow(window);
                } else if (briefing) {
                    briefing = false;
                    refresh();
                } else if (preview)
                    mode(false);
                else
                    DestroyWindow(window);
                return 0;
            }
            if (preview && finished() && (key == 'R' || key == VK_RETURN)) {
                if (!(value & (1L << 30)) && debrief && endAge >= debrief->reveal()) {
                    choose(current);
                    if (key == 'R' && !preview)
                        mode(true);
                    if (key == VK_RETURN && preview)
                        mode(false);
                }
                return 0;
            }
            if (key == 'B' && !(value & (1L << 30))) {
                scroll = 0;
                briefing = preview || !briefing;
                if (preview)
                    mode(false);
                refresh();
            }
            if ((key == VK_F5 || key == VK_F9) && !(value & (1L << 30))) {
                checkpointKey(key == VK_F5);
                return 0;
            }
            if (key == VK_F6 && !(value & (1L << 30))) {
                choose(current);
                if (!preview)
                    mode(true);
                return 0;
            }
            if (key == 'N' && preview && !(value & (1L << 30))) {
                command(Action::Night);
                refresh(true);
                return 0;
            }
            if (preview && (key == 'Z' || key == 'X' || key == 'C' || key == VK_END ||
                            key == VK_DELETE || (key == VK_NEXT && !(GetKeyState(VK_CONTROL) & 0x8000)))) {
                if (!(value & (1L << 30))) {
                    auto pose = key == 'Z' || key == VK_NEXT ? Action::Prone
                                : key == 'X' || key == VK_END ? Action::Crouch
                                                              : Action::Stand;
                    if (command(pose))
                        refresh(true);
                }
                return 0;
            }
            if (key == VK_SPACE && preview && terrain && !(value & (1L << 30)))
                command(Action::Jump);
            if (preview && (key == '3' || key == '7' || key == '8') && !(value & (1L << 30))) {
                if (command(key == '7' ? Action::Charge : key == '8' ? Action::Detonator : Action::Primary)) {
                    stopLoop(true);
                    refresh(true);
                }
                return 0;
            }
            if (key == 'G' && preview && player.alive && scene.slot() == Scene::Slot::Primary &&
                !(value & (1L << 30)) && command(Action::Mount)) {
                refresh(true);
                return 0;
            }
            if (key == 'E' && preview && player.alive && !(value & (1L << 30)) && command(Action::Board))
                refresh(true);
            if (key == 'R' && preview && player.alive && scene.slot() == Scene::Slot::Primary &&
                !(value & (1L << 30)))
                command(Action::Reload);
            if (key == VK_HOME)
                focus();
            if (key == VK_SPACE && !preview)
                fit();
            if (!test && key == VK_NEXT)
                choose((current + 1) % codes.size());
            if (!test && key == VK_PRIOR)
                choose((current + codes.size() - 1) % codes.size());
            if (key == 'F' && !(value & (1L << 30)) && terrain && terrain->hasHeight) {
                mode(!preview);
            }
            return 0;
        case WM_TIMER:
            tick();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PaintSurface frame(window);
            if (width > 0 && height > top + bottom) {
#ifdef BHD_VULKAN
                frame.create(width, height, bool(gpu));
                frameBits = frame.bits;
#else
                frame.create(width, height, false);
#endif
                draw(frame.buffer);
                if (settings) drawOptions(frame.buffer);
#ifdef BHD_VULKAN
                frameBits = nullptr;
                if (gpu)
                    gpu.present(frame.bits, width, height, preview && !settings && !saves);
                else
#endif
                    BitBlt(frame.dc, 0, 0, width, height, frame.buffer, 0, 0, SRCCOPY);
            }
            return 0;
        }
        case WM_DESTROY:
#ifdef BHD_VULKAN
            gpu.close();
#endif
            releaseMouse();
            KillTimer(window, 1);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(window, msg, key, value);
    }
};
LRESULT CALLBACK dispatch(HWND h, UINT msg, WPARAM key, LPARAM value) {
    auto *v = reinterpret_cast<Viewer *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        v = static_cast<Viewer *>(reinterpret_cast<CREATESTRUCTW *>(value)->lpCreateParams);
        v->window = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(v));
    }
    if (!v)
        return DefWindowProcW(h, msg, key, value);
    try {
        return v->handle(msg, key, value);
    } catch (const std::exception &e) {
        KillTimer(h, 1);
        v->releaseMouse();
        MessageBoxA(h, e.what(), "BHD Native", MB_ICONERROR);
        PostQuitMessage(1);
        return 0;
    }
}
} // namespace

int view(const std::filesystem::path &root, const std::vector<std::string> &codes, size_t initial,
         bool enhanced, const Playtest *test, coop::Match *lan) {
    SetProcessDPIAware();
    Viewer v(root, codes, initial, test, lan);
    v.loadOptions();
    v.enhanced = enhanced;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = dispatch;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"BhdNativeMap";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Cannot register native map window");
    HWND h = CreateWindowExW(0, wc.lpszClassName, lan ? (lan->arena.enabled() ? L"Black Hawk Down   LAN Deathmatch" : L"Black Hawk Down   LAN Co-op") : test ? L"Black Hawk Down   Playtest" : enhanced ? L"Black Hawk Down   Native x64 Enhanced" : L"Black Hawk Down   Native x64 Preview",
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                             std::min(1220, GetSystemMetrics(SM_CXSCREEN) - 40),
                             std::min(840, GetSystemMetrics(SM_CYSCREEN) - 70), nullptr, nullptr,
                             wc.hInstance, &v);
    if (!h)
        throw std::runtime_error("Cannot create native map window");
#ifdef BHD_VULKAN
    v.gpu.open(h);
    v.refresh(true);
#endif
    ShowWindow(h, SW_SHOW);
    if (v.options.borderless) v.placeWindow(true);
    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.hwnd == v.picker && (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN) &&
            v.optionMessage(m.message, m.wParam, m.lParam))
            continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return int(m.wParam);
}
} // namespace bhd
