// Offscreen regression frames using the same Scene as the Windows client.
#include "briefing.hpp"
#include "hud.hpp"
#include "debrief.hpp"
#include "platform_replay.hpp"
#include "transport_replay.hpp"
#include "scene.hpp"
#include "mile_replay.hpp"
#include "weapon.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>

using namespace bhd;
int main(int argc, char **argv) {
    if (argc < 4) {
        std::cerr
            << "Usage: capture GAME OUT [--classic|--ultrawide|--4k] [--enhanced] [--look "
               "YAW_DELTA PITCH] "
               "[--opening|--sky|--lean|--stances|--watch|--sequence|--trace|--water|--detail] CODE...\n";
        return 2;
    }
    namespace fs = std::filesystem;
    fs::path root = argv[1], out = argv[2];
    fs::create_directories(out);
    bool classic = std::string(argv[3]) == "--classic";
    bool ultra = std::string(argv[3]) == "--ultrawide";
    bool uhd = std::string(argv[3]) == "--4k";
    int first = (classic || ultra || uhd) ? 4 : 3;
    bool enhanced = first < argc && std::string(argv[first]) == "--enhanced";
    if (enhanced)
        ++first;
    double lookYaw = 0, lookPitch = Scene::entryPitch;
    if (first < argc && std::string(argv[first]) == "--look") {
        if (first + 3 >= argc)
            return 2;
        auto angle = [](const char *s, double limit, double &value) {
            char *end = nullptr;
            value = std::strtod(s, &end);
            return end != s && !*end && std::abs(value) <= limit;
        };
        if (!angle(argv[first + 1], 360, lookYaw) || !angle(argv[first + 2], 45, lookPitch))
            return 2;
        first += 3;
    }
    bool lean = first < argc && std::string(argv[first]) == "--lean";
    bool stances = first < argc && std::string(argv[first]) == "--stances";
    bool sky = first < argc && std::string(argv[first]) == "--sky";
    bool opening = sky || (first < argc && std::string(argv[first]) == "--opening");
    bool traceOnly = first < argc && std::string(argv[first]) == "--trace";
    bool sequence = first < argc && std::string(argv[first]) == "--sequence";
    bool watch = sequence || traceOnly || (first < argc && std::string(argv[first]) == "--watch");
    bool water = first < argc && std::string(argv[first]) == "--water";
    bool detail = first < argc && std::string(argv[first]) == "--detail";
    if (lean || stances || opening || watch || water || detail)
        ++first;
    if (first >= argc)
        return 2;
    int w = classic ? 1024 : ultra ? 2560 : uhd ? 3840 : 960;
    int h = classic ? 768 : ultra ? 1080 : uhd ? 2160 : 540;
    std::vector<uint32_t> pixels(w * h);
    for (int i = first; i < argc; ++i) {
        Mission m = load(root, argv[i]);
        m.title = loadBriefing(root, m).title;
        Terrain t = loadTerrain(root, m);
        // Match the retail boundary probe without changing the player,
        // camera, trigger timings or the original archive.
        if (detail && m.code == "BH00")
            for (auto &area : m.areas)
                if (area[7] == 1) {
                    area[1] += 500 * 65536;
                    area[2] += 500 * 65536;
                }
        // A second TS04 run puts the player in range of the river animal.
        if (detail && m.code == "TS04") {
            m.start.x = 394.03;
            m.start.y = -911.538;
            m.start.z = 8;
        }
        Scene scene;
        scene.load(root, m, t, enhanced);
        Player p(m.start);
        Rifle rifle(scene.equipped());
        Hud display(root / "localres.pff", rifle.profile);
        scene.move(p, t, .016, 0, 0, 0);
        p.heading = std::fmod(p.heading + lookYaw + 360., 360.);
        auto write = [&](const std::string &suffix) {
            std::ofstream file(out / (m.code + suffix + ".ppm"), std::ios::binary);
            file << "P6\n" << w << " " << h << "\n255\n";
            for (auto pixel : pixels)
                for (auto shift : {16, 8, 0})
                    file.put(char(pixel >> shift));
            file.close();
            if (!file)
                throw std::runtime_error("Failed to write capture");
        };
        auto results = [&](Scene &source) {
            if (traceOnly)
                return;
            auto &e = source.missionEvents();
            Debrief page(root, e.result == EventRuntime::Result::BlueWin);
            if (page.closing(source, t, m, 2., w, h, pixels.data(), &p))
                write("-closing");
            MissionScore score(m, loadBriefing(root, m), e);
            page.draw(pixels.data(), w, h, score, page.ready());
            write("-results");
        };
        auto frame = [&](Scene &source, const Player &player, Rifle &gun, std::string suffix,
                         bool aim, double pitch, const Player *observer, double observerZoom) {
            if (traceOnly)
                return;
            gun.aim = aim ? 1. : 0.;
            std::vector<uint8_t> mask;
            source.draw(t, observer ? *observer : player, pitch,
                        observer ? observerZoom
                        : aim    ? 1.6
                                 : 1.,
                        w, h, pixels.data(), 0, observer != nullptr, sky ? &mask : nullptr);
            if (sky) {
                if (mask.size() != pixels.size())
                    throw std::runtime_error("Missing world depth mask");
                std::ofstream pgm(out / (m.code + "-sky.pgm"), std::ios::binary);
                pgm << "P5\n" << w << " " << h << "\n255\n";
                pgm.write(reinterpret_cast<const char *>(mask.data()), mask.size());
                pgm.close();
                if (!pgm)
                    throw std::runtime_error("Failed to write world depth mask");
            }
            if (!observer)
                display.draw(pixels.data(), w, h, m, player, t, gun, source.status,
                             &source.positions(), source.waypoint(), source.world(),
                             source.gunPrompt(player, pitch),
                             source.friendlyInSight(t, player, pitch),
                             source.slot() == Scene::Slot::Primary ? -1 : source.charges(),
                             source.slot() == Scene::Slot::Detonator);
            write(suffix);
        };
        auto save = [&](std::string suffix, bool aim, double pitch = 0,
                        const Player *observer = nullptr, double observerZoom = 1.) {
            frame(scene, p, rifle, suffix, aim, pitch, observer, observerZoom);
        };
        if (lean) {
            auto advance = [&](int ticks, int side = 0) {
                for (int j = 0; j < ticks; ++j)
                    scene.move(p, t, .05, 0, 0, 0, lookPitch, side);
            };
            advance(80);
            if (p.carrier || !p.alive)
                throw std::runtime_error("Lean requires a live player on foot");
            save("-upright", false, lookPitch);
            advance(32, -1);
            save("-left", false, lookPitch);
            save("-left-aim", true, lookPitch);
            advance(40);
            advance(32, 1);
            save("-right", false, lookPitch);
            advance(40);
            if (!scene.changePosture(p, Posture::Prone))
                throw std::runtime_error("Cannot roll at this start");
            advance(32);
            auto x = p.x, y = p.y;
            save("-before", false, lookPitch);
            advance(1, -1);
            for (int tick = 2; tick <= 20; ++tick) {
                advance(1);
                if (tick % 5 == 0 || tick == 3)
                    save("-roll-" + std::to_string(tick), false, lookPitch);
            }
            std::cout << m.code << " roll distance " << std::hypot(p.x - x, p.y - y) << std::endl;
            continue;
        }
        if (stances) {
            auto wait = [&](int ticks) {
                for (int j = 0; j < ticks; ++j)
                    scene.move(p, t, .05, 0, 0, 0);
            };
            wait(80);
            save("-stand", false, lookPitch);
            for (auto pose : {Posture::Crouching, Posture::Prone, Posture::Standing}) {
                if (!scene.changePosture(p, pose))
                    throw std::runtime_error("Cannot change stance at this start");
                std::string label = pose == Posture::Prone       ? "-prone"
                                    : pose == Posture::Crouching ? "-crouch"
                                                                 : "-rise";
                wait(3);
                save(label + "-transition", false, lookPitch);
                wait(30);
                save(label, false, lookPitch);
            }
            continue;
        }
        if (opening) {
            // Retail reference frames follow the briefing by roughly four seconds.
            for (int i = 0; i < 80 && p.alive; i++)
                scene.move(p, t, .05, 0, 0, 0);
            save("-opening", false, lookPitch);
            std::cout << m.code << " yaw " << p.heading << " health " << p.health << std::endl;
            continue;
        }
        if (detail && m.code == "BH00") {
            auto info = loadBriefing(root, m);
            for (int tick = 1; tick <= 340; ++tick) {
                scene.move(p, t, .1, 0, 0, 0);
                if (tick == 60 || tick == 210 || tick == 310) {
                    auto slot = tick == 60 ? 0 : tick == 210 ? 1 : 2;
                    auto &text = info.failureMessages[slot];
                    if (text.empty() || scene.status.find(text) == std::string::npos)
                        throw std::runtime_error("Missing range exit warning");
                    save("-warning-" + std::to_string(slot + 1), false);
                }
                if (tick < 340 && scene.missionEvents().result != EventRuntime::Result::Running)
                    throw std::runtime_error("Early range exit");
            }
            MissionScore score(m, info, scene.missionEvents());
            if (scene.missionEvents().result != EventRuntime::Result::BlueWin ||
                score.completed != 8 || score.objectives != 8)
                throw std::runtime_error("Wrong range result");
            results(scene);
            std::cout << "BH00 boundary exit at 34 seconds, eight objectives" << std::endl;
            continue;
        }
        if (detail && (m.code == "BH08" || m.code == "BH19")) {
            if (m.code == "BH19") {
                Scene convoy;
                convoy.load(root, m, t, enhanced);
                Player walker(m.start);
                qa::Mile driver(m, convoy);
                Rifle carbine(m.primary);
                auto &objects = convoy.positions();
                auto truck = std::find_if(objects.begin(), objects.end(),
                                          [](auto &o) { return o.id == 171; });
                if (truck == objects.end())
                    throw std::runtime_error("Missing convoy lead");
                for (int tick = 0; tick <= 4500 && walker.alive; ++tick) {
                    driver.step(tick, convoy, t, walker, carbine);
                    auto result = convoy.missionEvents().result;
                    if (result != EventRuntime::Result::Running) {
                        if (result != EventRuntime::Result::BlueWin)
                            break;
                        // Use this replay's player, magazine and HUD at extraction.
                        frame(convoy, walker, carbine, "-extraction", false, driver.pitch, nullptr,
                              1);
                        results(convoy);
                        std::cout << "BH19 victory at " << (tick + 1) * .1 << " s, health "
                                  << walker.health << ", shots " << driver.rounds << std::endl;
                        break;
                    }
                    if (tick != 0 && tick != 300 && tick != 450)
                        continue;
                    Player photo = walker;
                    photo.carrier = -1;
                    photo.x = truck->x - 4;
                    photo.y = truck->y - 4;
                    photo.z = truck->z + 1.75;
                    photo.heading = 45;
                    frame(convoy, walker, carbine, "-convoy-" + std::to_string(tick), false, -12,
                          &photo, 1.45);
                }
                if (convoy.missionEvents().result != EventRuntime::Result::BlueWin)
                    throw std::runtime_error("BH19 escort failed");
            }
            // Exercise the installed mission at a selected trigger volume.
            int area = m.code == "BH08" ? 21 : 75;
            auto box =
                std::find_if(m.areas.begin(), m.areas.end(), [&](auto &a) { return a[0] == area; });
            if (box == m.areas.end())
                throw std::runtime_error("Missing capture area");
            p.x = ((*box)[1] + double((*box)[2])) / 131072.;
            p.y = ((*box)[3] + double((*box)[4])) / 131072.;
            p.z = t.height(p.x, p.y);
            scene.move(p, t, .05, 0, 0, 0);
            if (m.code == "BH08") {
                auto gen = std::find_if(m.objects.begin(), m.objects.end(),
                                        [](auto &o) { return o.type == 1048; });
                if (gen == m.objects.end())
                    throw std::runtime_error("Missing generator");
                p.heading = 45;
                p.x = gen->x - 5 / std::sqrt(2.);
                p.y = gen->y - 5 / std::sqrt(2.);
                p.z = t.height(p.x, p.y);
                double pitch = std::atan2(gen->z + 1 - p.z - 1.68, 5.) * 57.295779513;
                save("-power", false, pitch);
                for (int n = 0; n < 10 && scene.health(gen->id) > 0; ++n) {
                    scene.fire(t, p, pitch);
                    --rifle.magazine;
                    scene.move(p, t, .1, 0, 0, 0);
                }
                save("-cut", false, pitch);
                for (int n = 0; n < 20; ++n)
                    scene.move(p, t, .1, 0, 0, 0);
                save("-after", false, pitch);
            } else {
                auto &all = scene.positions();
                auto a = std::find_if(all.begin(), all.end(), [](auto &o) { return o.id == 3; });
                if (a == all.end())
                    throw std::runtime_error("Missing Little Bird");
                for (int n = 1; n <= 400 && p.alive; ++n) {
                    scene.move(p, t, .1, 0, 0, 0);
                    if (n != 343 && n != 350 && n != 360 && n != 380 && n != 400)
                        continue;
                    auto camera = p;
                    camera.carrier = -1;
                    camera.x = a->x + 10;
                    camera.y = a->y + 11;
                    camera.z = a->z + 1;
                    camera.heading = 222;
                    save("-flight-" + std::to_string(n), false, -10, &camera, 1.6);
                }
            }
            continue;
        }
        if (detail && m.code == "TS02") {
            // Keep combat enabled. Observe the first turn onto route 4
            // and the same leg one circuit later without player input.
            int passes = 0;
            bool crossing = false;
            for (int tick = 1; tick <= 950; ++tick) {
                scene.move(p, t, .1, 0, 0, 0);
                const auto &all = scene.positions();
                auto ship = std::find_if(all.begin(), all.end(),
                                         [&](auto &o) { return o.id == p.carrier; });
                if (!p.alive || ship == all.end() || ship->id != 1310)
                    throw std::runtime_error("Lost airfield transport");
                bool inbound = ship->route == 4 && ship->waypoint == 1;
                if (inbound && !crossing) {
                    ++passes;
                    std::cout << "TS02 turn " << passes << " at " << tick * .1 << " s\n";
                }
                crossing = inbound;
                if (tick % 10)
                    continue;
                int second = tick / 10;
                std::cout << second << " " << Hud::grid(m, p) << " " << p.heading << " "
                          << p.health << " " << ship->route << " " << ship->waypoint << "\n";
                if (second == 1 || second == 3 || second == 4 || second == 12 || second == 30 ||
                    second == 50 || second == 63 || second == 73 || second == 83 || second == 91)
                    save("-airfield-" + std::to_string(second), false, lookPitch);
            }
            if (passes < 2 || !scene.missionEvents().triggered.at(2))
                throw std::runtime_error("Airfield holding pattern did not repeat");
            auto test = campFixture(m);
            scene.load(root, test, t, enhanced);
            p = Player(test.start);
            campTransfer(scene, t, p, save);
            std::cout << "TS02 controlled radio objective and second landing passed\n";
            continue;
        }
        if (detail && (m.code == "BH03" || m.code == "TS01" || m.code == "TS11")) {
            for (auto &o : m.objects)
                if (o.team == 2)
                    o.attributes |= 1;
            scene.load(root, m, t, enhanced);
            p = Player(m.start);
            transportInsertion(scene, t, p, m.code, save);
            std::cout << m.code << " landed and dismounted" << std::endl;
            continue;
        }
        if (detail && m.code == "TS08") {
            for (auto &o : m.objects)
                if (o.team == 2)
                    o.attributes |= 1;
            scene.load(root, m, t, enhanced);
            p = Player(m.start);
            platformDemolition(scene, m, t, p, rifle, save);
            std::cout << "TS08 three placements and three launchers destroyed\n";
            continue;
        }
        if (detail && m.code == "BH18") {
            auto camera = p;
            camera.carrier = -1;
            for (int tick = 1; tick <= 385 && p.alive; ++tick) {
                scene.move(p, t, .05, 0, 0, 0);
                for (const auto &shot : scene.shots()) {
                    if (shot.type != -1)
                        continue;
                    camera.x = shot.x;
                    camera.y = shot.y + 10;
                    camera.z = shot.z + 6;
                    camera.heading = 180;
                    save("-impact-" + std::to_string(tick), false, -33, &camera);
                }
                if (tick == 44 || tick == 52 || tick == 65)
                    save("-smoke-" + std::to_string(tick), false, -33, &camera);
            }
            // Repeat the controlled retail test from beside the first tube.
            // Blind enemy units to isolate the charge from incoming fire.
            for (auto &o : m.objects)
                if (o.team == 2)
                    o.attributes |= 1;
            scene.load(root, m, t, enhanced);
            p = Player(m.start);
            for (auto &o : m.objects)
                if (o.id == 3157) {
                    p.x = o.x + 2;
                    p.y = o.y;
                    p.z = o.z;
                    p.heading = -90;
                }
            if (!scene.select(p, Scene::Slot::Charge))
                throw std::runtime_error("Missing satchel");
            save("-charge", false, -24);
            if (!scene.useEquipment(t, p, -8))
                throw std::runtime_error("Placement failed");
            p.x += 5;
            scene.select(p, Scene::Slot::Detonator);
            for (int i = 0; i < 14; ++i)
                scene.move(p, t, .05, 0, 0, 0);
            save("-detonator", false, -8);
            if (!scene.useEquipment(t, p, 0))
                throw std::runtime_error("Trigger failed");
            for (int i = 0; i < 60; ++i) {
                scene.move(p, t, .05, 0, 0, 0);
                if (i == 9)
                    save("-blast", false, -8);
            }
            save("-convoy", false, -8);
            if (!scene.missionEvents().completed[3])
                throw std::runtime_error("Mortar objective failed");
            // Controlled pickup-zone replay. The lead vehicle must reach
            // its marker through the original dispatch orders.
            for (const auto &a : m.areas)
                if (a[0] == 8) {
                    p.x = (double(a[1]) + a[2]) / 131072.;
                    p.y = (double(a[3]) + a[4]) / 131072.;
                    p.z = t.height(p.x, p.y);
                    p.heading = 165;
                }
            auto &events = scene.missionEvents();
            int tick = 30;
            while (tick < 600 && p.alive && events.result == EventRuntime::Result::Running) {
                scene.move(p, t, .1, 0, 0, 0);
                ++tick;
                if (tick == 420)
                    save("-pickup", false, -6);
            }
            if (!p.alive || events.result != EventRuntime::Result::BlueWin)
                throw std::runtime_error("Relief convoy extraction failed");
            save("-extracted", false, -6);
            for (int i = 0; i < 32; ++i)
                scene.move(p, t, .1, 0, 0, 0);
            if (!events.completed[4])
                throw std::runtime_error("Missing late convoy credit");
            results(scene);
            std::cout << "BH18 controlled extraction " << tick * .1
                      << " seconds after demolition\n";
            continue;
        }
        if (detail && m.code == "TS05") {
            for (int tick = 1; tick <= 1460 && p.alive; ++tick) {
                double forward = tick <= 1320 ? 0 : tick <= 1330 ? -1 : tick > 1366 ? 1 : 0;
                double turn = 0;
                if (tick > 1330 && tick <= 1366)
                    for (auto &o : scene.positions())
                        if (o.id == p.carrier)
                            turn = std::clamp(
                                std::remainder(o.heading + 180 - p.heading, 360.) / 5., -1., 1.);
                scene.move(p, t, .05, forward, 0, turn);
                if (rifle.mounted() && !p.usingGun) {
                    rifle = Rifle(scene.equipped());
                    display = Hud(root / "localres.pff", rifle.profile);
                }
                if (tick == 1320 || tick == 1330 || tick == 1366 || tick == 1386 || tick == 1420 ||
                    tick == 1460)
                    save("-island-" + std::to_string(tick), false, tick >= 1366 ? -12 : 0);
            }
            std::cout << m.code << " carrier " << p.carrier << " insertion "
                      << scene.missionEvents().triggered.at(4) << std::endl;
            continue;
        }
        if (detail && m.code == "TS06") {
            for (int tick = 1; tick <= 2000 && p.alive; ++tick) {
                double forward = tick > 1200 && tick <= 1300;
                if (tick > 1340 && !p.carrier) {
                    double dx = (tick < 1700 ? -1583.2 : -1581.4) - p.x;
                    double dy = (tick < 1700 ? 1152.6 : 1156.7) - p.y;
                    p.heading = std::atan2(dx, dy) * 57.295779513;
                    forward = std::hypot(dx, dy) > .25;
                }
                scene.move(p, t, .05, forward, 0, 0);
                if (tick % 20)
                    continue;
                int sec = tick / 20;
                for (int at :
                     {5, 47, 49, 50, 55, 57, 58, 60, 61, 62, 63, 65, 76, 85, 86, 87, 90, 100})
                    if (at == sec)
                        save("-transfer-" + std::to_string(sec), false, sec >= 85 ? -12 : 0);
                if (sec == 100) {
                    // Look at the bow gun using the same marker projection as the HUD.
                    double best = 10, angle = 0, yaw = p.heading;
                    for (int i = 0; i < 360; i += 3) {
                        p.heading = i;
                        for (int j = -45; j <= 45; j += 3) {
                            auto marker = scene.gunPrompt(p, j);
                            double distance = std::hypot(marker.x, marker.y);
                            if (marker.visible && marker.fifty && distance < best) {
                                best = distance;
                                angle = j;
                                yaw = i;
                            }
                        }
                    }
                    p.heading = yaw;
                    if (best < 10)
                        save("-transfer-prompt", false, angle);
                }
                if (sec == 100 && scene.toggleBowGun(p)) {
                    rifle = Rifle(scene.equipped());
                    display = Hud(root / "localres.pff", rifle.profile);
                    save("-transfer-gun", false);
                }
            }
            std::cout << m.code << " carrier " << p.carrier << " departure "
                      << scene.missionEvents().triggered.at(9) << std::endl;
            continue;
        }
        if (detail && m.code == "BH11") {
            auto camera = p;
            camera.carrier = -1;
            camera.x = 790.4;
            camera.y = 739;
            camera.z = 55;
            camera.heading = 0;
            for (int tick = 1; tick <= 1500; ++tick) {
                scene.move(p, t, .05, 0, 0, 0);
                if (tick == 600 || tick == 710 || tick == 711 || tick == 715) {
                    // Keep the Little Bird and approaching projectile in frame.
                    auto chase = p;
                    chase.carrier = -1;
                    chase.x += 13;
                    chase.z += 2;
                    chase.heading = 250;
                    save("-pass-" + std::to_string(tick), false, -7, &chase);
                }
                if (tick == 900)
                    save("-approach", false);
                if (tick == 1040 || tick == 1080 || tick == 1140 || tick == 1320 || tick == 1500)
                    save("-roof-" + std::to_string(tick / 20), false, tick >= 1320 ? -38 : 0,
                         &camera, tick >= 1320 ? 2.0 : 1.);
            }
            continue;
        }
        if (detail && m.code == "TS04") {
            for (int step = 0; step < 10; ++step)
                scene.move(p, t, .05, 0, 0, 0);
            auto camera = p;
            camera.carrier = -1;
            camera.x = 398.142;
            camera.y = -909.927;
            camera.z = 9.05 - 1.68;
            camera.heading = 226;
            save("-croc", false, -7.22, &camera, 1.85);
            continue;
        }
        if (detail && (m.code == "TS07" || m.code == "BH13")) {
            auto camera = p;
            camera.carrier = -1;
            if (m.code == "TS07") {
                camera.heading = 318;
                save("-briefing", false, -7, &camera, 2.6);
            } else {
                camera.heading += 50;
                camera.z -= 1.05;
                save("-seat", false, -5, &camera, 1.6);
            }
        }
        save("-hip", false, lookPitch);
        save("-aim", true, lookPitch);
        if (water && m.code == "TS01") {
            for (int i = 0; i < 40; i++)
                scene.move(p, t, .05, 0, 0, 0);
            auto camera = p;
            camera.x -= 26;
            camera.z += 8;
            camera.heading = 90;
            save("-wash", false, -31, &camera);
        }
        if (water && m.code == "BH02") {
            for (int i = 0; i < 110; i++)
                scene.move(p, t, .05, 0, 0, 0);
            auto &state = scene.positions();
            auto boat = std::find_if(state.begin(), state.end(),
                                     [&](auto &o) { return p.carrier && o.id == p.carrier; });
            if (boat == state.end())
                throw std::runtime_error("No carrier at BH02 start");
            auto camera = p;
            double yaw = boat->heading * .017453292519943295;
            camera.x = boat->x - 17 * std::sin(yaw) + 9 * std::cos(yaw);
            camera.y = boat->y - 17 * std::cos(yaw) - 9 * std::sin(yaw);
            camera.z = t.water + 6;
            camera.heading = boat->heading - 33;
            save("-wake", false, -29, &camera);
        }
        if (water && m.code == "TS08") {
            for (int i = 0; i < 5; i++)
                scene.move(p, t, .05, 0, 0, 0);
            p.heading = 180;
            if (!scene.jump(p, t))
                throw std::runtime_error("Cannot jump off pier");
            for (int i = 0; i < 100; i++) {
                scene.move(p, t, .05, i < 59 ? 1 : 0, 0, 0);
                if (i == 29) {
                    auto camera = p;
                    camera.x -= 3;
                    camera.z = t.water - .35;
                    camera.heading = 90;
                    save("-spray", false, -16, &camera);
                }
                if (i == 35)
                    save("-immersed", false, -13);
                if (i == 26)
                    save("-splash", false, -16);
                if (i == 48)
                    save("-stroke", false, -21);
            }
            save("-afloat", false, -8);
            p = Player(m.start);
            scene.load(root, m, t);
            for (int tick = 0; tick <= 28; tick++) {
                if (tick == 25)
                    p.heading = 270;
                scene.move(p, t, .05, tick > 4 ? 1 : 0, 0, 0);
            }
            save("-bow", false, -8);
            if (!scene.toggleBowGun(p))
                throw std::runtime_error("Cannot reach RHIB bow gun");
            for (int tick = 0; tick < 200; tick++)
                scene.move(p, t, .05, 0, 0, 0);
            rifle = Rifle(scene.equipped());
            display = Hud(root / "localres.pff", rifle.profile);
            save("-mounted", false, 0);
            if (!scene.toggleBowGun(p))
                throw std::runtime_error("Cannot release RHIB gun");
            rifle = Rifle(scene.equipped());
            display = Hud(root / "localres.pff", rifle.profile);
            save("-aboard", false, -6);
        }
        if (watch) {
            int shots = 0, tick = 0;
            bool hurt = false;
            std::ofstream log(out / (m.code + "-timeline.tsv"));
            log << "ms\tkind\tvalue\n";
            const auto &events = scene.missionEvents();
            std::vector<bool> seen(events.triggered.size());
            std::array<bool, 8> complete{}, failed{};
            std::string status;
            auto record = [&](int ms) {
                for (size_t n = 0; n < seen.size(); ++n)
                    if (events.triggered[n] && !seen[n]) {
                        seen[n] = true;
                        log << ms << "\tevent\t" << n << '\n';
                    }
                for (size_t n = 0; n < complete.size(); ++n) {
                    if (events.completed[n] && !complete[n])
                        log << ms << "\tcompleted\t" << n + 1 << '\n';
                    if (events.failed[n] && !failed[n])
                        log << ms << "\tfailed\t" << n + 1 << '\n';
                }
                complete = events.completed;
                failed = events.failed;
                for (const auto &shot : scene.shots()) {
                    if (shot.type == 1698)
                        log << ms << "\trocket\t" << shot.id << '\n';
                    if (shot.type == -1)
                        log << ms << "\tblast\t" << shot.x << " " << shot.y << " " << shot.z
                            << '\n';
                }
                for (const auto &voice : scene.voices())
                    log << ms << '\t' << voice.command << '\t' << voice.sound << '\n';
                if (status != scene.status) {
                    status = scene.status;
                    auto line = status;
                    for (auto &c : line)
                        if (c == '\t' || c == '\r' || c == '\n')
                            c = ' ';
                    log << ms << "\tstatus\t" << line << '\n';
                }
            };
            record(16);
            const int ticks = sequence ? 2000 : 1200;
            for (; tick < ticks && p.alive && events.result == EventRuntime::Result::Running;
                 ++tick) {
                scene.move(p, t, .05, 0, 0, 0);
                record(16 + (tick + 1) * 50);
                if (sequence && (tick + 1) % 20 == 0) {
                    int second = (tick + 1) / 20;
                    log << 16 + second * 1000 << "\tposition\t" << p.x << " " << p.y << " " << p.z
                        << " " << p.heading << " " << p.health << '\n';
                    // Keep the launch and first turn at one-second intervals.
                    if (second % 5 == 0 || (second >= 2 && second <= 12) || second == 18)
                        save("-" + std::to_string(second + 1000).substr(1), false, lookPitch);
                }
                if (!shots && !scene.shots().empty())
                    save("-fire", false, sequence ? lookPitch : 0.);
                // Impact sounds share the mixer queue with weapon reports.
                shots += int(std::count_if(scene.shots().begin(), scene.shots().end(),
                                           [](const auto &o) { return o.type != -1; }));
                if (!hurt && p.health < 100) {
                    save("-hit", false, sequence ? lookPitch : 0.);
                    hurt = true;
                }
            }
            log << 16 + tick * 50 << "\tstop\t"
                << (!p.alive                                         ? "death"
                    : events.result == EventRuntime::Result::Running ? "timeout"
                    : events.result == EventRuntime::Result::BlueWin ? "win"
                                                                     : "loss")
                << '\n';
            log.close();
            if (!log)
                throw std::runtime_error("Failed to write timeline");
            save(!p.alive                    ? "-dead"
                 : !sequence && tick == 1200 ? "-minute"
                                             : "-end",
                 false, sequence ? lookPitch : 0.);
            if (!p.alive || events.result != EventRuntime::Result::Running)
                results(scene);
            std::cout << m.code << " time " << tick * .05 << " shots " << shots << " health "
                      << p.health << std::endl;
        }
        std::cout << m.code << " " << scene.equipped() << " " << p.carrier << " actors "
                  << scene.actorCount() << " yaw " << p.heading << std::endl;
    }
}
