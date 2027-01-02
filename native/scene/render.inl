#include <chrono>
namespace bhd {
inline Player Scene::Data::camera(Player p) const {
    if (!ride.active() && lean != 0) {
        auto ahead = facing(p.heading);
        p.x += ahead.y * lean * .55;
        p.y -= ahead.x * lean * .55;
    }
    if (ride.active()) {
        auto pos = ride.eye(world.objects.at(ride.index), p);
        p.x = pos.x;
        p.y = pos.y;
        p.z = pos.z - 1.68;
        p.carrier = ride.ssn;
    }
    return p;
}

inline void Scene::Data::shake(Player &camera, double &pitch) const {
    if (wac.quakeSeconds <= 0)
        return;
    double strength = std::min(1., wac.quakeSeconds * 4);
    camera.heading += strength * (.22 * std::sin(elapsed * 41) + .11 * std::sin(elapsed * 17));
    pitch += strength * (.32 * std::sin(elapsed * 49) + .16 * std::sin(elapsed * 23));
}

void Scene::draw(const Terrain &t, const Player &p, double pitch, double zoom, int w, int h,
                 uint32_t *pixels, double reload, bool observer, std::vector<uint8_t> *skyMask,
                 DrawTimes *profile, bool magnifyNight, MeshSink *meshes, bool clearPreview,
                 double deathAge) {
    if (!data || w <= 0 || h <= 0)
        return;
    using Clock = std::chrono::steady_clock;
    Clock::time_point previous{};
    if (profile) {
        *profile = {};
        previous = Clock::now();
    }
    auto mark = [&](double DrawTimes::*pass) {
        if (profile) {
            auto now = Clock::now();
            profile->*pass = std::chrono::duration<double, std::milli>(now - previous).count();
            previous = now;
        }
    };
    auto &d = *data;
    d.poseTeam();
    // Keep the shared simulation and the wire digest on the last completed
    // route tick. Move the camera, vehicle and occupants together only while
    // rasterizing. Restore every position even if rendering throws.
    struct RenderTranslations {
        std::vector<std::pair<Instance *, Vertex>> saved;
        void shift(Instance &obj, Vertex offset) {
            saved.emplace_back(&obj, obj.position);
            obj.position = obj.position + offset;
        }
        ~RenderTranslations() {
            for (auto it = saved.rbegin(); it != saved.rend(); ++it)
                it->first->position = it->second;
        }
    } translations;
    if (!d.team.empty()) {
        std::map<int, Vertex> offsets;
        for (auto index : d.dynamic) {
            auto &obj = d.world.objects[index];
            if (obj.object < 0 || size_t(obj.object) >= d.routes.objects.size()) continue;
            auto delta = d.routes.presentationOffset(obj.object);
            Vertex shift{delta[0], delta[1], delta[2]};
            if (dot(shift, shift) < 1.e-14) continue;
            if (int id = d.routes.objects[obj.object].id; id > 0) offsets.emplace(id, shift);
            translations.shift(obj, shift);
        }
        if (!offsets.empty()) {
            for (auto &obj : d.world.objects) {
                if (obj.object < 0 || size_t(obj.object) >= d.routes.objects.size() ||
                    size_t(obj.object) < d.actorStart || d.routes.controls(obj.object)) continue;
                auto seat = d.routes.passengers.find(d.routes.objects[obj.object].id);
                if (seat == d.routes.passengers.end()) continue;
                auto it = offsets.find(seat->second);
                if (it != offsets.end()) translations.shift(obj, it->second);
            }
            for (size_t i = 0; i < d.team.size(); ++i) {
                if (i == d.current) continue;
                auto it = offsets.find(d.events.members[i]->carrier);
                if (it != offsets.end()) translations.shift(d.team[i].body, it->second);
            }
        }
    }
    d.depth.assign(size_t(w) * h, 0);
    Player camera = observer ? p : d.camera(p);
    const bool death = observer && !p.alive && d.team.empty() && deathAge >= 0;
    if (death) d.deathView(t, camera, pitch, deathAge);
    if (!camera.carrier && t.water > 0 && camera.z < t.water)
        camera.carrier = -1;
    if (!observer)
        d.shake(camera, pitch);
    auto f = facing(camera.heading);
    double aim = std::clamp((zoom - 1) / .6, 0., 1.);
    WeaponPose pose(d.primary, aim, 0, (1 - aim) * d.stride, d.gait, d.kick);
    // The editor can inspect distant geometry without changing WAC or AI visibility.
    auto weather = d.wac.weather;
    if (clearPreview && weather.fogDistance > 0)
        weather.fogDistance = std::max(weather.fogDistance, 1100.);
    Lighting light(weather);
    if (d.enhanced)
        d.smooth.prepare(d.world, eye(camera, t));
    d.shadows.build(d.world, eye(camera, t), weather, d.evening);
    auto upright = [&](int width, int height, double focal, uint32_t *out, float *depth) {
        double horizon = height * .5 + focal * std::tan(pitch * degree);
        mark(&DrawTimes::setup);
        auto wet = d.water.begin(t.water, width, height);
        groundFrame(t, camera, width, height, out, horizon, focal, depth, weather, &d.sky,
                    d.elapsed, wet, false, &d.shadows, d.enhanced, meshes);
        mark(&DrawTimes::ground);
        Raster raster{width, height, focal, horizon, out, depth, eye(camera, t), {f.y, -f.x, 0}, f};
        raster.lighting = &light;
        raster.pending = meshes;
        raster.sun = raster.direction(unitNormal({d.evening ? -1.12 : .65, -.42, 1}));
        raster.sunlight =
            std::clamp((weather.sun[0] + weather.sun[1] + weather.sun[2]) / 670. *
                           (weather.sunIntensity < 0 ? 1. : weather.sunIntensity * .01),
                       0., 1.);
        auto geometry = [&](Raster &target) {
            auto submitWorld = [&](int first, int last) {
                auto pass = target;
                pass.sink = meshes;
                pass.sun = raster.sun;
                pass.sunlight = raster.sunlight;
                pass.leftBound = first;
                pass.rightBound = last;
                double left = (first - pass.w * .5) / pass.focal,
                       right = (last - pass.w * .5) / pass.focal;
                double nl = std::hypot(1., left), nr = std::hypot(1., right);

                const double upper = -pass.horizon / pass.focal;
                const double lower = (pass.h - pass.horizon) / pass.focal;
                const double nu = std::hypot(1., upper), nd = std::hypot(1., lower);
                for (const auto &obj : d.world.objects) {
                    if (!obj.visible)
                        continue;
                    Vertex c = pass.camera(obj.position);
                    double radius = obj.visual ? obj.visualRadius : obj.radius;
                    if (c.z + radius < .035 || c.z - radius > 1250 ||
                        c.x - left * c.z < -radius * nl || c.x - right * c.z > radius * nr ||
                        c.y - upper * c.z < -radius * nu || c.y - lower * c.z > radius * nd ||
                        obj.position.z + radius < pass.clipHeight ||
                        std::abs(c.x) > radius + (c.z + radius) * pass.w * .5 / pass.focal)
                        continue;
                    if (obj.type == 1255 || ((obj.type == 6207 || obj.type == 6284) &&
                         !(obj.object == d.routes.carrier && d.ride.hasMinigun())) ||
                        (armedHumvee(obj.type) &&
                         (observer || obj.object != d.routes.carrier || !d.ride.armed()))) {
                        double heading =
                            d.routes.objects[obj.object].heading + (obj.type == 6284 ? 90 : 0);
                        for (auto [i, seat] : d.gunners)
                            if (&d.world.objects[seat] == &obj)
                                heading = d.routes.objects[i].heading;
                        d.emplacements.draw(pass, obj, heading);
                    }
                    if (obj.object == d.routes.carrier && d.ride.hasMinigun())
                        d.ride.externalMinigun(obj, pass, d.gun);
                    if ((obj.type == 6214 || obj.type == 6324) &&
                        (observer || obj.object != d.routes.carrier || !d.ride.armed())) {
                        auto point = [&](Vertex v) {
                            return pass.camera(obj.point(d.socket + v));
                        };
                        for (const auto &tri : d.bow)
                            pass.triangle(point(tri.a), point(tri.b), point(tri.c), tri);
                    }
                    if (target.pending && target.clipHeight > target.eye.z &&
                        !obj.animated() && !obj.curvature &&
                        !d.water.coverage.visible(target, c, radius))
                        continue;
                    pass.instance = &obj;
                    const auto &mesh =
                        obj.visual ? *obj.visual : obj.curvature
                            ? d.smooth.mesh(obj)
                            : d.rigid.mesh(obj,
                                           d.enhanced && c.z < 28 ? std::sqrt(dot(c, c)) : 29.);
                    for (const auto &tri : mesh) {
                        if (tri.vehicleGlass && !observer && obj.object == d.routes.carrier)
                            continue;
                        pass.triangle(pass.camera(obj.point(tri.a, tri)),
                                      pass.camera(obj.point(tri.b, tri)),
                                      pass.camera(obj.point(tri.c, tri)), tri);
                    }
                    pass.instance = nullptr;
                }
                for (size_t i = 0; i < (death ? 1 : d.team.size()); ++i) {
                    const auto &obj = death ? d.casualty : d.team[i].body;
                    if ((!death && i == d.current) || !obj.visible || !obj.mesh)
                        continue;
                    pass.instance = &obj;
                    for (const auto &tri : *obj.mesh)
                        pass.triangle(pass.camera(obj.point(tri.a)), pass.camera(obj.point(tri.b)),
                                      pass.camera(obj.point(tri.c)), tri);
                    pass.instance = nullptr;
                }
                for (auto at : d.planted) {
                    auto pos = [&](Vertex v) {
                        return pass.camera(at + Vertex{v.x, v.y - .11, v.z});
                    };
                    for (const auto &tri : d.pack)
                        pass.triangle(pos(tri.a), pos(tri.b), pos(tri.c), tri);
                }
                for (const auto &[id, line] : d.lines)
                    if (line.fraction > 0)
                        d.cable.draw(pass, FastRope::anchor(d.world.objects[line.instance]),
                                     line.top - Vertex{0, 0, line.drop * line.fraction},
                                     d.elapsed);
                d.grass.draw(t, pass, d.enhanced);
            };
            if (meshes) {
                // Submit once per camera. Replaying each CPU strip would
                // duplicate triangles along every strip boundary.
                submitWorld(0, target.w);
                auto frame = target;
                frame.sun = raster.sun;
                frame.sunlight = raster.sunlight;
                meshes->flush(frame);
            } else {
                RenderPool::instance().split(target.w, std::max(64, (target.w + 11) / 12), submitWorld);
            }
            if (meshes && target.pixels != out && !target.pending) meshes->resolve();
            d.lamps.draw(target, d.events.groupZeroOn);
            if (meshes) meshes->finishEffects();
        };
        geometry(raster);
        mark(&DrawTimes::geometry);
        if (d.enhanced) {
            if (!meshes || !meshes->shade(raster))
                ambientOcclusion(raster);
            mark(&DrawTimes::occlusion);
        }
        d.water.draw(t, camera, raster, weather, d.sky, d.elapsed, geometry);
        if (raster.eye.z > t.water)
            d.water.current.spray(raster);
        mark(&DrawTimes::water);
        d.fires.draw(raster, d.elapsed, d.events.life);
        d.missionFx.draw(raster, d.elapsed);
        d.effects.draw(raster, d.elapsed);
        if (meshes) meshes->finishEffects();
        mark(&DrawTimes::effects);

        return raster;
    };
    auto render = [&](int width, int height, double lens, uint32_t *out, float *depth) {
        double angle = observer ? 0. : d.bankAngle();
        if (meshes && std::abs(angle) >= 1.e-6) {
            meshes->pushCamera();
            return d.bank.render(width, height, lens, out, depth, angle, upright,
                [meshes](auto &... args) { meshes->roll(args...); });
        }
        return d.bank.render(width, height, lens, out, depth, angle, upright);
    };
    // Match the neutral horizontal span measured at BH00 and TS02.
    // Widescreen adds side coverage. Keep observer and optic lenses
    // independent of the player's unzoomed field of view.
    // Building edges at neutral pitch in BH15, BH17, BH19, TS07 and
    // TS08 indicate a 3 percent tighter lens on foot than in the cabin.
    double neutral = p.carrier ? worldLens : .448;
    const double focal = h * (observer ? 2. / 3. : neutral * (1. - aim) + (2. / 3.) * aim);
    bool gogglesOn = nightVision && !observer;
    auto r = render(w, h, focal * zoom * (gogglesOn && magnifyNight ? NightVision::magnification : 1.), pixels,
                    d.depth.data());
    if (meshes && skyMask) meshes->resolve();
    if (d.teamDeathmatch && !observer) {
        // A visible squadmate gets a green diamond above the helmet. Test
        // the world depth before the weapon pass clears it.
        for (size_t i = d.current % 2; i < d.team.size(); i += 2) {
            const auto &ally = *d.events.members[i];
            if (i == d.current || !ally.alive) continue;
            auto at = r.camera({ally.x, ally.y, ally.z + ally.eyeHeight() + .42});
            if (at.z < .25) continue;
            auto center = r.project(at);
            int radius = std::max(3, h / 160);
            if (!(center.x >= radius && center.x < w - radius &&
                  center.y >= radius && center.y < h - radius)) continue;
            for (int y = -radius; y <= radius; ++y)
                for (int x = std::abs(y) - radius; x <= radius - std::abs(y); ++x) {
                    size_t n = size_t(int(center.y) + y) * w + int(center.x) + x;
                    uint32_t rgb = std::abs(x) + std::abs(y) == radius ? 0x183016 : 0x76ed54;
                    if (meshes && meshes->onDevice())
                        r.spritePixel(int(center.x) + x, int(center.y) + y, center.z, rgb);
                    else if (center.z >= d.depth[n])
                        pixels[n] = rgb;
                }
        }
    }
    if (meshes) meshes->finishEffects();
    profile = nullptr; // Keep secondary optics in the remaining foreground time.
    // Save world visibility before the weapon pass reuses the depth buffer.
    // Overlays and particles can still cover pixels in this diagnostic mask.
    if (skyMask) {
        skyMask->resize(d.depth.size());
        std::transform(d.depth.begin(), d.depth.end(), skyMask->begin(),
                       [](float depth) -> uint8_t { return depth == 0 ? 255 : 0; });
    }
    if (observer) {
        if (meshes && !meshes->direct()) meshes->resolve();
        return;
    }
    bool gpuNight = gogglesOn && !skyMask && meshes && meshes->onDevice();
    if (gpuNight) meshes->night(true);
    else if (gogglesOn) d.night.remember(d.depth, w, h);
    auto foreground = [&] {
        // In the paired goggles captures the near rig retains highlights
        // lost when dark weapon texels are rounded to whole scene values.
        Lighting nearLight = light;
        if (gogglesOn) {
            for (auto &gain : nearLight.gain)
                gain = std::max(gain, .075);
            r.lighting = &nearLight;
        }
        bool cpuSight = false;
        auto held = [&](const HandPose &hands, const std::vector<Triangle> &model, auto project,
                        bool mountedFifty = false) {
            // Inverse transpose of the arm and receiver transforms. ADS can
            // scale the lens plane without scaling the barrel axis.
            auto basis = [](auto project) {
                auto origin = project(Vertex{});
                auto x = project(Vertex{1, 0, 0}) - origin, y = project(Vertex{0, 1, 0}) - origin,
                     z = project(Vertex{0, 0, 1}) - origin;
                double det = dot(x, cross(y, z));
                double scale = std::abs(det) > 1e-10 ? 1 / det : 0.;
                return std::array<Vertex, 3>{cross(y, z) * scale, cross(z, x) * scale,
                                             cross(x, y) * scale};
            };
            auto arms = basis(project);
            std::vector<std::array<Vertex, 3>> bones;
            if (d.enhanced)
                for (size_t i = 0; i < hands.bones.size(); ++i)
                    bones.push_back(basis([&](Vertex v) { return project(hands.project(v, i)); }));
            auto hardware = meshes;
            auto submitHeld = [&](int first, int last) {
                Raster pass = r;
                pass.sink = hardware;
                pass.leftBound = first;
                pass.rightBound = last;
                // The .50 uses the arm skeleton for recoil. The standard rifle
                // sleeves cross the camera behind its spade grips and are absent
                // from the retail mounted view.
                if (!mountedFifty)
                    for (const auto &tri : hands.mesh)
                        pass.triangle(project(tri.a), project(tri.b), project(tri.c), tri, &arms);
                Lighting receiver = *r.lighting;
                for (const auto &tri : model) {
                    // The mounted receiver gets more skylight on its top planes
                    // than on the vertical sight guards. Enhanced materials
                    // already evaluate directional light in the rasterizer.
                    if (mountedFifty && !d.enhanced) {
                        auto n = unitNormal(tri.normals[0] + tri.normals[1] + tri.normals[2]);
                        double diffuse = .62 + .82 * std::max(0., n.y);
                        for (int i = 0; i < 3; ++i)
                            receiver.gain[i] = r.lighting->gain[i] * diffuse;
                        if (hardware) pass.receiverGain = float(diffuse);
                        else pass.lighting = &receiver;
                    }
                    auto gun = [&](Vertex v) { return project(hands.project(v, tri.object)); };
                    pass.triangle(gun(tri.a), gun(tri.b), gun(tri.c), tri,
                                  d.enhanced ? &bones.at(tri.object) : nullptr);
                }
            };
            if (hardware) {
                submitHeld(0, w);
                hardware->flush(r);
            } else {
                RenderPool::instance().split(w, std::max(48, (w + 23) / 24), submitHeld);
            }
            if (meshes && (cpuSight || skyMask)) meshes->resolve();
            d.effects.local(r, d.elapsed, [&](Vertex v) { return project(hands.project(v)); });
            if (meshes) meshes->finishEffects();
        };
        if (d.ride.armed()) {
            r.focal = h * (2. / 3.) * zoom;
            if (d.fifty) {
                auto hands = d.mounted.sample(d.elapsed, 0, d.elapsed - d.fired);
                auto project = [&](Vertex v) {
                    auto at = hands.local(v);
                    constexpr double pitch = .012;
                    double y = .608 - at.y, z = at.z - .27;
                    return Vertex{at.x, y * std::cos(pitch) + z * std::sin(pitch),
                                  z * std::cos(pitch) - y * std::sin(pitch)};
                };
                if (meshes) meshes->foreground();
                std::fill(d.depth.begin(), d.depth.end(), 0.f);
                r.horizon = h * .5;
                // Fit the receiver screws, charging handle and sight posts
                // in the 1024 x 768 Besieged reference. Keep world FOV separate.
                r.focal = h * (600. / 768.) * zoom;
                held(hands, d.gun, project, true);
                return;
            }
            auto project = [&](Vertex v) {
                v = v - d.ride.camera;
                return Vertex{v.x, -v.y, v.z};
            };
            r.horizon = h * .5;
            auto mounted = r;
            mounted.sink = meshes;
            for (const auto &tri : d.gun)
                mounted.triangle(project(tri.a), project(tri.b), project(tri.c), tri);
            if (meshes)
                meshes->flush(mounted);
            if (meshes && skyMask) meshes->resolve();
            d.effects.local(r, d.elapsed, project);
            if (meshes) meshes->finishEffects();
            return;
        }
        // First-person geometry has a separate depth buffer and fixed lens.
        if (meshes) meshes->foreground();
        std::fill(d.depth.begin(), d.depth.end(), 0.f);
        r.horizon = h * .5;
        r.focal = h * .83;
        if (d.selected != Slot::Primary) {
            bool pack = d.selected == Slot::Charge;
            auto hands =
                (pack ? d.chargeHands : d.triggerHands).sample(d.elapsed, 0, d.elapsed - d.used);
            auto project = [&](Vertex v) {
                return Vertex{v.x + (pack ? .145 : .035), (pack ? 1.85 : 1.84) - v.y, v.z};
            };
            held(hands, pack ? d.charge : d.trigger, project);
            return;
        }
        auto center = r.project(pose.center);
        double radius = r.focal * pose.radius * .94;
        int extent = int(std::ceil(radius)), size = 2 * extent + 1;
        bool deviceSight = meshes && meshes->onDevice() && aim >= .7 && pose.power >= 1;
        cpuSight = !deviceSight && aim >= .7 && pose.power >= 1;
        if (deviceSight && pose.power == 1)
            meshes->rememberSight();
        if (cpuSight && pose.power == 1) {
            // The reflex sight transmits the original view at unity scale.
            d.lens.resize(size_t(size) * size);
            for (int j = -extent; j <= extent; ++j)
                for (int i = -extent; i <= extent; ++i) {
                    int x = int(center.x) + i, y = int(center.y) + j;
                    if (x >= 0 && x < w && y >= 0 && y < h)
                        d.lens[(j + extent) * size + i + extent] = pixels[y * w + x];
                }
        }
        auto hands = d.hands.sample(d.elapsed, reload, d.elapsed - d.fired);
        // Lock the optical axis to the animated receiver during ADS. Apply
        // the same inverse to arms, sights, magazine, belt and gun sockets.
        if (aim > 0 && !reload)
            hands.idle = hands.bones[37];
        Vertex frame{};
        if (reload > 0) {
            // Keep the magazine well in frame as the off hand leaves the
            // handguard. Preserve all relative motion of the wrist and gun.
            auto receiver = pose.project(hands.local(hands.project(hands.bind[37].pivot)));
            double blend = std::clamp(6 * std::min(reload, 1 - reload), 0., 1.);
            frame = (Vertex{.068, .076, .425} - receiver) * (blend * blend * (3 - 2 * blend));
            // Keep the camera behind the shoulder on the G3 charging stroke.
            frame.x = std::min(0., frame.x);
            frame.y = std::max(-.055, frame.y);
        }
        if (!p.carrier && t.water > 0 && p.z < t.water - 1.) {
            double swimming = std::clamp((t.water - p.z - 1.) / .35, 0., 1.) * (1 - aim);
            frame.y += swimming * (.062 + .009 * std::sin(d.elapsed * 4.));
        }
        auto project = [&](Vertex v) { return pose.project(hands.local(v)) + frame; };
        held(hands, d.weapon, project);
        if (t.water > 0 && eye(camera, t).z <= t.water) {
            // The near weapon remains visible through a short column of water.
            auto fog = light.shade(0x31676b, 3);
            if (meshes && meshes->onDevice()) {
                meshes->submerge(r, 0, fog, nullptr);
                return;
            }
            for (size_t i = 0; i < d.depth.size(); ++i)
                if (d.depth[i] > 0)
                    pixels[i] = sky::mix(pixels[i], fog, 94);
            return;
        }
        if (pose.power < 1 || aim < .7)
            return;
        if (pose.power > 1) {
            d.lens.resize(size_t(size) * size);
            d.lensDepth.assign(d.lens.size(), 0);
            if (deviceSight) meshes->pushCamera();
            auto lens = render(size, size, focal * pose.power, d.lens.data(), d.lensDepth.data());
            if (deviceSight) {
                meshes->optic(&lens, int(center.x), int(center.y), float(radius), 0);
                return;
            }
            lens.resolve();
        } else if (deviceSight) {
            meshes->optic(nullptr, int(center.x), int(center.y), float(radius), float(std::max(2., h * .003)));
            return;
        }
        // The sight housing remains part of the weapon pass. The interior uses
        // the forward camera, with a second projection only on magnified optics.
        for (int j = -extent; j <= extent; ++j)
            for (int i = -extent; i <= extent; ++i) {
                int x = int(center.x) + i, y = int(center.y) + j;
                if (x < 0 || x >= w || y < 0 || y >= h || i * i + j * j > radius * radius)
                    continue;
                auto &pixel = pixels[y * w + x];
                pixel = d.lens[(j + extent) * size + i + extent];
                if (pose.power > 1) {
                    if (gogglesOn) {
                        d.night.sky[y * w + x] = d.lensDepth[(j + extent) * size + i + extent] == 0;
                        d.depth[y * w + x] = 0;
                    }
                    if (i == 0 || j == 0)
                        pixel = 0x191a18;
                } else if (i * i + j * j <= std::max(2., h * .003) * std::max(2., h * .003))
                    pixel = 0xf42213;
            }
    };
    foreground();
    if (gpuNight) meshes->night(false);
    else if (gogglesOn) d.night.finish(pixels, d.depth);
    if (meshes && !meshes->direct()) meshes->resolve();
}
} // namespace bhd
