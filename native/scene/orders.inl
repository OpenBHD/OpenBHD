namespace bhd {
// Passenger orders are atomic. Keep every seat occupied until each
// live rider has a clear exit and a valid numbered foot route.
inline bool Scene::Data::issue(Player &p, const Terrain &t,
                               const std::vector<EventRuntime::Command> &commands) {
    std::vector<EventRuntime::Command> movement;
    std::set<int> occupied, opening;
    std::map<size_t, Unloading> boarding;
    std::map<size_t, double> touchdown;
    std::map<int, int> queue;
    std::map<size_t, size_t> assigned;
    for (const auto &c : commands) {
        if (c.flight != EventRuntime::Command::None) {
            if (!routes.gearDepth.count(c.index) || !events.life.alive(c.id))
                return false;
            if (c.flight == EventRuntime::Command::UnloadThenTakeoff &&
                (p.carrier == c.id || std::any_of(routes.passengers.begin(),
                                                  routes.passengers.end(), [&](auto seat) {
                                                      return seat.second == c.id &&
                                                             events.life.alive(seat.first);
                                                  })))
                return false;
            if (c.flight == EventRuntime::Command::Land) {
                const auto &o = routes.objects.at(c.index);
                double drop = std::max(0., o.z - t.surface(o.x, o.y));
                double d = trace({o.x, o.y, o.z}, {0, 0, -1}, drop, nullptr, int(c.index),
                                 nullptr, true);
                touchdown[c.index] = o.z - d + routes.gearDepth.at(c.index);
            }
        }
        if (c.emplace) {
            const auto &o = routes.objects.at(c.index);
            if (!events.life.alive(o.id))
                return false;
            int nearest = emplacements.nearest(world, {o.x, o.y, o.z}, c.destination);
            if (nearest < 0 ||
                (c.destination != SIZE_MAX &&
                 (!events.life.alive(routes.objects[c.destination].id) ||
                  std::any_of(gunners.begin(), gunners.end(), [&](auto seat) {
                      return seat.second == size_t(nearest) && seat.first != c.index &&
                             events.life.alive(routes.objects[seat.first].id);
                  }))) ||
                !occupied.insert(routes.objects[world.objects[nearest].object].id).second)
                return false;
            assigned.emplace(c.index, size_t(nearest));
            continue;
        }
        if (c.partAnimation) {
            if (auto r = ramps.find(c.id); r != ramps.end()) {
                const auto &v = world.objects[r->second.instance];
                if (!v.visible || !occupied.insert(c.id).second)
                    return false;
                if (c.partAnimation > 0)
                    opening.insert(c.id);
                else if (p.carrier == c.id ||
                         std::any_of(unloading.begin(), unloading.end(),
                                     [&](auto &u) { return u.second.aircraft == c.id; }))
                    return false;
                continue;
            }
            auto it = lines.find(c.id);
            if (it == lines.end() || it->second.rider != SIZE_MAX ||
                !occupied.insert(c.id).second || !world.objects[it->second.instance].visible)
                return false;
        } else if (c.ropeCarrier > 0) {
            auto it = lines.find(c.ropeCarrier);
            if (it == lines.end() || !occupied.insert(c.ropeCarrier).second)
                return false;
            const auto &line = it->second;
            const auto &v = world.objects[line.instance];
            if (!v.visible || !stationary.count(v.object) || line.rider != SIZE_MAX ||
                line.fraction < 1 || line.rate < 0 || line.drop < 1.65 ||
                !events.life.alive(c.id) ||
                people.passenger(world, c.index) != int(line.instance))
                return false;
        } else if (!c.ropeCarrier) {
            if (!landed.count(c.index))
                return false;
        } else
            movement.push_back(c);
    }
    std::map<size_t, Jump> staged;
    std::map<size_t, Boarding> overboard;
    std::set<size_t> exiting;
    for (const auto &c : commands) {
        if (!routes.passengers.count(c.id) || !c.route || c.route >= 125 ||
            staged.count(c.index))
            continue;
        if (harborCrossing && c.route == 19 && passengerBoat.count(c.index) &&
            world.objects.at(passengerBoat.at(c.index).seat).type == 6252) {
            // The stern exit runs after the complete foot order commits.
            continue;
        }
        // The RHIB passengers swam to the boat. They have no fixed seat
        // in the aircraft roster. Reverse their climb once the boat stops.
        if (rhibLanding && passengerBoat.count(c.index)) {
            if (!events.life.alive(c.id))
                continue;
            auto exit = passengerBoat.at(c.index);
            if (exit.phase != 1 || exit.exiting || !launchSwimmer(exit, t, int(c.index)))
                return false;
            overboard.emplace(c.index, exit);
            exiting.insert(c.index);
            continue;
        }
        int seat = people.passenger(world, c.index);
        if (seat < 0 || !events.life.alive(c.id))
            return false;
        const auto &v = world.objects.at(seat);
        if (!v.visible || !stationary.count(v.object))
            return false;
        if (v.type == 6284) {
            int id = routes.objects[v.object].id;
            auto &r = ramps.at(id);
            if (!opening.count(id) && (r.open < 1 || r.rate < 0))
                return false;
            auto &o = routes.objects[c.index];
            auto at = v.local(Vertex{o.x, o.y, o.z} - v.position);
            auto end = v.point({0, 0, -6.36});
            double drop = end.z - t.surface(end.x, end.y);
            if (drop < -.35 || drop > 8. || (drop > 3 && t.height(end.x, end.y) >= t.water))
                return false;
            boarding.emplace(c.index, Unloading{id, at, queue[id]++ * .4});
            exiting.insert(c.index);
            continue;
        }
        // A stationary helicopter can still be hovering. Require the
        // landing gear to be on solid terrain or a static rooftop.
        if (v.helicopter()) {
            auto depth = routes.gearDepth.find(v.object);
            if (depth == routes.gearDepth.end())
                return false;
            auto foot = v.position - Vertex{0, 0, depth->second};
            double drop = trace(foot + Vertex{0, 0, .2}, {0, 0, -1}, .4, nullptr, v.object,
                                nullptr, true);
            if (drop >= .4 && std::abs(foot.z - t.height(foot.x, foot.y)) > .2)
                return false;
        }
        const auto &o = routes.objects.at(c.index);
        Vertex here{o.x, o.y, o.z};
        auto local = v.local(here - v.position);
        auto free = [&](const auto &batch, Vertex point) {
            return std::none_of(batch.begin(), batch.end(), [&](const auto &pair) {
                auto d = pair.second.to - point;
                return dot(d, d) < .75 * .75;
            });
        };
        double side = local.x < 0 ? -1 : 1;
        for (double sign : {side, -side}) {
            for (double offset = 1.8; offset <= 2.8; offset += .25) {
                Jump path;
                auto to = v.point({sign * offset, 0, local.z});
                if (safeExit(t, v, here, to, path) && free(staged, path.to) &&
                    free(exits, path.to)) {
                    staged.emplace(c.index, path);
                    exiting.insert(c.index);
                    break;
                }
            }
            if (exiting.count(c.index))
                break;
        }
        if (!exiting.count(c.index))
            return false;
    }
    if (!movement.empty() && !patrol.issue(routes, movement, exiting))
        return false;
    for (auto [index, height] : touchdown)
        routes.landing[index] = height;
    for (const auto &c : commands) {
        if (c.partAnimation) {
            if (ramps.count(c.id))
                ramps.at(c.id).rate = 1. / c.partAnimation;
            else
                lines.at(c.id).rate = 1. / c.partAnimation;
        }
        if (c.ropeCarrier > 0) {
            auto &line = lines.at(c.ropeCarrier);
            line.rider = c.index;
            line.travel = 0;
            auto &o = routes.objects[c.index];
            line.from = {o.x, o.y, o.z};
            people.disembark(world, c.index, combat);
            people.rappelling(c.index, true);
            descending.insert(c.index);
        }
    }
    for (auto [i, seat] : assigned) {
        people.disembark(world, i, combat);
        combat.arm(i);
        people.manGun(i);
        gunners[i] = seat;
        routes.passengers[routes.objects[i].id] = routes.objects[world.objects[seat].object].id;
    }
    for (const auto &[index, path] : overboard)
        passengerBoat.at(index) = path;
    unloading.merge(boarding);
    for (auto &[i, path] : staged) {
        people.disembark(world, i, combat);
        exits.emplace(i, path);
    }
    bool reindex = false;
    for (const auto &c : commands) {
        if (c.teleport == SIZE_MAX)
            continue;
        auto &state = routes.objects[c.index];
        for (auto &obj : world.objects) {
            if (size_t(obj.object) != c.index)
                continue;
            if (ride.active() && obj.object == routes.carrier)
                p.heading +=
                    std::remainder(state.heading - std::atan2(obj.s, obj.c) / degree, 360.);
            obj.position = {state.x, state.y, state.z};
            obj.c = std::cos(state.heading * degree);
            obj.s = std::sin(state.heading * degree);
            if (ride.active() && obj.object == routes.carrier) {
                auto pos = obj.point(ride.feet);
                p.x = pos.x;
                p.y = pos.y;
                p.z = pos.z;
            }
            reindex |= c.index < actorStart && !c.vehicle;
        }
    }
    if (reindex)
        indexWorld();
    return true;
}

inline void Scene::Data::vehicles(Player &p, const Terrain &t, double dt) {
    water.current.advance(t, p.x, p.y, dt);
    routes.water = t.water;
    for (auto i : dynamic) {
        const auto &v = world.objects[i];
        if (v.type != 1232 || !v.visible || !routes.gearDepth.count(v.object) ||
            routes.landing.count(v.object))
            continue;
        auto unit = events.life.find(routes.objects[v.object].id);
        if (!unit || !unit->land)
            continue;
        double drop = std::max(0., v.position.z - t.surface(v.position.x, v.position.y));
        auto d = trace(v.position, {0, 0, -1}, drop, nullptr, v.object, nullptr, true);
        routes.landing.emplace(v.object, v.position.z - d + routes.gearDepth.at(v.object));
    }
    // A high-rate frame may fall entirely between route ticks. Such a
    // sample cannot prove that a moving transport is ready to unload.
    const bool sampled = routes.step(dt, p, events);
    if (sampled) stationary.clear();
    elapsed += dt;
    for (auto &obj : world.objects) {
        auto &state = routes.objects[obj.object];
        if (auto unit = events.life.find(state.id)) {
            obj.visible = unit->active && (size_t(obj.object) >= actorStart || !unit->dead);
            if (unit->alert != Lifecycle::Alert::Unknown)
                state.alert = unit->alert == Lifecycle::Alert::Red      ? 2
                              : unit->alert == Lifecycle::Alert::Yellow ? 1
                                                                        : 0;
        }
        bool boat = obj.type == 6214 || obj.type == 6324 || obj.type == 1256 ||
                    routes.harborBoat(obj.type) || routes.patrolBoat(obj.type);
        if (obj.animated() && obj.joints.front().kind == Joint::door)
            continue;
        if (!boat && !obj.animated() && !routes.controls(obj.object))
            continue;
        double yaw = state.heading * degree;
        double turn = std::remainder(yaw - std::atan2(obj.s, obj.c), 360 * degree);
        double travel = std::hypot(state.x - obj.position.x, state.y - obj.position.y);
        // The route samples the water plane. The rendered RHIB still
        // rises and falls on waves after horizontal travel has stopped.
        bool floating = rhibLanding && obj.type == 6324 && t.water > 0;
        if (sampled && travel < 1e-6 && (floating || std::abs(obj.position.z - state.z) < 1e-6) &&
            std::abs(turn) < 1e-6)
            stationary.insert(obj.object);
        obj.position = {state.x, state.y, state.z};

        obj.s = std::sin(yaw);
        obj.c = std::cos(yaw);
        if (obj.visible && obj.helicopter()) {
            auto rotor = bladeRadius.find(obj.object);
            if (rotor != bladeRadius.end()) {
                auto hub = obj.point(obj.joints.front().pivot);
                if (t.water > 0)
                    water.current.rotor(hub, rotor->second, t.water, dt);
                if (std::hypot(p.x - hub.x, p.y - hub.y) < 145)
                    effects.downwash(t, hub, rotor->second, obj.object, elapsed, dt);
            }
        }
        if (boat && obj.visible && t.water > 0) {
            hulls[obj.object].step(obj, water.current, t.water, elapsed, dt, travel);
            state.z = obj.position.z;
        }
        if ((armedHumvee(obj.type) || obj.type == 1226) && obj.visible && dt > 0 &&
            travel > dt * 2 && travel < dt * 35 &&
            std::hypot(p.x - state.x, p.y - state.y) < 140 &&
            int(elapsed * 8 + obj.object * .37) != int((elapsed - dt) * 8 + obj.object * .37)) {
            auto rear = obj.point({0, .32, -1.64});
            auto ground = t.height(rear.x, rear.y);
            if (ground >= t.water && std::abs(ground - rear.z) < 1.)
                effects.trail(elapsed, rear, obj.direction({1, 0, 0}), travel / dt);
        }
        if (obj.animated()) {
            double steer =
                travel > .0001 ? std::clamp(std::atan(3 * turn / travel), -.55, .55) : 0;
            wheels[obj.object] += travel / .42;
            obj.pose(elapsed * 27, elapsed * 124, wheels[obj.object], steer);
            if (obj.type == 6284) {
                auto &r = ramps.at(state.id);
                r.open = std::clamp(r.open + dt * r.rate, 0., 1.);
                obj.ramp(r.open);
            }
        }
        if (ride.active() && obj.object == routes.carrier) {
            auto pos = obj.point(ride.feet);
            p.x = pos.x;
            p.y = pos.y;
            p.z = pos.z;
            // The mission marker supplies the initial look direction.
            // Carry only the rotation since the previous tick.
            p.heading += turn / degree;
            p.heading = std::fmod(p.heading + 720, 360);
            p.carrier = ride.ssn;
            p.usingGun = ride.armed();
        }
    }
}
} // namespace bhd
