namespace bhd {
inline void Scene::Data::speech() {
    dialogue.step(elapsed, events.dialogueRequests, wac.audio, events.closingRequests,
                  events.result != EventRuntime::Result::Running);
    wac.reserveVoice(dialogue.busyUntil());
}

bool Scene::changePosture(Player &p, Posture requested) {
    if (!data || !p.alive || p.carrier || data->roll || data->climbing ||
        !data->immersion.grounded || data->events.result != EventRuntime::Result::Running)
        return false;
    auto next = p.posture == requested ? Posture::Standing : requested;
    if (next == p.posture)
        return false;
    double clearance = Player::height(next) + .12;
    if (clearance > p.eyeHeight() &&
        data->trace({p.x, p.y, p.z + .08}, {0, 0, 1}, clearance - .08) < clearance - .08)
        return false;
    p.setPosture(next);
    return true;
}

bool Scene::jump(const Player &p, const Terrain &t) {
    if (!data || !p.alive || p.carrier || p.posture != Posture::Standing ||
        !data->immersion.grounded || data->jump.time < data->jump.duration || p.z < t.water - .95)
        return false;
    if (data->trace({p.x, p.y, p.z + 1.68}, {0, 0, 1}, .88) < .88)
        return false;
    data->velocity = 4.05;
    data->immersion.grounded = false;
    return true;
}

// The generator house opens inward on approach and stays open. Advance
// the shared hinge once per world frame, even when a guest reaches it first.
inline void Scene::Data::openDoors(const Player &player, double dt) {
    for (auto &door : doors) {
        auto &obj = world.objects[door.instance];
        if (!obj.visible || door.open >= 1)
            continue;
        auto &hinge = obj.joints[door.joint];
        auto nearby = [&](const Player &p) {
            if (!p.alive || p.carrier)
                return false;
            auto rel = obj.local(Vertex{p.x, p.y, p.z} - obj.position) - hinge.pivot;
            // The 1.54 metre leaf extends along negative model X.
            return std::abs(rel.x + .77) < 1.1 && std::abs(rel.y + 1.46) < 1 &&
                   std::abs(rel.z) < 2;
        };
        if (!door.open && !nearby(player) &&
            std::none_of(events.members.begin(), events.members.end(),
                         [&](auto *p) { return p && nearby(*p); }))
            continue;
        door.open = std::min(1., door.open + dt * 4);
        double angle = hinge.travel * door.open;
        double cs = std::cos(angle), sn = std::sin(angle);
        hinge.x = {cs, 0, sn};
        hinge.z = {-sn, 0, cs};
    }
}

void Scene::move(Player &p, const Terrain &t, double dt, double f, double s, double turn,
                 double pitch, int lean, Rifle *rifle) {
    if (!data)
        return;
    auto &d = *data;
    dt = std::clamp(dt, 0., .1);
    const bool lead = d.current == d.lead;
    if (lead)
        d.reports.clear();
    p.waterSound = WaterSound::Silent;
    if (!p.alive) d.grip = {};
    if (!p.alive || d.events.result != EventRuntime::Result::Running) {
        if (!lead) return;
        // Freeze the world while delayed death triggers and closing lines finish.
        d.elapsed += dt;
        d.events.step(dt, p);
        if (d.events.result == EventRuntime::Result::RedWin && d.team.empty())
            d.people.step(d.world, d.routes.objects, p, d.elapsed, d.events.life, d.combat);
        d.wac.audio.clear();
        d.speech();
        return;
    }
    if (d.detonate) {
        for (auto point : d.planted)
            d.burst(p, t, eye(d.camera(p), t) - Vertex{0, 0, .6}, -1, -1, point, {0, 0, -1}, true);
        d.planted.clear();
        d.detonate = false;
    }
    if (lead) {
        d.openDoors(p, dt);
        d.vehicles(p, t, dt);
    }
    else if (d.ride.active()) {
        const auto &obj = d.world.objects.at(d.ride.index);
        auto position = obj.point(d.ride.feet);
        auto &yaw = d.team[d.current].yaw;
        double angle = std::atan2(obj.s, obj.c);
        p.heading = std::fmod(720 + p.heading + (angle - yaw) / degree, 360.);
        yaw = angle;
        p.x = position.x;
        p.y = position.y;
        p.z = position.z;
    }
    if (d.useLadder(p, dt, f, turn)) {
        if (rifle) rifle->release();
        d.stride = 0;
    } else if (d.climbing) {
        p.step(dt, 0, 0, turn);
        auto &hull = d.world.objects[d.climb.seat];
        auto at = d.climb.step(hull, dt);
        p.x = at.x;
        p.y = at.y;
        p.z = at.z;
        if (!hull.visible || (d.climb.exiting && d.climb.phase == 1)) {
            d.climbing = false;
            d.immersion.grounded = false;
            d.velocity = 0;
        } else if (d.climb.phase == 1) {
            d.climbing = false;
            d.ride.index = int(d.climb.seat);
            d.ride.feet = d.climb.finish;
            if (!lead)
                d.team[d.current].yaw = std::atan2(hull.s, hull.c);
            d.routes.carrier = hull.object;
            d.ride.ssn = p.carrier = d.routes.objects[hull.object].id;
            d.walkingDeck = true;
            d.velocity = 0;
            d.immersion.grounded = true;
        }
    } else if (d.jump.time < d.jump.duration) {
        p.step(dt, 0, 0, turn);
        d.jump.time = std::min(d.jump.duration, d.jump.time + dt);
        auto pos = d.jump.at(d.jump.time / d.jump.duration);
        p.x = pos.x;
        p.y = pos.y;
        p.z = pos.z;
        if (d.boardingCabin && d.jump.time >= d.jump.duration) {
            d.boardingCabin = false;
            const auto &hull = d.world.objects.at(d.returnSeat.index);
            const bool pickup = d.returnSeat.pickup;
            auto goal = hull.point(d.returnSeat.feet);
            auto offset = goal - d.jump.to;
            if (hull.visible && d.stationary.count(hull.object) &&
                (pickup ? d.routes.objects[hull.object].team == 1 && dot(offset, offset) < .01 &&
                              d.events.life.alive(d.returnSeat.ssn)
                        : d.routes.landing.count(hull.object))) {
                d.ride = d.returnSeat;
                d.ride.pickup = false;
                d.returnSeat = {};
                p.carrier = d.ride.ssn;
                d.routes.carrier = hull.object;
                d.velocity = 0;
                d.immersion.grounded = true;
            } else {
                if (pickup) {
                    p.x = d.jump.from.x;
                    p.y = d.jump.from.y;
                    p.z = d.jump.from.z;
                    d.returnSeat = {};
                }
                d.immersion.grounded = false;
            }
        }
    } else if (d.ride.active() && !d.walkingDeck) {
        auto &vehicle = d.world.objects[d.ride.index];
        bool rampAccess = vehicle.type == 6284 && d.ramps.at(d.ride.ssn).open >= 1 &&
                          d.wac.seatbelt != 1 && d.stationary.count(vehicle.object);
        if (rampAccess && f < 0 && d.ride.weapon == "minigun")
            toggleBowGun(p);
        if (rampAccess && !d.ride.armed()) {
            Vertex old{p.x, p.y, p.z};
            p.step(dt, f, s, turn);
            auto local = vehicle.local(Vertex{p.x, p.y, p.z} - vehicle.position);
            local.z = std::min(local.z, 1.8);
            double side = local.z < -3.4 ? .4 : .92;
            local.x = std::clamp(local.x, -side, side);
            local.y = Data::deck(local.z);
            d.ride.feet = local;
            if (d.ride.hasMinigun())
                d.ride.selectDoor();
            auto pos = vehicle.point(local);
            p.x = pos.x;
            p.y = pos.y;
            p.z = pos.z;
            d.gait += std::hypot(p.x - old.x, p.y - old.y) * 2.55;
            if (local.z < -6.37) {
                d.ride = {};
                d.routes.carrier = -1;
                p.carrier = 0;
                d.immersion.grounded = false;
                d.velocity = -1.;
            }
        } else
            p.step(dt, 0, 0, turn);
        if (d.ride.weapon == "minigun" || d.ride.weapon == "ug50cal") {
            auto center = d.routes.objects[d.routes.carrier].heading + d.ride.yaw;
            p.heading = std::fmod(
                720 + center + std::clamp(std::remainder(p.heading - center, 360.), -85., 85.),
                360.);
        }
    } else {
        double x = p.x, y = p.y;
        // In Radio Aidid a short tap completes a turn, moving the radar
        // buildings by 4 to 5 pixels at 88 pixels per 36 metres.
        bool canRoll = !p.carrier && p.posture == Posture::Prone && d.immersion.grounded;
        if (canRoll && !d.roll && lean)
            d.roll = std::clamp(lean, -1, 1);
        double travel = 0;
        if (d.roll) {
            f = s = 0;
            double step = std::min(dt, 1 - d.turnFraction);
            travel = d.roll * 1.8 * step;
            d.turnFraction += step;
            if (d.turnFraction >= 1 - 1.e-9) {
                d.turnFraction = 0;
                d.roll = 0;
            }
        }
        p.step(dt, f, s, turn);
        if (travel != 0) {
            auto ahead = facing(p.heading);
            p.x += travel * ahead.y;
            p.y -= travel * ahead.x;
        }
        double rate = d.immersion.rate(p, t.water);
        double dx = (p.x - x) * rate, dy = (p.y - y) * rate;
        p.x = x;
        p.y = y;
        auto slide = [&](double a, double b) {
            double step = std::hypot(a, b);
            if (step < 1e-8 || t.height(p.x + a, p.y + b) > p.z + .45)
                return;
            Vertex ray{a / step, b / step, 0};
            double head = std::max(p.eyeHeight(), Player::height(p.posture));
            for (double height : {std::min(.48, head * .5), head * (1.1 / 1.68), head}) {
                int obstacle = -1;
                if (d.trace({p.x, p.y, p.z + height}, ray, step + .3, &obstacle) >= step + .3)
                    continue;
                if (height != .48 || !d.stairStep(p, ray, step, head, obstacle))
                    return;
                break;
            }
            p.x += a;
            p.y += b;
        };
        if (!p.carrier && p.z < t.water && p.z + p.eyeHeight() > t.water && (dx || dy) &&
            d.board(t, {x, y, p.z}, {dx, dy, 0}, d.climb)) {
            d.climbing = true;
            dx = dy = 0;
        }
        slide(dx, 0);
        slide(0, dy);
        d.gait += std::hypot(p.x - x, p.y - y) * 2.55;
        d.stride += ((dx || dy ? 1. : 0.) - d.stride) * std::min(1., dt * 12);
        double floor = t.height(p.x, p.y);
        int support = -1;
        double down = d.trace({p.x, p.y, p.z + .44}, {0, 0, -1}, 10000, &support);
        if (down < 10000)
            floor = std::max(floor, p.z + .44 - down);
        // A point ray can pass between the rope bridge planks. Check
        // the player's footprint for a nearby intact board at foot level.
        if (d.bridgeSteps && floor < p.z - .3 && !d.walkingDeck) {
            for (auto offset : {Vertex{.25, 0, 0}, Vertex{-.25, 0, 0},
                                Vertex{0, .25, 0}, Vertex{0, -.25, 0}}) {
                int board = -1;
                auto foot = Vertex{p.x, p.y, p.z + .44} + offset;
                double gap = d.trace(foot, {0, 0, -1}, .88, &board);
                if (board >= 0 && d.routes.objects[board].type == 6274 && foot.z - gap > floor) {
                    floor = foot.z - gap;
                    support = board;
                }
            }
        }
        d.immersion.step(p, d.velocity, floor, t.water, d.water.current,
                         std::hypot(p.x - x, p.y - y), dt,
                         f * std::sin(pitch * .017453292519943295));
        // Attach to an actual deck contact. Retain the local offset as the
        // boat turns and allow the player to walk or fall off either side.
        if ((d.immersion.grounded || (d.walkingDeck && d.routes.carrier == support)) &&
            support >= 0 &&
            (d.routes.objects[support].type == 6214 || d.routes.objects[support].type == 6324 ||
             (d.routes.objects[support].type == 6252 && d.routes.harborBoat(6252))) &&
            floor > t.water) {
            for (auto index : d.dynamic) {
                auto &hull = d.world.objects[index];
                if (hull.object != support)
                    continue;
                d.ride.index = int(index);
                d.ride.feet = hull.local(Vertex{p.x, p.y, p.z} - hull.position);
                d.routes.carrier = support;
                d.ride.ssn = p.carrier = d.routes.objects[support].id;
                d.walkingDeck = true;
                break;
            }
        } else if (d.walkingDeck) {
            p.carrier = 0;
            d.ride = {};
            d.walkingDeck = false;
            d.routes.carrier = -1;
        }
    }
    if (p.carrier || d.climbing || d.grip.active() || (t.water > 0 && p.z < t.water && !d.immersion.grounded)) {
        d.roll = 0;
        d.turnFraction = d.lean = 0;
        p.setPosture(Posture::Standing);
    } else if (p.posture == Posture::Prone) {
        d.lean = 0;
    } else if (lean || d.lean) {
        double goal = d.immersion.grounded ? std::clamp(lean, -1, 1) : 0;
        d.lean += (goal - d.lean) * (1 - std::exp(-3.2 * dt));
        if (std::abs(d.lean) < .005 && !goal)
            d.lean = 0;
        // Keep the firing origin on this side of the wall. Recheck every
        // tick because the player can turn or strafe with the key held.
        if (d.lean) {
            auto forward = facing(p.heading);
            double side = std::copysign(1., d.lean);
            Vertex ray{side * forward.y, -side * forward.x, 0};
            double reach = .55 * std::abs(d.lean);
            for (double offset : {-.18, 0., .08}) {
                auto origin = eye(p, t) + Vertex{0, 0, offset};
                double limit = d.trace(origin, ray, reach + .12);
                reach = std::min(reach, std::max(0., limit - .12));
            }
            d.lean = side * reach / .55;
        }
    }
    d.immersion.breathe(p, t.water, dt);
    if (!lead) {
        d.resupply(p, rifle);
        d.kick = std::max(0., d.kick - dt);
        return;
    }
    d.lower(t, dt);
    d.passengers(dt, t);
    d.patrol.step(
        dt, d.routes.objects, p, d.events,
        [&](size_t i) {
            return d.passengerBoat.count(i) || d.gunners.count(i) || d.unloading.count(i) ||
                   d.exits.count(i) || d.clearing.count(i) ||
                   // An unblinded passenger can acquire a target during
                   // takeoff. Clear the first exit marker before stopping.
                   (d.combat.engaged(i) && !d.patrol.leavingSeat(i));
        },
        [&](size_t i, Vertex &v) {
            const auto &o = d.routes.objects[i];
            Vertex delta{v.x - o.x, v.y - o.y, 0};
            auto length = std::sqrt(dot(delta, delta));
            if (length < 1e-8)
                return false;
            double floor = t.height(v.x, v.y);
            bool river = d.harborCrossing && o.group == 1 && squadRunner(o) && t.water > 0;
            if (!river && d.swimmers.count(i)) {
                v.z = std::max(floor, t.water - 1.37);
                if (floor >= t.water - .35) {
                    d.swimmers.erase(i);
                    d.people.swimming(i, false);
                }
                return floor <= o.z + .45;
            }
            if (floor > o.z + .45)
                return false;
            // Use the authored deck if there is a solid surface over water.
            double drop = d.trace({v.x, v.y, o.z + .45}, {0, 0, -1}, 1.25, nullptr, int(i));
            if (drop < 1.25)
                floor = std::max(floor, o.z + .45 - drop);
            // The rope bridge has a raised abutment and gaps between
            // planks. Check the next foothold before rejecting the step.
            if (d.bridgeSteps) {
                int hit = -1;
                double lip = d.trace({v.x, v.y, o.z + .65}, {0, 0, -1}, .20, &hit, int(i));
                if (hit >= 0 && (d.routes.objects[hit].type == 6275 ||
                                 d.routes.objects[hit].type == 6274))
                    floor = std::max(floor, o.z + .65 - lip);
                if (o.z - floor > .25 || floor < t.water - .35) {
                    for (double stride : {.25, .5}) {
                        auto toe = Vertex{v.x, v.y, o.z + .45} + delta * (stride / length);
                        hit = -1;
                        double down = d.trace(toe, {0, 0, -1}, 1.25, &hit, int(i));
                        if (hit >= 0 && d.routes.objects[hit].type == 6274) {
                            floor = std::max(floor, toe.z - down);
                            break;
                        }
                    }
                }
            }
            bool swimming = floor < t.water - .35;
            if (swimming && river)
                floor = std::max(floor, t.water - 1.37);
            if ((swimming && !river) || o.z - floor > .8)
                return false;
            double base = floor > o.z + .45 ? floor : o.z;
            for (double h : {.6, 1.45})
                if (d.trace({o.x, o.y, base + h}, delta * (1. / length), length + .2, nullptr,
                            int(i)) < length + .2)
                    return false;
            if (river && swimming != bool(d.swimmers.count(i))) {
                if (swimming) {
                    d.swimmers.insert(i);
                    d.water.current.splash({v.x, v.y, t.water}, .3);
                } else
                    d.swimmers.erase(i);
                d.people.swimming(i, swimming);
            }
            v.z = floor;
            return true;
        });
    d.resupply(p, rifle);
    d.people.step(d.world, d.routes.objects, p, d.elapsed, d.events.life, d.combat);
    d.wildlife.step(dt, t, d.world, d.routes.objects, p, d.events, &d.water.current);
    // BH00 is also a base terrain for loose maps. Keep the training
    // behavior until a hostile actor is present, including a team change
    // issued by a mission event after the start.
    if (d.range) {
        for (size_t i = d.actorStart; i < d.routes.objects.size(); ++i)
            if (d.routes.objects[i].team == 2) {
                d.range = false;
                break;
            }
    }
    if (!d.range)
        d.fight(p, t, dt);
    EventRuntime::Movement movement{d.routes.objects, [&](size_t i, int route, int n) {
                                        return d.routes.visited(i, route, n) ||
                                               d.patrol.visited(i, route, n);
                                    }};
    movement.plantedIn = [&](const Record &bounds) {
        return std::any_of(d.planted.begin(), d.planted.end(),
                           [&](const Vertex &point) { return contains(bounds, point); });
    };
    movement.playerVisited = [&](int route, int n) { return d.nav.reached(route, n, p); };
    movement.issue = [&](const auto &commands) { return d.issue(p, t, commands); };
    d.events.step(dt, p, &movement);
    d.patrol.regroup(d.routes.objects, d.events);
    d.wac.step(dt, p, d.events, &d.routes.objects);
    d.missionFx.step(d.elapsed, d.events.particleRequests, d.effects);
    for (const auto &order : d.wac.strikes)
        d.artillery(p, t, order);
    if (d.wac.killPlayer) {
        p.alive = false;
        p.health = 0;
    }
    for (auto [i, hp] : d.wac.healthOrders)
        if (d.events.life.alive(d.routes.objects.at(i).id))
            d.combat.setHealth(i, hp);
    for (int ssn : d.wac.releaseOrders)
        d.ride.passengerExit(ssn);
    for (auto [i, slot] : d.wac.idleOrders)
        d.people.idle(d.assets, d.world, i, slot);
    for (auto [i, heading] : d.wac.turnOrders)
        if (d.events.life.alive(d.routes.objects.at(i).id))
            d.people.turn(d.world, d.routes.objects, i, heading);
    if (!d.wac.movementOrders.empty())
        d.issue(p, t, d.wac.movementOrders);
    d.speech();
    for (auto &obj : d.world.objects) {
        if (size_t(obj.object) < d.actorStart) {
            if (auto unit = d.events.life.find(d.routes.objects[obj.object].id))
                obj.visible = unit->active && !unit->dead;
        } else if (auto seat = d.gunners.find(obj.object); seat != d.gunners.end()) {
            // The mission may freeze before the next animation update.
            // Never leave the turret crew suspended over a destroyed hull.
            const auto &mount = d.world.objects[seat->second];
            if (armedHumvee(mount.type) && !d.events.life.alive(d.routes.objects[mount.object].id))
                obj.visible = false;
        }
    }
    d.nav.step(dt, p, d.routes.objects, d.events);
    for (auto &o : d.routes.objects)
        if (auto unit = d.events.life.find(o.id)) {
            o.alive = unit->active && !unit->dead;
            o.team = unit->team;
        }
    d.kick = std::max(0., d.kick - dt);
    if (!p.alive) d.grip = {};
    if (!p.alive)
        status = "Killed in action    F5  Restart";
    else if (d.events.result != EventRuntime::Result::Running)
        status = d.events.result == EventRuntime::Result::BlueWin
                     ? "Mission complete    F5  Restart"
                     : "Mission failed    F5  Restart";
    else if (d.range)
        status = d.notice.failures(d.info, d.events, d.elapsed);
    else if (!d.wac.message.empty())
        status = d.wac.message;
    else if (!d.ride.active() && d.events.awolSeconds >= 1)
        status = "Outside mission area";
    else {
        status = d.notice.update(d.info, d.events, d.elapsed);
    }
}
} // namespace bhd
