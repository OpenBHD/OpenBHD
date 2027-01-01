#pragma once
#include "scene.hpp"
#include "gameplay.hpp"
#include <optional>

namespace bhd {
// Both live input and checkpoint playback enter the simulation here.
enum class Action : uint8_t {
    Frame, Release, Reload, Night, Jump, Stand, Crouch, Prone, Primary,
    Charge, Detonator, Use, Mount, Board, View
};

struct Control {
    Action action;
    double heading, pitch, dt;
    int forward, right, turn, lean;
    bool held, pressed, sight;
};

struct Session {
    Player player{Object{}};
    Scene scene;
    Rifle rifle;
    std::optional<Rifle> stowed;
    double pitch = 0, passengerPitch = 0;

    void begin(const std::filesystem::path &root, const Mission &map, const Terrain &terrain, bool enhanced) {
        player = Player(map.start);
        pitch = passengerPitch = Scene::entryPitch;
        stowed.reset();
        scene = Scene{};
        scene.load(root, map, terrain, enhanced);
        rifle = Rifle(scene.equipped());
        scene.move(player, terrain, 0, 0, 0, 0);
    }
    bool ended() const {
        return !player.alive || scene.missionEvents().result != EventRuntime::Result::Running;
    }
    // A win can precede an already scheduled objective credit. Scene
    // advances only the closing clock and speech after the result.
    void advanceVictory(const Terrain &terrain, double dt) {
        if (scene.missionEvents().result == EventRuntime::Result::BlueWin)
            scene.move(player, terrain, dt, 0, 0, 0);
    }
    Control input(Action a, double dt = 0, int f = 0, int s = 0, int turn = 0, int lean = 0) const {
        return {a, player.heading, pitch, dt, f, s, turn, lean, rifle.held, rifle.pressed, rifle.sight};
    }
    void switchWeapon() {
        rifle = Rifle(scene.equipped());
        if (!rifle.mounted() && stowed) {
            rifle = *stowed;
            stowed.reset();
        }
    }
    bool apply(const Terrain &t, const Control &c) {
        player.heading = c.heading;
        pitch = c.pitch;
        rifle.held = c.held;
        rifle.pressed = c.pressed;
        rifle.sight = c.sight;
        switch (c.action) {
        case Action::Frame: {
            scene.move(player, t, c.dt, c.forward, c.right, c.turn, pitch, c.lean, &rifle);
            if (rifle.mounted() && !player.usingGun) {
                switchWeapon();
                pitch = passengerPitch;
            }
            if (ended())
                return false;
            if (t.water > 0 && !player.carrier && player.z + player.eyeHeight() <= t.water)
                rifle.held = rifle.pressed = rifle.sight = false;
            bool fired = false;
            rifle.tick(c.dt, pitch, [&](double angle) {
                fired = true;
                return scene.fire(t, player, angle);
            });
            return fired;
        }
        case Action::Release: rifle.release(); break;
        case Action::Reload: rifle.startReload(); break;
        case Action::Night: scene.nightVision = !scene.nightVision; break;
        case Action::Jump: return scene.jump(player, t);
        case Action::Stand: return scene.changePosture(player, Posture::Standing);
        case Action::Crouch: return scene.changePosture(player, Posture::Crouching);
        case Action::Prone: return scene.changePosture(player, Posture::Prone);
        case Action::Primary:
        case Action::Charge:
        case Action::Detonator:
            if (!scene.select(player, c.action == Action::Charge ? Scene::Slot::Charge :
                                     c.action == Action::Detonator ? Scene::Slot::Detonator : Scene::Slot::Primary))
                return false;
            rifle.release();
            rifle.reload = rifle.kick = 0;
            break;
        case Action::Use: return scene.useEquipment(t, player, pitch);
        case Action::Mount:
            if (!scene.toggleBowGun(player))
                return false;
            if (!rifle.mounted()) {
                rifle.release();
                passengerPitch = pitch;
                stowed = rifle;
            }
            switchWeapon();
            pitch = rifle.mounted() ? 0. : passengerPitch;
            break;
        case Action::Board:
            if (!(player.carrier ? scene.dismount(player, t) : scene.reboard(player, t)))
                return false;
            if (rifle.mounted())
                switchWeapon();
            break;
        case Action::View: break;
        }
        return true;
    }
};
} // namespace bhd
