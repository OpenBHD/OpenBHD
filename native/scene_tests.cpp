#include "kharq_replay.hpp"
#include "kharq_demolition.hpp"
#include "gameplay.hpp"
#include "hands.hpp"
#include "carriage.hpp"
#include "hud.hpp"
#include "debrief.hpp"
#include "raster.hpp"
#include "scene.hpp"
#include "stair_tests.hpp"
#include "mile_replay.hpp"
#include "last_stand_replay.hpp"
#include "radio_tests.hpp"
#include "radio_replay.hpp"
#include "ladder_tests.hpp"
#include "platform_replay.hpp"
#include "transport_replay.hpp"
#include "harbor_finish.hpp"
#include "arrest_replay.hpp"
#include "alley_replay.hpp"
#include "alley_demolition.hpp"
#include "alley_truck.hpp"
#include "marka_replay.hpp"
#include "valiant_replay.hpp"
#include "generator_door_tests.hpp"
#include "arrest_approach.hpp"
#include "harbor_replay.hpp"
#include "weapon.hpp"
#include <cassert>
#include <iostream>
#include <set>

using namespace bhd;
static constexpr const char *mounts[] = {"h50cal", "ug50cal", "minigun"};

static void sustainedFire(double dt) {
    for (auto name : mounts) {
        Rifle gun(name);
        assert(gun.mounted() && gun.profile.primary == name && gun.ammoText() == "Unlimited");
        assert(gun.profile.interval > 0 && !gun.profile.burst);
        int shots = 0;
        auto fire = [&](double pitch) {
            assert(std::isfinite(pitch) && pitch >= 0 && pitch < 3);
            ++shots;
            return true;
        };
        gun.held = true;
        int ticks = int(60 / dt);
        for (int i = 0; i < ticks; ++i) {
            gun.tick(dt, 0, fire);
            gun.startReload();
            assert(!gun.reload && !gun.magazine && !gun.reserve);
        }
        double expected = 1 + (ticks - 1) * dt / gun.profile.interval;
        assert(std::abs(shots - expected) <= 1.01 && gun.hit > 0);
        int fired = shots;
        gun.release();
        gun.tick(.3, 0, fire);
        assert(shots == fired && !gun.hit);
        gun.pressed = true;
        gun.tick(dt, 0, fire);
        assert(shots == fired + 1);
        gun = Rifle("WPN_CAR15AUTO");
        assert(!gun.mounted() && !gun.held && !gun.pressed && gun.ammoText() == "30/270");
    }
}

static void alignment(const std::filesystem::path &root, const std::string &primary) {
    Hands hands;
    auto file = weaponFile(primary);
    hands.load(root, file);
    auto frame = hands.sample(0, 0, 10);
    WeaponPose pose(primary, 1, 0, 0, 0, 0);
    const auto &profile = weapon::profile(primary);
    if (profile.optic && profile.optic->power == 1) {
        WeaponPose ready(primary, 0, 0, 0, 0, 0);
        double focal = .83 * 768;
        assert(std::abs(focal * ready.center.x / ready.center.z - 125) < 5);
        assert(std::abs(focal * ready.center.y / ready.center.z - 140) < 5);
    }
    Vertex rear{}, front{};
    if (auto i = profile.iron) {
        rear = {i->x * .001, i->y * .001, i->z * .001};
        front = {i->fx * .001, i->fy * .001, i->fz * .001};
    } else {
        auto o = profile.optic;
        rear = {o->x, o->y, o->z};
        front = rear + Vertex{o->ax, o->ay, o->az};
    }
    if (profile.name == "wpn_mp5") {
        WeaponPose ready(primary, 0, 0, 0, 0, 0);
        auto check = [&](Vertex v, double x, double y) {
            auto at = ready.project(v);
            assert(std::abs(512 + 768 * .83 * at.x / at.z - x) < 5);
            assert(std::abs(384 + 768 * .83 * at.y / at.z - y) < 5);
        };
        check(rear, 796, 650);
        check(front, 592, 472);
    }
    auto a = pose.project(rear), b = pose.project(front);
    assert(std::hypot(a.x, a.y) < 1.e-6 && std::hypot(b.x, b.y) < 1.e-6 && b.z > a.z);
    // Compare the projected handedness with the actual retail ready pose.
    auto x = pose.project({1, 0, 0}) - pose.project({});
    auto y = pose.project({0, 1, 0}) - pose.project({});
    auto z = pose.project({0, 0, 1}) - pose.project({});
    assert(dot(cross(x, y), z) < 0);
    auto right = frame.project({0, 1, 0}) - frame.project({});
    assert(right.x < -.85 && y.x < 0);
    bool flash = false;
    for (auto &s : sockets(root, file))
        if (s.name == "mflash01") {
            auto n = pose.project(s.position);
            auto dir = pose.project(s.position + s.direction) - n;
            assert(n.z > a.z && dir.z > .99);
            flash = true;
        }
    assert(flash);
}

static void mountedHud(const std::filesystem::path &root) {
    Mission mission;
    Player player(mission.start);
    Terrain terrain;
    for (auto name : mounts) {
        Rifle gun(name);
        for (auto sound : {gun.profile.sound, gun.profile.loop, gun.profile.tail}) {
            assert(sound);
            auto wav = member(root / gun.profile.archive, sound);
            assert(wav.size() > 44 && !std::memcmp(wav.data(), "RIFF", 4) &&
                   !std::memcmp(wav.data() + 8, "WAVE", 4));
        }
        Hud hud(root / "localres.pff", gun.profile);
        for (auto size : {std::pair{320, 200}, std::pair{1280, 720}}) {
            auto [w, h] = size;
            constexpr uint32_t background = 0x483724;
            std::vector<uint32_t> pixels(std::size_t(w) * h, background);
            hud.draw(pixels.data(), w, h, mission, player, terrain, gun, "");
            bool reticle = false;
            for (int y = h / 2 - 16; y <= h / 2 + 16; ++y)
                for (int x = w / 2 - 16; x <= w / 2 + 16; ++x)
                    reticle |= pixels[w * y + x] != background;
            assert(reticle);
        }
    }
}

static void encounter(const std::filesystem::path &root) {
    Mission m;
    m.code = "BH01";
    m.primary = "WPN_CAR15AUTO";
    Object enemy;
    enemy.id = 9;
    enemy.type = 1696;
    enemy.y = 5;
    enemy.heading = 180;
    enemy.team = 2;
    enemy.attackDistance = 50;
    Object reserve = enemy;
    reserve.id = 10;
    reserve.x = 200;
    m.objects = {enemy, reserve};
    // Scripted kill of a second actor when the first is killed.
    m.events.push_back({{{0, 2, 4, 9, -1, -1, -1, 0}}, {{0, 20, 0, 10, -1, -1, -1, 0}}});
    m.events.push_back({{{0, 2, 6, 9, 51, -1, -1, 0}}, {{0, 5, 1, 7, 1, -1, -1, 0}}});
    Player p(m.start);
    Terrain t;
    t.hasHeight = true;
    t.side = 1;
    t.originY = -1;
    t.sectors = {1};
    t.depths.resize(1024 * 1024);
    // The TS02 camp includes a technical. Rifle damage must reach
    // its group condition through the mesh and respect protection.
    Mission technical;
    technical.code = "BH01";
    technical.primary = m.primary;
    technical.actorStart = 1;
    technical.objects = {{1239, 3160, 0, 9, 0, 180, "G_Jeep", 9}};
    technical.objects.front().team = 2;
    technical.events = {{{{0, 1, 4, 9, -1, -1, -1, 0}}, {{0, 14, 0, 1, -1, -1, -1, 0}}}};
    Terrain flat = t;
    std::fill(flat.depths.begin(), flat.depths.end(), 0);
    Scene trucks;
    Player tester(technical.start);
    trucks.load(root, technical, flat);
    trucks.move(tester, flat, .05, 0, 0, 0);
    for (int shot = 0; shot < 20 && trucks.health(3160) > 0; ++shot) {
        assert(trucks.fire(flat, tester, -5));
        trucks.move(tester, flat, .1, 0, 0, 0);
    }
    assert(!trucks.health(3160) && trucks.missionEvents().completed[0]);
    technical.objects.front().attributes = 1u << 21;
    trucks.load(root, technical, flat);
    trucks.move(tester, flat, .05, 0, 0, 0);
    assert(!trucks.fire(flat, tester, -5) && trucks.health(3160) == 100);
    Scene scene;
    scene.load(root, m, t);
    assert(scene.actorCount() == 2 && scene.health(9) == 40);
    auto step = [&](int n) {
        int shots = 0;
        for (int i = 0; i < n; i++) {
            scene.move(p, t, .05, 0, 0, 0);
            shots += int(scene.shots().size());
        }
        return shots;
    };
    for (int y = -4; y <= -2; y++)
        for (int x = 0; x < 2; x++)
            t.depths.at(t.index(x, y)) = 3 * 256;
    assert(step(80) == 0 && p.health == 100 && !scene.fire(t, p, -5));
    assert(!scene.friendlyInSight(t, p, -5));
    // Reuse the same actor and ridge, changing only allegiance.
    Mission allied = m;
    allied.objects[0].team = 1;
    scene.load(root, allied, t);
    assert(step(1) == 0 && !scene.friendlyInSight(t, p, -5));
    std::fill(t.depths.begin(), t.depths.end(), 0);
    assert(scene.friendlyInSight(t, p, -5));
    assert(!scene.friendlyInSight(t, p, 25));
    assert(scene.fire(t, p, -5) && scene.health(9) == 0);
    assert(scene.missionEvents().result == EventRuntime::Result::RedWin);
    allied.code = "BH00";
    allied.objects[0].type = 1752;
    scene.load(root, allied, t);
    step(1);
    assert(scene.health(9) == 500);
    // The standing pose leans left of the actor origin. Aim at the face,
    // then return to the torso on a fresh copy of the same actor.
    p.heading = 358.05;
    assert(scene.fire(t, p, -.21) && scene.health(9) == 347);
    p.heading = 0;
    scene.load(root, allied, t);
    step(1);
    for (int health : {449, 398, 347, 296, 245, 194, 143, 92, 41, 0}) {
        assert(scene.fire(t, p, -5) && scene.health(9) == health);
        assert(scene.missionEvents().result ==
               (health ? EventRuntime::Result::Running : EventRuntime::Result::RedWin));
    }
    assert(!scene.missionEvents().life.alive(9) && p.alive);
    assert(!scene.fire(t, p, -5));
    allied.code = "BH01";
    allied.legacyAllyProtection = true;
    scene.load(root, allied, t);
    step(1);
    assert(!scene.fire(t, p, -5) && scene.health(9) == 100);
    p.heading = 40;
    assert(!scene.friendlyInSight(t, p, -5));
    p.heading = 0;
    p.alive = false;
    assert(!scene.friendlyInSight(t, p, -5));
    p = Player(m.start);
    scene.load(root, m, t);
    assert(step(1) == 0 && !scene.friendlyInSight(t, p, -5));
    assert(step(120) == 7 && !p.alive && !p.health);
    assert(!scene.fire(t, p, -5) && scene.status.find("F5") != std::string::npos);
    scene.load(root, m, t);
    p = Player(m.start);
    assert(step(1) == 0 && p.health == 100);
    assert(scene.fire(t, p, -5));
    assert(scene.health(9) == 0 && scene.health(10) == 40);
    assert(!step(1) && scene.missionEvents().triggered[1]);
    Mission previous = m;
    previous.legacyDamage = true;
    scene.load(root, previous, t);
    step(1);
    for (int hp : {66, 32, 0}) {
        assert(scene.fire(t, p, -5));
        assert(scene.health(9) == hp && scene.health(10) == 100);
        if (hp > 0) {
            assert(!step(1));
            assert(scene.missionEvents().triggered[1] == (hp == 32));
        }
    }
    assert(step(60) == 0 && p.health == 100 && scene.health(10) == 0);
    assert(!scene.fire(t, p, -5));
    // An RPG uses a swept projectile, not rifle burst damage. There is
    // time to break contact after launch, and the terrain still intercepts it.
    m.objects[0].type = 1698;
    m.objects[0].y = 15;
    // Isolate interception from default launcher dispersion. MED's
    // accuracy order ensures the uncovered control is a direct shot.
    m.events.push_back({{}, {{0, 21, 8, 9, 100, -1, -1, 0}}});
    for (bool cover : {false, true}) {
        scene.load(root, m, t);
        p = Player(m.start);
        int launch = 0, blast = 0;
        for (int tick = 1; tick <= 100 && p.alive && !blast; ++tick) {
            scene.move(p, t, .05, 0, 0, 0);
            for (const auto &report : scene.shots()) {
                if (report.type == 1698) {
                    assert(!launch && p.health == 100);
                    launch = tick;
                    if (cover)
                        for (int y = -10; y <= -6; ++y)
                            for (int x = -2; x <= 2; ++x)
                                t.depths.at(t.index(x, y)) = 3 * 256;
                }
                if (report.type == -1)
                    blast = tick;
            }
        }
        assert(launch >= 33 && launch <= 49 && blast > launch);
        if (!cover)
            assert(blast - launch == 6);
        assert(cover ? p.health == 100 : !p.alive);
        std::fill(t.depths.begin(), t.depths.end(), 0);
    }
    m.objects[0] = enemy;
    // The WAC kill arrives after the BMS tick. No input or further combat
    // while the delayed loss and its closing dialogue are still scheduled.
    m.script = "if never then\nkillssn(10000)\nendif";
    m.events = {
        {{{0, 2, 4, 10000, -1, -1, -1, 0}},
         {{0, 9, 0, -1, -1, -1, -1, 0}, {0, 7, 0, 2, 0, -1, -1, 0}, {0, 7, 0, 1, 1, -1, -1, 0}},
         0,
         0,
         4194304}};
    p = Player(m.start);
    scene.load(root, m, t);
    assert(!step(1) && !p.alive && !p.health && scene.voices().empty());
    {
        Debrief loss(root, false, true);
        const Player before = p;
        auto frame = [&](double age) {
            std::vector<uint32_t> image(320 * 240);
            assert(loss.closing(scene, t, m, age, 320, 240, image.data(), &p));
            return image;
        };
        auto kneeling = frame(1.5), fallen = frame(3.8), fade = frame(4.49);
        assert(kneeling != fallen && fallen == frame(3.8));
        for (int i = 0; i < 320 * 240; ++i) {
            if (i < 320 * 30 || i >= 320 * 210)
                assert(!kneeling[i] && !fallen[i] && !fade[i]);
            else
                assert((fade[i] & 0xf0f0f0) == 0xf0f0f0);
        }
        assert(!loss.closing(scene, t, m, 4.5, 320, 240, fade.data(), &p));
        assert(p.x == before.x && p.y == before.y && p.z == before.z &&
               p.heading == before.heading && !p.alive && p.carrier == before.carrier);
    }
    assert(!step(19) && scene.missionEvents().result == EventRuntime::Result::Running);
    assert(!step(1) && scene.missionEvents().result == EventRuntime::Result::RedWin);
    assert(scene.voices().size() == 1 && scene.voices()[0].sound == "cmda520.wav");
    assert(!step(1) && scene.voices().empty());
    std::cout << "Terrain occlusion, live mesh hits, death, script and restart passed" << std::endl;
}

static void squadClearance(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    for (int tick = 0; tick < 80; ++tick)
        scene.move(p, t, .05, 0, 0, 0);
    for (const auto &o : scene.positions()) {
        if (o.id == 634)
            assert(o.x < p.x - 1);
        if (o.id == 633 || o.id == 635)
            assert(o.x > p.x + 1);
    }
    double start = p.y;
    for (int tick = 0; tick < 60; ++tick)
        scene.move(p, t, .05, 1, 0, 0);
    assert(p.alive && p.y > start + 14 && p.y <= start + 15.01);
    for (auto pose : {Posture::Crouching, Posture::Prone}) {
        assert(scene.changePosture(p, pose));
        for (int tick = 0; tick < 10; ++tick)
            scene.move(p, t, .05, 0, 0, 0);
        assert(p.eyeHeight() == Player::height(pose) && !scene.jump(p, t));
        assert(scene.changePosture(p, pose));
        for (int tick = 0; tick < 10; ++tick)
            scene.move(p, t, .05, 0, 0, 0);
        assert(p.posture == Posture::Standing && p.eyeHeight() == 1.68);
    }
    assert(scene.jump(p, t));
    assert(!scene.changePosture(p, Posture::Prone));
}

static void rollAgainstWall(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    for (int tick = 0; tick < 80; ++tick)
        scene.move(p, t, .05, 0, 0, 0);
    for (int tick = 0; tick < 30; ++tick)
        scene.move(p, t, .05, 1, 0, 0);
    // Strafe to the shuttered building on the right in Radio Aidid.
    for (int tick = 0; tick < 50; ++tick)
        scene.move(p, t, .05, 0, 1, 0);
    double x = p.x;
    assert(std::abs(x - 270.88) < .05);
    for (int tick = 0; tick < 35; ++tick)
        scene.move(p, t, .05, 0, 0, 0, 0, 1);
    assert(p.x == x && scene.changePosture(p, Posture::Prone));
    for (int tick = 0; tick < 30; ++tick)
        scene.move(p, t, .05, 0, 0, 0);
    for (int tick = 0; tick < 20; ++tick)
        scene.move(p, t, .05, 0, 0, 0, 0, 1);
    assert(p.x == x && p.alive);
}

static void proneRoll(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    for (int tick = 0; tick < 80; ++tick)
        scene.move(p, t, .05, 0, 0, 0);
    double x = p.x, y = p.y;
    for (int tick = 0; tick < 32; ++tick)
        scene.move(p, t, .05, 0, 0, 0, 0, -1);
    assert(p.x == x && p.y == y);
    assert(scene.changePosture(p, Posture::Prone));
    for (int tick = 0; tick < 32; ++tick)
        scene.move(p, t, .05, 0, 0, 0);
    scene.move(p, t, .05, 0, 0, 0, 0, -1);
    assert(!scene.changePosture(p, Posture::Standing));
    for (int tick = 1; tick < 20; ++tick)
        scene.move(p, t, .05, 0, 0, 0);
    assert(std::abs(p.x - x + 1.8) < .01 && std::abs(p.y - y) < .01);
    for (int tick = 0; tick < 40; ++tick)
        scene.move(p, t, .05, 0, 0, 0, 0, 1);
    assert(std::abs(p.x - x - 1.8) < .01 && std::abs(p.y - y) < .01);
    assert(scene.changePosture(p, Posture::Standing));
}
static void convoyGunners(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    p.heading = 269;
    auto find = [&](const auto &all, int id) -> const Object & {
        auto obj = std::find_if(all.begin(), all.end(), [&](auto &o) { return o.id == id; });
        assert(obj != all.end());
        return *obj;
    };
    bool traversed = false;
    // Allow the unescorted convoy to encounter more than one launcher
    // cycle. Observe the first loss without advancing through the debrief.
    const auto &loss = scene.missionEvents();
    for (int tick = 0; tick < 650 && loss.result == EventRuntime::Result::Running; ++tick)
        scene.move(p, t, .1, tick < 4, 0, 0);
    assert(p.alive && loss.result == EventRuntime::Result::RedWin && loss.triggered[34] &&
           loss.triggered[36] && !scene.health(171) && !scene.health(1));
    for (const auto &v : scene.world()->objects)
        if (scene.positions()[v.object].id == 171 || scene.positions()[v.object].id == 1)
            assert(!v.visible);

    Scene escort;
    escort.load(root, m, t);
    p = Player(m.start);
    Rifle rifle(m.primary);
    qa::Mile controller(m, escort);
    const auto &events = escort.missionEvents();
    for (int tick = 0; tick <= 4500 && p.alive && events.result == EventRuntime::Result::Running;
         ++tick) {
        controller.step(tick, escort, t, p, rifle);
        auto object = [&](int id) -> const Object & { return find(escort.positions(), id); };
        if (tick == 200) {
            // With no AI path leader the three Blue Players still
            // follow the player down the starting street.
            for (int id : {132, 133, 134}) {
                auto &member = object(id);
                assert(member.alive && std::hypot(member.x - p.x, member.y - p.y) < 10);
            }
        }
        if (tick <= 450) {
            int leader = 171;
            for (int next : {156, 158, 159, 170}) {
                const auto &a = object(leader), &b = object(next);
                assert(std::hypot(a.x - b.x, a.y - b.y) > 8.);
                leader = next;
            }
        }
        for (auto pair : {std::pair{171, 1}, std::pair{170, 2}}) {
            auto &v = object(pair.first);
            auto &gunner = object(pair.second);
            double angle = v.heading * .017453292519943295;
            double x = gunner.x - v.x, y = gunner.y - v.y;
            // Feet follow the rotating UseGun handle, 23 cm behind EWeP01.
            double right = x * std::cos(angle) - y * std::sin(angle) - .02;
            double forward = x * std::sin(angle) + y * std::cos(angle) + .57;
            assert(std::abs(std::hypot(right, forward) - .23) < .015);
            assert(std::abs(gunner.z - v.z - 1.012) < .01);
            traversed |= std::abs(std::remainder(gunner.heading - v.heading, 360.)) > 25;
        }
        if (tick == 450)
            assert(events.triggered[2] && object(171).x < 2560 && object(171).heading < -170);
    }
    assert(traversed && p.alive && events.result == EventRuntime::Result::BlueWin &&
           !events.triggered[34]);
    for (int i : {3, 4, 7, 8, 35, 42, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 57})
        assert(events.triggered.at(i));
    for (int i = 0; i < 3; ++i)
        assert(events.completed[i] && !events.failed[i]);
    for (int id : {171, 156, 158, 159, 170})
        assert(escort.health(id) > 0);
    std::cout << "BH19 escorted convoy home with " << p.health << " health after "
              << controller.rounds << " shots\n";
}

static void powerCut(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    scene.move(p, t, .05, 0, 0, 0);
    auto &e = scene.missionEvents();
    bool radio = m.code == "BH08";
    if (radio) {
        auto a =
            std::find_if(m.areas.begin(), m.areas.end(), [](auto &box) { return box[0] == 21; });
        assert(a != m.areas.end());
        p.x = ((*a)[1] + double((*a)[2])) / 131072.;
        p.y = ((*a)[3] + double((*a)[4])) / 131072.;
        p.z = t.height(p.x, p.y);
        scene.move(p, t, .05, 0, 0, 0);
        assert(e.triggered[97] && e.completed[0] && e.visible[1] && !e.completed[1]);
    }
    auto gen =
        std::find_if(m.objects.begin(), m.objects.end(), [](auto &o) { return o.type == 1048; });
    assert(gen != m.objects.end());
    double d = radio ? 5 : 2.3;
    p.heading = radio ? 45 : 0;
    p.x = gen->x - d * std::sin(p.heading * .017453292519943295);
    p.y = gen->y - d * std::cos(p.heading * .017453292519943295);
    p.z = t.height(p.x, p.y);
    double pitch = std::atan2(gen->z + (radio ? 1. : .8) - p.z - 1.68, d) * 57.2957795;
    int hits = 0;
    while (scene.health(gen->id) > 0 && hits < 10) {
        assert(e.groupZeroOn);
        assert(scene.fire(t, p, pitch));
        scene.move(p, t, .05, 0, 0, 0);
        ++hits;
    }
    assert(hits > 1 && !scene.health(gen->id) && !e.groupZeroOn);
    if (radio)
        assert(e.triggered[105] && e.completed[1] && e.visible[2]);
    else
        assert(e.triggered[11] && !e.life.active(4882));
}

// Place the player briefly inside each trigger. All orders, flight,
// weapon state, arrival tests and WAC variables come from the scene.
static void littleBird(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    auto &events = scene.missionEvents();
    auto &all = scene.positions();
    auto aircraft = std::find_if(all.begin(), all.end(), [](auto &o) { return o.id == 3; });
    assert(aircraft != all.end() && aircraft->type == 1232);
    int salvos = 0, strikes = 0, passes = 0;
    for (int i = 0; i <= 3000; ++i) {
        int area = i == 5 ? 75 : i == 1580 ? 76 : i == 2120 ? 77 : 0;
        if (area) {
            auto a = std::find_if(m.areas.begin(), m.areas.end(),
                                  [&](auto &box) { return box[0] == area; });
            assert(a != m.areas.end());
            p.x = ((*a)[1] + double((*a)[2])) / 131072.;
            p.y = ((*a)[3] + double((*a)[4])) / 131072.;
            p.z = t.height(p.x, p.y);
        } else if (i == 6 || i == 1581 || i == 2121) {
            p.x = m.start.x;
            p.y = m.start.y;
            p.z = m.start.z;
        }
        auto unit = events.life.find(3);
        assert(unit && p.alive);
        bool firing = unit->firing;
        scene.move(p, t, .1, 0, 0, 0);
        if (!i)
            assert(events.triggered[0] && unit->firingAngle == -15 && events.visible[0]);
        if (i == 70)
            assert(!events.triggered[44] && !aircraft->route);
        if (i == 80)
            assert(events.triggered[44] && aircraft->route == 105);
        if (!firing && unit->firing) {
            ++passes;
            assert(events.variables.at(1) == passes);
        }
        for (const auto &shot : scene.shots()) {
            if (shot.type == 1232) {
                assert(firing && shot.id == 3);
                ++salvos;
            } else if (shot.type == -1) {
                ++strikes;
                auto marker = std::find_if(all.begin(), all.end(), [&](auto &o) {
                    return o.type == 6088 && o.waypoint == strikes;
                });
                assert(marker != all.end() && marker->x == shot.x && marker->y == shot.y &&
                       marker->z == shot.z);
            }
        }
    }
    for (int i = 44; i <= 55; ++i)
        assert(events.triggered[i]);
    assert(!events.triggered[56] && events.triggered[57]);
    assert(passes == 4 && strikes == 20 && salvos > 400 && aircraft->route == 107 &&
           aircraft->waypoint == 5);
    assert(aircraft->z > t.height(aircraft->x, aircraft->y) && aircraft->z < 45);
    assert(!events.life.find(3)->firing && events.life.find(3)->land);
}

static void demolition(const std::filesystem::path &root, Mission m, const Terrain &t) {
    assert(m.satchels);
    for (auto &o : m.objects)
        if (o.team == 2)
            o.attributes |= 1;
    Scene scene;
    auto find = [](auto &objects, int id) -> auto & {
        auto it = std::find_if(objects.begin(), objects.end(), [=](auto &o) { return o.id == id; });
        assert(it != objects.end());
        return *it;
    };
    auto &tube = find(m.objects, 3157);
    auto &other = find(m.objects, 3161);
    // Exercise the pickup after a real blast also trips the alert
    // for group 11. The unmodified positions are covered by --detail.
    auto &guard = find(m.objects, 3441);
    auto original = guard;
    guard.x = tube.x;
    guard.y = tube.y + 1;
    guard.z = tube.z;
    Player p(m.start);
    p.x = tube.x + 2;
    p.y = tube.y;
    p.z = tube.z;
    p.heading = -90;
    auto plant = [&]() {
        assert(scene.select(p, Scene::Slot::Detonator));
        assert(!scene.useEquipment(t, p, 0));
        assert(scene.select(p, Scene::Slot::Charge));
        assert(!scene.fire(t, p, 0));
        assert(scene.useEquipment(t, p, -8));
        assert(!scene.useEquipment(t, p, -8) && scene.charges() == 1);
        assert(scene.select(p, Scene::Slot::Detonator));
    };
    auto trigger = [&]() {
        for (int i = 0; i < 14; ++i)
            scene.move(p, t, .05, 0, 0, 0);
        assert(scene.useEquipment(t, p, 0));
        assert(!scene.useEquipment(t, p, 0));
        scene.move(p, t, .05, 0, 0, 0);
    };
    scene.load(root, m, t);
    assert(scene.charges() == 2 && scene.slot() == Scene::Slot::Primary);
    plant();
    p.x += 5;
    trigger();
    auto &e = scene.missionEvents();
    assert(p.alive && !scene.health(3157) && !scene.health(3161));
    for (int i = 1; i < 40; ++i) {
        assert(!e.triggered[22] && !e.triggered[23]);
        scene.move(p, t, .05, 0, 0, 0);
    }
    assert(!e.life.alive(3441) && e.triggered[19]);
    assert(e.triggered[22] && e.triggered[23] && e.completed[3] && e.visible[4]);
    assert(scene.status.find("Mortars have been destroyed.") != std::string::npos);
    assert(scene.status.find("Follow the relief convoy") != std::string::npos);
    for (int id : {12, 13})
        assert(std::count(e.dialogueRequests.begin(), e.dialogueRequests.end(), id) == 1);
    assert(std::count(e.particleRequests.begin(), e.particleRequests.end(), 21) == 1);
    for (int id : {3551, 3552}) {
        auto &heli = find(scene.positions(), id);
        assert(heli.route == (heli.group == 15 ? 38 : 39));
    }
    auto old = find(scene.positions(), 3551);
    for (int i = 0; i < 20; ++i)
        scene.move(p, t, .05, 0, 0, 0);
    auto now = find(scene.positions(), 3551);
    assert(std::hypot(now.x - old.x, now.y - old.y) > 1);
    assert(!scene.useEquipment(t, p, 0));
    // Isolate the building exit and pickup zones. The convoy itself runs
    // on the mission's helicopter, route, waypoint and speed orders.
    auto enter = [&](int id) {
        auto it = std::find_if(m.areas.begin(), m.areas.end(), [&](auto &a) { return a[0] == id; });
        assert(it != m.areas.end());
        p.x = ((*it)[1] + double((*it)[2])) / 131072.;
        p.y = ((*it)[3] + double((*it)[4])) / 131072.;
        p.z = t.height(p.x, p.y);
    };
    enter(50);
    scene.move(p, t, .1, 0, 0, 0);
    assert(e.triggered[12] && !e.life.alive(3204) && find(scene.positions(), 3334).route == 126);
    enter(8);
    int ticks = 31;
    while (ticks < 600 && p.alive && e.result == EventRuntime::Result::Running) {
        scene.move(p, t, .1, 0, 0, 0);
        ++ticks;
    }
    assert(e.triggered[30] && e.triggered[31] && e.triggered[37]);
    assert(scene.waypoint() && scene.waypoint()->model=="Pickup Point");
    assert(p.alive && e.result == EventRuntime::Result::BlueWin && ticks >= 450 && ticks <= 490);
    assert(!e.completed[4] && !e.triggered[33]);
    for (int i = 0; i < 29; ++i)
        scene.move(p, t, .1, 0, 0, 0);
    assert(!e.completed[4]);
    scene.move(p, t, .1, 0, 0, 0);
    assert(e.completed[4] && e.triggered[33] && e.result == EventRuntime::Result::BlueWin);
    assert(std::count(e.completed.begin(), e.completed.end(), true) == 2);
    // Move the second tube outside the blast. The first kill alone
    // must leave the convoy waiting, with the objective still pending.
    guard = original;
    other.x += 40;
    scene.load(root, m, t);
    p = Player(m.start);
    p.x = tube.x + 2;
    p.y = tube.y;
    p.z = tube.z;
    p.heading = -90;
    plant();
    p.x += 5;
    trigger();
    for (int i = 0; i < 45; ++i)
        scene.move(p, t, .05, 0, 0, 0);
    assert(!scene.health(3157) && scene.health(3161) == 100);
    assert(!scene.missionEvents().triggered[22] && !scene.missionEvents().completed[3]);
    // Issue both packs on a fresh load. One click must fire both exactly
    // once, even after temporarily switching back to the primary.
    scene.load(root, m, t);
    p = Player(m.start);
    plant();
    for (int i = 0; i < 15; ++i)
        scene.move(p, t, .05, 0, 0, 0);
    assert(scene.select(p, Scene::Slot::Charge));
    assert(scene.useEquipment(t, p, -15));
    assert(!scene.charges() && scene.slot() == Scene::Slot::Charge);
    assert(scene.select(p, Scene::Slot::Charge));
    assert(scene.select(p, Scene::Slot::Primary));
    assert(scene.select(p, Scene::Slot::Detonator));
    p.x = tube.x + 7;
    p.y = tube.y;
    p.z = tube.z;
    trigger();
    assert(std::count_if(scene.shots().begin(), scene.shots().end(),
                         [](auto &o) { return o.type == -1; }) == 2);
    for (int i = 0; i < 14; ++i)
        scene.move(p, t, .05, 0, 0, 0);
    assert(p.alive && !scene.useEquipment(t, p, 0));
    m.satchels = false;
    scene.load(root, m, t);
    assert(!scene.select(p, Scene::Slot::Charge) && !scene.select(p, Scene::Slot::Detonator));
}

static void mortarOpening(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    const int ticks[] = {40, 80, 140, 240, 380};
    int count = 0;
    for (int tick = 1; tick <= 400; ++tick) {
        scene.move(p, t, .05, 0, 0, 0);
        for (const auto &shot : scene.shots()) {
            if (shot.type != -1)
                continue;
            assert(count < 5 && ticks[count] == tick);
            int area = (count == 0 || count == 2) ? 40 : 41;
            auto box =
                std::find_if(m.areas.begin(), m.areas.end(), [&](auto &a) { return a[0] == area; });
            assert(box != m.areas.end() && contains(*box, shot));
            assert(shot.z >= t.surface(shot.x, shot.y) - .001);
            ++count;
        }
    }
    assert(p.alive && count == 5);
    // Controlled direct hit, separate from the original mission replay.
    auto direct = m;
    auto marker = std::find_if(direct.objects.begin(), direct.objects.end(),
                               [](auto &o) { return o.type == 6088 && o.waypoint == 58; });
    assert(marker != direct.objects.end());
    marker->x = p.x;
    marker->y = p.y;
    marker->z = p.z + 1;
    direct.script = "if never then\nammo2tgt(ammo_grenadefb,58)\n"
                    "ammo2tgt(ammo_grenadesm,58)\nendif";
    int health = p.health;
    scene.load(root, direct, t);
    scene.move(p, t, .05, 0, 0, 0);
    assert(p.alive && p.health == health);
    for (const auto &shot : scene.shots())
        assert(shot.type != -1);
    direct.script = "if never then\nammo2tgt(ammo_largelandmine,58)\nendif";
    scene.load(root, direct, t);
    scene.move(p, t, .05, 0, 0, 0);
    assert(!p.alive && p.health == 0);
}

// Island Villa Assault starts on the starboard minigun. In the retail
// insertion the wheels stay above the sea and S backs away from the gun.
static void islandInsertion(const std::filesystem::path &root, const Mission &m, const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player p(m.start);
    auto &events = scene.missionEvents();
    auto &all = scene.positions();
    auto craft = std::find_if(all.begin(), all.end(), [](auto &o) { return o.id == 2; });
    assert(craft != all.end() && craft->type == 6284);
    for (int tick = 1; tick <= 1320; ++tick) {
        scene.move(p, t, .05, 0, 0, 0);
        assert(p.alive && p.carrier == 2 && p.usingGun && scene.equipped() == "minigun");
        if (tick == 1000)
            assert(events.triggered[0] && events.visible[5] && !events.completed[5] &&
                   !events.visible[3] && !events.triggered[3]);
    }
    assert(events.triggered[3] && events.triggered[4] && events.completed[5] && events.visible[3]);
    assert(std::hypot(craft->x + 173.284, craft->y + 402.747) < .1);
    assert(std::abs(craft->z - t.water - 2.) < .25 && p.z > t.water);
    for (int i = 0; i < 10; ++i)
        scene.move(p, t, .05, -1, 0, 0);
    assert(p.carrier == 2 && !p.usingGun && scene.equipped() == m.primary);
    for (int i = 0; i < 36; ++i) {
        double error = std::remainder(craft->heading + 180 - p.heading, 360.);
        scene.move(p, t, .05, 0, 0, std::clamp(error / 5., -1., 1.));
    }
    assert(std::abs(std::remainder(craft->heading + 180 - p.heading, 360.)) < 1.);
    bool splash = false;
    for (int i = 0; i < 80; ++i) {
        scene.move(p, t, .05, 1, 0, 0);
        splash |= p.waterSound == WaterSound::Entry;
    }
    assert(p.alive && !p.carrier && splash && p.z < t.water);
}

static void fastRopeInsertion(const std::filesystem::path &root, const Mission &m,
                              const Terrain &t) {
    Scene scene;
    scene.load(root, m, t);
    Player player(m.start);
    auto &events = scene.missionEvents();
    std::array<int, 4> team{57, 62, 60, 59};
    auto actor = [&](int ssn) -> const Object & {
        auto &objects = scene.positions();
        auto it =
            std::find_if(objects.begin(), objects.end(), [&](auto &o) { return o.id == ssn; });
        assert(it != objects.end());
        return *it;
    };
    std::array<bool, 4> suspended{};
    for (int tick = 1; tick <= 1600; ++tick) {
        scene.move(player, t, .05, 0, 0, 0);
        if (tick == 900) {
            assert(std::abs(player.heading - 272) < 10);
            assert(scene.status != "Outside mission area");
            assert(events.triggered[15] && !events.triggered[16]);
        }
        for (size_t i = 0; i < team.size(); ++i) {
            auto &o = actor(team[i]);
            if (!events.triggered[16 + 2 * i])
                continue;
            assert(!i || events.triggered[15 + 2 * i]);
            if (o.z > 52 && o.z < 60) {
                suspended[i] = true;
                assert(!events.triggered[17 + 2 * i]);
            }
            if (events.triggered[17 + 2 * i]) {
                assert(suspended[i]);
                assert(o.z > 46.5 && o.z < 48);
            }
        }
    }
    assert(events.triggered[24] && events.triggered[30]);
    for (auto id : team) {
        assert(actor(id).route == (id == 62 ? 0 : 126));
        for (auto other : team)
            if (id != other)
                assert(std::hypot(actor(id).x - actor(other).x, actor(id).y - actor(other).y) >
                       .85);
    }
}
int main(int argc, char **argv) {
    for (double dt : {.005, .016, .033, .05, .1}) {
        sustainedFire(dt);
        Rifle r;
        r.held = true;
        int count = 0;
        auto shot = [&](double) {
            ++count;
            return true;
        };
        for (double time = 0; time < 4; time += dt)
            r.tick(dt, 0, shot);
        assert(count == 30 && r.magazine == 0);
        r.release();
        r.startReload();
        for (double time = 0; time < 2.4; time += dt)
            r.tick(dt, 0, shot);
        assert(r.magazine == 30 && r.reserve == 90 && count == 30);
    }
    Triangle wall{{-1, 2, 0}, {1, 2, 0}, {0, 2, 3}, 0xff0000, -1};
    assert(intersect({0, 0, 1}, {0, 1, 0}, wall) == 2);
    assert(std::isinf(intersect({2, 0, 1}, {0, 1, 0}, wall)));
    std::vector<uint32_t> pixels(320 * 200);
    std::vector<float> depth(pixels.size());
    Raster renderer{320,          200,       160,       100,      pixels.data(),
                    depth.data(), {0, 0, 1}, {1, 0, 0}, {0, 1, 0}};
    renderer.draw(wall);
    auto center = 320 * 100 + 160;
    assert(pixels[center] == wall.color);
    wall.color = 0x00ff00;
    wall.a.y = wall.b.y = wall.c.y = 3;
    renderer.draw(wall);
    assert(pixels[center] == 0xff0000);
    wall.a.y = -1;
    renderer.draw(wall);
    assert(pixels[center] == 0x00ff00);
    if (argc == 1)
        return 0;
    auto root = std::filesystem::path(argv[1]);
    encounter(root);
    mountedHud(root);
    auto weapon = modelMesh(root, "m16_1st.3di");
    assert(weapon.size() > 1434);
    assert(std::any_of(weapon.begin(), weapon.end(), [](auto &tri) { return bool(tri.texture); }));
    int rides = 0, mounts = 0;
    size_t actors = 0;
    size_t count = 0;
    std::set<std::string> primaries;
    for (auto &code : catalog(root)) {
        auto m = load(root, code);
        auto t = loadTerrain(root, m);
        if (code == "BH11")
            fastRopeInsertion(root, m, t);
        if (code == "BH00" || code == "BH08")
            powerCut(root, m, t);
        if (code == "BH08") {
            qa::radio::replay(root, m, t);
            qa::radioDemolition(root, m, t);
            qa::stairwell(root, m, t);
            squadClearance(root, m, t);
            qa::roofAccess(root, m, t);
            proneRoll(root, m, t);
            rollAgainstWall(root, m, t);
        }
        if (code == "BH19") {
            convoyGunners(root, m, t);
            littleBird(root, m, t);
        }
        if (code == "TS02") {
            auto test = campFixture(m);
            Scene insertion;
            insertion.load(root, test, t);
            Player rider(test.start);
            campTransfer(insertion, t, rider, [](auto &&...) {});
        }
        if (code == "TS01") {
            qa::harborFinish(root, m, t);
            qa::harborGround(root, m, t);
            qa::harborCrossing(root, m, t);
            qa::harborCrossing(root, m, t, true);
            qa::harborPickup(root, m, t);
            qa::harborDemolition(root, m, t);
            for (int hz : {10, 20})
                qa::harborInsertion(root, m, t, hz);
        }
        if (code == "BH03" || code == "TS01" || code == "TS11") {
            auto test = m;
            for (auto &o : test.objects)
                if (o.team == 2)
                    o.attributes |= 1;
            Scene insertion;
            insertion.load(root, test, t);
            Player rider(test.start);
            transportInsertion(insertion, t, rider, code, [](auto &&...) {});
        }
        if (code == "TS08") {
            auto test = m;
            for (auto &o : test.objects)
                if (o.team == 2)
                    o.attributes |= 1;
            Scene platform;
            platform.load(root, test, t);
            Player at(test.start);
            Rifle gun(test.primary);
            platformDemolition(platform, test, t, at, gun, [](auto &&...) {});
        }
        if (code == "BH17") {
            qa::generatorDoor(root, m, t);
            qa::valiantGunner(root, m, t);
            qa::valiantRescue(root, m, t);
        }
        if (code == "BH18") {
            qa::lastStand(root, m, t);
            mortarOpening(root, m, t);
            demolition(root, m, t);
        }
        if (code == "BH01")
            qa::markaReplay(root, m, t);
        if (code == "BH04") {
            qa::alleyGunRun(root, m, t);
            qa::alleyDemolition(root, m, t);
            qa::alleyTruck(root, m, t);
            Session convoy;
            qa::alleyConvoy(root, m, t, convoy);
            qa::alleyGarage(m, t, convoy);
        }
        if (code == "TS04") {
            qa::arrestDemolition(root, m, t);
            qa::arrestApproach(root, m, t);
        }
        if (code == "TS05")
            islandInsertion(root, m, t);
        if (code == "TS06") {
            qa::kharqDemolition(root, m, t);
            qa::kharqLanding(root, m, t);
        }
        if (primaries.insert(m.primary).second)
            alignment(root, m.primary);
        Rifle rifle(m.primary);
        assert(rifle.profile.primary == m.primary);
        assert(rifle.magazine + rifle.reserve == rifle.profile.total);
        assert(member(root / rifle.profile.archive, rifle.profile.sound).size() > 44);
        assert(!modelMesh(root, weaponFile(m.primary)).empty());
        Player p(m.start);
        auto world = loadWorld(root, m);
        std::set<int> placements;
        for (auto &tri : world.objects)
            placements.insert(tri.object);
        assert(!placements.empty());
        count += placements.size();
        Scene scene;
        scene.load(root, m, t);
        actors += scene.actorCount();
        assert(scene.actorCount() <= m.objects.size() - m.actorStart);
        scene.move(p, t, .016, 0, 0, 0);
        if (code == "BH11")
            for (int ssn : {57, 59, 60})
                assert(scene.health(ssn) == 175);
        scene.draw(t, p, 0, 1, 320, 200, pixels.data());
        assert(*std::min_element(pixels.begin(), pixels.end()) !=
               *std::max_element(pixels.begin(), pixels.end()));
        auto hip = pixels;
        assert(scene.nightVision == (code == "BH08"));
        if (scene.nightVision) {
            for (auto c : hip)
                assert(c == 0xffffff || (((c >> 8) & 255) > (c & 255) && (c >> 16) == (c & 255)));
            scene.nightVision = false;
            scene.draw(t, p, 0, 1, 320, 200, pixels.data());
            assert(hip != pixels);
            scene.nightVision = true;
        }
        scene.draw(t, p, 0, 1.6, 320, 200, pixels.data());
        assert(hip != pixels);
        if (p.carrier) {
            ++rides;
            assert(!scene.changePosture(p, Posture::Crouching));
            auto obj = std::find_if(scene.positions().begin(), scene.positions().end(),
                                    [&](auto &a) { return a.id == p.carrier; });
            assert(obj != scene.positions().end());
            if (scene.equipped() != m.primary) {
                ++mounts;
                assert(m.start.stance == 2 && Rifle(scene.equipped()).mounted());
            } else
                assert(m.start.stance != 2 || code == "BH11" || code == "BH13" || code == "TS01");
            if (code == "TS01") {
                assert(scene.equipped() == "WPN_G3AUTO");
                assert(Rifle(scene.equipped()).ammoText() == "20/280");
                assert(!scene.toggleBowGun(p));
                assert(!scene.gunPrompt(p, Scene::entryPitch).visible);
                assert(std::abs(p.heading - 60.) < 1.);
            }
            if (code == "TS02" || code == "TS09") {
                assert(std::abs(std::remainder(p.heading - m.start.heading, 360.)) < .01);
                if (code == "TS09") {
                    auto neutral = scene.gunPrompt(p, 0);
                    // The 1024 by 768 reference places the label near (782,560).
                    assert(neutral.visible && std::abs(neutral.x * 768 - 270) < 15 &&
                           std::abs(neutral.y * 768 - 176) < 15);
                }
                // Turn toward the door as in the mouse-driven captures.
                p.heading += code == "TS02" ? 33. : 17.;
                double before = p.heading;
                double pitch = code == "TS02" ? -44. : -22.;
                auto prompt = scene.gunPrompt(p, pitch);
                assert(prompt.visible && prompt.x > .13 && prompt.x < .21 &&
                       std::abs(prompt.y) < .04);
                assert(std::abs(std::remainder(before - obj->heading, 360.) -
                                (code == "TS02" ? 32. : 16.)) < 1.);
                auto away = p;
                away.heading += 180;
                assert(!scene.gunPrompt(away, pitch).visible);
                away = p;
                away.alive = false;
                assert(!scene.gunPrompt(away, pitch).visible);
                away = p;
                away.carrier = 0;
                assert(!scene.gunPrompt(away, pitch).visible);
                assert(scene.toggleBowGun(p) && scene.equipped() == "minigun" && p.usingGun);
                assert(!scene.gunPrompt(p, 0).visible);
                assert(scene.toggleBowGun(p) && scene.equipped() == m.primary && !p.usingGun);
                assert(std::abs(std::remainder(before - p.heading, 360.)) < 1e-6);
                assert(scene.gunPrompt(p, pitch).visible);
            }
            auto offset = [&]() {
                if (obj->type == 1256 || obj->type == 6214) {
                    // A tilted boat's frame is no longer horizontal.
                    const auto &instances = scene.world()->objects;
                    auto hull =
                        std::find_if(instances.begin(), instances.end(), [&](const Instance &v) {
                            return scene.positions()[v.object].id == p.carrier;
                        });
                    assert(hull != instances.end());
                    return hull->local(Vertex{p.x, p.y, p.z} - hull->position);
                }
                double a = obj->heading * .017453292519943295;
                return Vertex{(p.x - obj->x) * cos(a) - (p.y - obj->y) * sin(a), p.z - obj->z,
                              (p.x - obj->x) * sin(a) + (p.y - obj->y) * cos(a)};
            };
            auto local = offset();
            double yaw = p.heading - obj->heading;
            auto start = p;
            for (int i = 0; i < 40; ++i)
                scene.move(p, t, .05, 1, 1, 0);
            auto drift = offset() - local;
            assert(dot(drift, drift) < 1.e-10);
            assert(std::abs(std::remainder(p.heading - obj->heading - yaw, 360.)) < 1.e-6);
            if (code == "TS01" || code == "TS02") {
                assert(std::hypot(p.x - start.x, p.y - start.y) > 10);
                assert(!scene.dismount(p, t));
            }
            if (code == "TS04") {
                // Isolate the approach after the arrest. Start event 46
                // immediately, keeping the aircraft, crew, trees, shooters,
                // downstream events and damage model intact.
                Mission approach = m;
                approach.events.at(46).triggers.clear();
                approach.events[46].delay = 0;
                Scene ambush;
                ambush.load(root, approach, t);
                Player observer(approach.start);
                for (int i = 0; i < 1200 && !ambush.missionEvents().triggered[43]; ++i)
                    ambush.move(observer, t, .05, 0, 0, 0);
                const auto &outcome = ambush.missionEvents();
                assert(outcome.triggered[46] && outcome.triggered[0] && outcome.triggered[43]);
                assert(outcome.completed[1] && !ambush.health(1449));
                assert(scene.actorCount() >= 2);
                auto seat = [&](int id) {
                    auto a = std::find_if(scene.positions().begin(), scene.positions().end(),
                                          [&](const Object &o) { return o.id == id; });
                    assert(a != scene.positions().end());
                    assert(a->team == 1);
                    double rad = obj->heading * .017453292519943295;
                    double x = a->x - obj->x, y = a->y - obj->y;
                    return Vertex{x * cos(rad) - y * sin(rad), a->z - obj->z,
                                  x * sin(rad) + y * cos(rad)};
                };
                auto right = seat(1033), left = seat(1034);
                assert(right.x > .65 && left.x < -.6);
                assert(std::abs(right.y + 1.99) < .03 && std::abs(left.y + 1.99) < .03);
                assert(std::abs(right.z + 1.48) < .05 && std::abs(left.z + 1.49) < .05);
                for (int i = 0; i < 440; ++i)
                    scene.move(p, t, .1, 0, 0, 0);
                auto delta = seat(1033) - right;
                assert(dot(delta, delta) < 1e-9 && std::hypot(p.x - start.x, p.y - start.y) > 8);
            }
            if (code == "BH10" || code == "BH13" || code == "BH14") {
                for (int tick = 40; tick < 80; ++tick)
                    scene.move(p, t, .05, 0, 0, 0);
                double radar = p.heading + (m.reverseNorth ? 180. : 0.);
                double expected = code == "BH10" ? 261 : code == "BH13" ? 25 : 216;
                assert(std::abs(std::remainder(radar - expected, 360.)) < 2);
                if (code == "BH10") {
                    assert(!scene.dismount(p, t) && !scene.toggleBowGun(p));
                    auto teammate = [&](int id) -> const Object & {
                        const auto &positions = scene.positions();
                        auto member = std::find_if(positions.begin(), positions.end(),
                                                   [=](const auto &o) { return o.id == id; });
                        assert(member != positions.end());
                        return *member;
                    };
                    for (int tick = 80; tick < 600; ++tick) {
                        scene.move(p, t, .05, 0, 0, 0);
                        if (tick == 159)
                            assert(std::abs(std::remainder(
                                       teammate(3).heading - obj->heading - 140., 360.)) < .01);
                        if (tick == 420)
                            for (int id : {1, 2, 3}) {
                                auto &member = teammate(id);
                                assert(!member.route && std::abs(member.z - obj->z) < 3);
                            }
                    }
                    for (int e : {4, 5, 6})
                        assert(scene.missionEvents().triggered[e]);
                    for (int id : {1, 2, 3}) {
                        auto &member = teammate(id);
                        assert(member.route == 4 + id && std::abs(member.z - 70.102) < .02);
                    }
                    assert(scene.missionEvents().implemented[10] && !scene.missionEvents().triggered[10]);
                    assert(obj->route == 3 && p.carrier == 50 && p.z > 71 && p.z < 72);
                    assert(scene.toggleBowGun(p) && scene.equipped() == "minigun");
                    assert(scene.toggleBowGun(p) && scene.equipped() == m.primary);
                    assert(std::abs(p.heading - 126.) < 5 && scene.dismount(p, t));
                    // The aircraft blocks the first markers until it lifts off.
                    // Event 7 then replaces the numbered routes with follow.
                    for (int tick = 0; tick < 40; ++tick) {
                        scene.move(p, t, .05, 0, 0, 0);
                        if (tick < 19)
                            assert(!scene.missionEvents().triggered[10] && obj->route == 3);
                    }
                    assert(scene.missionEvents().triggered[10]);
                    for (int id : {1, 2, 3})
                        assert(teammate(id).route == 4 + id && teammate(id).waypoint > 0);
                    for (int tick = 0; tick < 60; ++tick)
                        scene.move(p, t, .05, 0, 0, 0);
                    assert(!p.carrier && p.alive && obj->route == 4);
                    for (int id : {1, 2, 3}) {
                        auto &member = teammate(id);
                        assert(scene.missionEvents().triggered[7] && member.route == 126 &&
                               std::abs(member.z - 70.102) < .02);
                        assert(std::hypot(member.x - obj->x, member.y - obj->y) > 20);
                    }
                    assert(std::abs(p.z - 70.102) < .02);
                }
            }
            if (code == "BH20") {
                assert(p.carrier == 2874 && scene.equipped() == m.primary);
                const auto &objects = scene.positions();
                auto informant = std::find_if(objects.begin(), objects.end(),
                                              [](const auto &o) { return o.id == 2875; });
                assert(informant != objects.end());
                for (int tick = 41; tick <= 1100; ++tick) {
                    scene.move(p, t, .05, 0, 0, 0);
                    if (tick == 400)
                        assert(std::abs(p.heading - 123.) < 6 && obj->route == 24);
                    if (tick == 600)
                        assert(std::abs(p.heading - 175.) < 4 && obj->route == 2);
                    if (tick < 920)
                        assert(std::hypot(informant->x - p.x, informant->y - p.y) < 1.4 &&
                               std::abs(informant->z - p.z) < .02);
                }
                auto &events = scene.missionEvents();
                assert(events.triggered[6] && events.triggered[17] && events.triggered[21]);
                assert(informant->route == 123 && informant->waypoint >= 2);
                assert(std::hypot(informant->x - p.x, informant->y - p.y) > 10);
                assert(std::abs(p.heading - 264.) < 6 && scene.dismount(p, t));
                for (int j = 0; j < 30; ++j)
                    scene.move(p, t, .05, 0, 0, 0);
                assert(!p.carrier && p.alive && std::abs(p.z - 35.) < .03);
            }
            if (code == "BH02") {
                assert(p.carrier == 746 && !scene.dismount(p, t));
                // Retail boat 746 is still moving at tick 2126 (34.29 s).
                for (int i = 0; i < 640; ++i)
                    scene.move(p, t, .05, 0, 0, 0);
                assert(!scene.missionEvents().latched(22) && p.carrier == 746);
                for (int i = 0; i < 60; ++i)
                    scene.move(p, t, .05, 0, 0, 0);
                assert(scene.missionEvents().triggered[22] && scene.dismount(p, t));
                for (int i = 0; i < 30; ++i)
                    scene.move(p, t, .05, 0, 0, 0);
                assert(!p.carrier && p.z > t.water && t.height(p.x, p.y) < t.water);
                assert(std::abs(p.z - 28.71) < .05);
            }
            if (code == "TS10") {
                // The rear FHum50 cannot pass through the player's truck.
                // All three external gunners should follow their own vehicles.
                for (int tick = 41; tick <= 80; ++tick)
                    scene.move(p, t, .05, 0, 0, 0);
                auto at = [&](int id) -> const Object & {
                    auto it = std::find_if(scene.positions().begin(), scene.positions().end(),
                                           [&](auto &o) { return o.id == id; });
                    assert(it != scene.positions().end());
                    return *it;
                };
                assert(std::abs(at(7).y - at(11).y - 15.) < .05);
                assert(std::abs(at(6).y - at(7).y - 17.) < .05);
                for (auto [id, crew] : {std::pair{6, 9}, {5, 8}, {11, 1368}}) {
                    auto &hull = at(id);
                    auto &gunner = at(crew);
                    assert(std::abs(gunner.x - hull.x) < .05);
                    assert(std::abs(gunner.y - hull.y + .81) < .05);
                    assert(std::abs(gunner.z - hull.z - 1.01) < .05);
                }
                assert(scene.friendlyInSight(t, p, 0));
                assert(!scene.friendlyInSight(t, p, 10));
            }
            if (code == "BH06") {
                // Match radar building outlines and the north marker from
                // the level retail Continue camera. The rider never steers.
                assert(p.carrier == 151 && scene.equipped() == "h50cal");
                for (int tick = 41; tick <= 500; ++tick) {
                    scene.move(p, t, .05, 0, 0, 0);
                    if (tick == 80)
                        assert(std::abs(p.y + 480.1) < .9);
                    if (tick == 140)
                        assert(std::abs(p.y + 456.8) < 1.);
                    if (tick == 180)
                        assert(std::abs(p.heading - 29.) < 5);
                    if (tick == 200)
                        assert(std::abs(p.heading - 61.) < 4);
                    if (tick == 240)
                        assert(scene.missionEvents().triggered[8] && obj->route == 5);
                    if (tick == 400)
                        assert(std::abs(p.x + 813.) < 2 && std::abs(p.heading - 93.) < 3);
                }
                assert(p.alive && std::abs(p.heading - 85.) < 4);
            }
            if (code == "BH01") {
                assert(scene.equipped() == "h50cal");
                assert(!scene.dismount(p, t));
                // Retail compass observations for the warehouse, village
                // and pass. Times are measured from the briefing dismissal.
                for (int tick = 41; tick <= 1200; ++tick) {
                    scene.move(p, t, .05, 0, 0, 0);
                    if (tick == 200)
                        assert(std::abs(p.heading - 330) < 2 &&
                               !scene.missionEvents().triggered[6]);
                    if (tick == 240)
                        assert(scene.missionEvents().triggered[6]);
                    if (tick == 600)
                        assert(std::abs(p.heading - 75) < 8 && scene.missionEvents().triggered[11]);
                    if (tick == 700)
                        assert(std::abs(p.heading - 106) < 8);
                }
                assert(p.alive && std::abs(p.heading - 99) < 8 &&
                       scene.missionEvents().triggered[68]);
            }
        } else
            assert(scene.equipped() == m.primary);
        if (code == "BH08") {
            int count = 0;
            for (auto &o : scene.positions())
                if (o.id >= 633 && o.id <= 635) {
                    ++count;
                    assert(std::abs(o.z - t.height(o.x, o.y)) < .02);
                }
            assert(count == 3);
        }
        if (code == "TS08") {
            // Walk off the south side of the actual starting pier.
            p.heading = 180;
            for (int j = 0; j < 5; j++)
                scene.move(p, t, .05, 0, 0, 0);
            assert(scene.jump(p, t) && !scene.jump(p, t));
            bool entry = false, stroke = false;
            for (int j = 0; j < 100; j++) {
                scene.move(p, t, .05, j < 33 ? 1 : 0, 0, 0);
                entry |= p.waterSound == WaterSound::Entry;
                stroke |= p.waterSound == WaterSound::Left || p.waterSound == WaterSound::Right;
            }
            assert(entry && stroke && p.alive && !scene.jump(p, t));
            assert(std::abs(p.z - t.water + 1.37) < .04);
            scene.draw(t, p, -12, 1, 320, 200, pixels.data());
            // Restart on the pier and walk onto the tube. Keep the player
            // aboard through the acceleration and the area 47 exit.
            scene.load(root, m, t);
            p = Player(m.start);
            for (int tick = 0; tick <= 240; tick++) {
                scene.move(p, t, .05, tick > 4 && tick < 26 ? 1 : 0, 0, 0);
                const auto &events = scene.missionEvents();
                if (tick == 5)
                    assert(!p.carrier && !events.triggered[7]);
                if (tick >= 26) {
                    assert(p.carrier == 2438 && events.completed[0] && events.triggered[7]);
                    assert(!events.triggered[133] && !events.failed[6]);
                    if (tick == 120)
                        assert(!events.triggered[8]);
                    if (tick >= 160)
                        assert(events.triggered[8]);
                }
            }
            auto pilot = std::find_if(scene.positions().begin(), scene.positions().end(),
                                      [](const Object &o) { return o.id == 2455; });
            assert(p.x < -110 && pilot != scene.positions().end() &&
                   std::hypot(p.x - pilot->x, p.y - pilot->y) < 5);
            EventRuntime leftBehind(m);
            p.carrier = 0;
            p.x = m.start.x;
            p.y = m.start.y;
            auto units = m.objects;
            for (auto &obj : units)
                if (obj.id == 2438)
                    obj.x = -60;
            EventRuntime::Movement state{units, {}};
            leftBehind.step(.05, p, &state);
            assert(leftBehind.triggered[133] && leftBehind.failed[6]);
            // Approach the bow along the port tube, operate the .50 and
            // verify the authored SSNgun and meride markers in TS08.
            scene.load(root, m, t);
            p = Player(m.start);
            assert(!scene.toggleBowGun(p));
            for (int i = 0; i <= 28; i++) {
                if (i == 25)
                    p.heading = 270;
                scene.move(p, t, .05, i > 4 ? 1 : 0, 0, 0);
            }
            assert(scene.toggleBowGun(p) && p.usingGun && scene.equipped() == "ug50cal");
            for (int k = 0; k < 40; k++)
                scene.move(p, t, .05, 0, 0, 0);
            const auto &vars = scene.missionEvents().variables;
            assert(vars.at(6) == 1 && vars.at(14) == 1);
            scene.fire(t, p, 0);
            scene.draw(t, p, 0, 1, 320, 200, pixels.data());
            assert(scene.toggleBowGun(p) && !p.usingGun && scene.equipped() == m.primary);
            scene.move(p, t, .05, 0, 0, 0);
            assert(p.carrier == 2438);
        }
        if (code == "BH00") {
            int targets = 0;
            for (auto &obj : world.objects)
                if (obj.type == 2151 || obj.type == 2152)
                    ++targets;
            assert(targets == 74);
            // Stand in the same lane as an authored upright target, face its
            // front and test the actual mesh rather than a generated hit box.
            auto target = std::find_if(world.objects.begin(), world.objects.end(),
                                       [](const Instance &o) { return o.type == 2151; });
            assert(target != world.objects.end());
            p.x = target->position.x + target->s * 5;
            p.y = target->position.y + target->c * 5;
            p.z = target->position.z;
            p.heading = m.objects.at(target->object).heading + 180;
            bool hit = false;
            double pitch = 0;
            for (int angle = -15; angle <= 4; ++angle)
                if (scene.fire(t, p, angle)) {
                    hit = true;
                    pitch = angle;
                    break;
                }
            assert(hit);
            assert(!scene.fire(t, p, 40));
            auto original = t.depths;
            int i = int(std::floor(p.x - target->s * 2.5)),
                j = int(std::floor(-p.y + target->c * 2.5));
            for (int y = j; y <= j + 1; ++y)
                for (int x = i; x <= i + 1; ++x) {
                    int index = t.index(x, y);
                    assert(index >= 0);
                    t.depths[index] = 70 * 256;
                }
            assert(!scene.fire(t, p, pitch));
            t.depths = std::move(original);
            assert(scene.fire(t, p, pitch));
        }
        std::cout << code << " placements " << placements.size() << " triangles " << world.triangles
                  << std::endl;
    }
    std::cout << "Characters " << actors << std::endl;
    std::cout << "Rides " << rides << " mounted " << mounts << std::endl;
    assert(rides == 20 && mounts == 8);
    assert(primaries.size() == 11);
    std::cout << "Total placed " << count << std::endl;
}
