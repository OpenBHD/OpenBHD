namespace bhd {
inline bool Scene::Data::clearRail(Boarding path, const Terrain &t, int rider) const {
    const auto &hull = world.objects[path.seat];
    for (int n = 0; n <= 20; ++n) {
        auto foot = path.step(hull, n ? .05 : 0.);
        if (t.height(foot.x, foot.y) > foot.z + .05 ||
            trace(foot + Vertex{0, 0, .08}, {0, 0, 1}, 1.65, nullptr, rider) < 1.65)
            return false;
    }
    return true;
}

inline bool Scene::Data::launchSwimmer(Boarding &path, const Terrain &t, int rider) const {
    const auto &boat = world.objects.at(path.seat);
    if (boat.type != 6324 || !boat.visible || !stationary.count(boat.object) || t.water <= 0)
        return false;
    auto water = path.finish;
    water.x = std::copysign(2.25, water.x);
    water.y = t.water - 1.37 - boat.position.z;
    path = {path.seat, water, path.finish, 0, true};
    return clearRail(path, t, rider);
}

inline bool Scene::Data::board(const Terrain &t, Vertex feet, Vertex direction, Boarding &path,
                               const Object *marker) const {
    for (size_t seat : dynamic) {
        const auto &hull = world.objects[seat];
        // Reserve a landing as soon as a climb starts. Other players
        // on this tick may still be in the water when we check them.
        auto occupied = [&](Vertex goal) {
            for (size_t i = 0; i < team.size(); ++i) {
                if (i == current || !events.members[i]->alive)
                    continue;
                const auto &peer = team[i];
                auto near = [&](Vertex at) {
                    return std::hypot(at.x - goal.x, at.z - goal.z) < .72;
                };
                if ((peer.climbing && peer.climb.seat == seat && near(peer.climb.finish)) ||
                    (peer.ride.index == int(seat) && near(peer.ride.feet)))
                    return true;
            }
            return false;
        };
        // Only the open aft deck is accessible. Face the side rail from
        // the water and require an actual deck beneath the landing point.
        if (hull.type == 6252 && routes.harborBoat(hull.type) && hull.visible && !marker) {
            auto start = hull.local(feet - hull.position);
            if (std::abs(start.x) < 3.25 || std::abs(start.x) > 4.1 ||
                start.z < -5.25 || start.z > -3. || start.y < -1.85 || start.y > 0 ||
                hull.local(direction).x * start.x >= -.001)
                continue;
            for (double side : {1.8, 1.05}) {
                for (double z : {start.z, -3.2, -5.05, -4.1}) {
                    if ((side != 1.8 || z != start.z) && team.empty())
                        continue;
                    Vertex finish{std::copysign(side, start.x), 1.5, z};
                    if (occupied(finish))
                        continue;
                    double drop = 1.;
                    for (const auto &tri : *hull.mesh)
                        drop = std::min(drop, intersect(finish, {0, -1, 0}, tri));
                    if (drop < .1 || drop > .6)
                        continue;
                    finish.y -= drop;
                    path = {seat, start, finish};
                    if (clearRail(path, t))
                        return true;
                }
            }
            continue;
        }
        if (hull.type != 6324 || !hull.visible)
            continue;
        auto here = hull.local(feet - hull.position);
        if (std::abs(here.x) > 2.65 || std::abs(here.z) > 4.5 || here.y < -1.85 || here.y > 0)
            continue;
        auto toward = hull.local(direction);
        Vertex goal;
        if (marker) {
            goal = hull.local(Vertex{marker->x, marker->y, marker->z} - hull.position);
            if (std::abs(goal.x) > 1.3 || goal.z < -3.3 || goal.z > 3.6 ||
                std::hypot(goal.x - here.x, goal.z - here.z) > 2.4)
                continue;
            goal.x = std::copysign(.59, goal.x);
            for (auto &[i, rider] : passengerBoat)
                if (rider.seat == seat &&
                    std::hypot(rider.finish.x - goal.x, rider.finish.z - goal.z) < .75)
                    goal.x = -goal.x;
        } else {
            if (toward.x * here.x + toward.z * here.z >= -.001)
                continue;
            goal = {std::copysign(.55, here.x), 0, std::clamp(here.z, -2.75, 3.25)};
            if (std::abs(goal.z) < 1.1)
                goal.z = std::copysign(1.35, goal.z);
        }
        // The console blocks the rail near the middle of the RHIB.
        // Keep a full squad forward of it, with room for each climb.
        const bool full = team.size() == 4;
        if (rhibLanding && !marker && full && goal.z > 2.8)
            goal.z = 3.25;
        for (double z : {goal.z, full ? 2.52 : 2.1, full ? 1.79 : 1.32, 1.06,
                         -.55, -1.32, -2.15, -2.95}) {
            if (z != goal.z && (marker || !rhibLanding || team.empty() ||
                                std::abs(z - here.z) > 3.25))
                continue;
            Vertex deck{goal.x, 0, z};
            if (!marker && rhibLanding && occupied(deck))
                continue;
            double height = -INFINITY;
            for (const auto &tri : *hull.mesh) {
                auto drop = intersect({deck.x, .8, deck.z}, {0, -1, 0}, tri);
                height = std::max(height, .8 - drop);
            }
            if (height < .1 || height > .6)
                continue;
            deck.y = height;
            path = {seat, here, deck};
            return true;
        }
    }
    return false;
}

// Walkable top of the MH-53 cargo door at full extension. Coordinates
// are in the aircraft frame, with the rear edge at negative forward.
inline double Scene::Data::deck(double z) {
    constexpr double profile[][2] = {
        {-3.57143, 1.15954}, {-4.09657, .76868}, {-4.92554, .37998}, {-6.36415, .06761}};
    for (size_t i = 1; i < 4; ++i)
        if (z >= profile[i][0]) {
            auto &a = profile[i - 1], &b = profile[i];
            return a[1] + (b[1] - a[1]) * std::clamp((z - a[0]) / (b[0] - a[0]), 0., 1.);
        }
    return profile[3][1];
}

inline void Scene::Data::clearLanding(size_t i, const Terrain &t) {
    auto &o = routes.objects[i];
    Vertex start{o.x, o.y, o.z};
    for (int a = 0; a < 8; ++a) {
        auto ray = facing(o.heading + 45 * a);
        auto goal = start + ray * 1.35;
        bool free = true;
        for (auto other : landed) {
            auto &unit = routes.objects[other];
            if (other != i && std::abs(unit.z - o.z) < 1.8 &&
                std::hypot(unit.x - goal.x, unit.y - goal.y) < .95)
                free = false;
        }
        for (double h : {.25, .9, 1.65})
            if (free && trace(start + Vertex{0, 0, h}, ray, 1.65, nullptr, int(i), nullptr,
                              true) < 1.65)
                free = false;
        // Building 1128 has a narrow raised rim 89 cm above the
        // actual roof deck directly below the line. Permit a short
        // drop onto the deck, but reject ledges above open air.
        double previous = o.z;
        for (int k = 1; free && k <= 6; ++k) {
            auto foot = start + ray * (k * .27);
            double ground = std::max(t.height(foot.x, foot.y),
                                     o.z + .25 -
                                         trace(foot + Vertex{0, 0, .25}, {0, 0, -1}, 1.5,
                                               nullptr, int(i), nullptr, true));
            if (ground > previous + .15 || o.z - ground > 1.0 ||
                (k == 6 && std::abs(ground - previous) > .15))
                free = false;
            previous = ground;
        }
        if (free) {
            clearing.emplace(i, StepOff{goal});
            return;
        }
    }
}

inline void Scene::Data::lower(const Terrain &t, double dt) {
    for (auto it = clearing.begin(); it != clearing.end();) {
        auto &o = routes.objects[it->first];
        auto delta = it->second.goal - Vertex{o.x, o.y, o.z};
        auto dist = std::hypot(delta.x, delta.y);
        if (!events.life.alive(o.id) ||
            (!it->second.fall && (dist < .001 || (o.route > 0 && o.route < 126)))) {
            it = clearing.erase(it);
            continue;
        }
        if (dist > .001)
            o.heading = std::atan2(delta.x, delta.y) / degree;
        auto move = delta * std::min(1., dt * 1.8 / std::max(dist, .001));
        o.x += move.x;
        o.y += move.y;
        auto floor =
            std::max(t.height(o.x, o.y), o.z + .25 -
                                             trace({o.x, o.y, o.z + .25}, {0, 0, -1}, 1.5,
                                                   nullptr, int(it->first), nullptr, true));
        it->second.fall += dt * 9.81;
        o.z = std::max(floor, o.z - it->second.fall * dt);
        if (o.z == floor)
            it->second.fall = 0;
        ++it;
    }
    for (auto &[id, line] : lines) {
        if (!line.fraction && !line.rate && line.rider == SIZE_MAX)
            continue;
        const auto &v = world.objects[line.instance];
        line.fraction = v.visible ? std::clamp(line.fraction + line.rate * dt, 0., 1.) : 0;
        if ((line.rate < 0 && !line.fraction) || (line.rate > 0 && line.fraction == 1))
            line.rate = 0;
        auto top = FastRope::anchor(v);
        if (line.rider == SIZE_MAX) {
            line.top = top;
            line.drop = trace(top, {0, 0, -1}, std::max(0., top.z - t.surface(top.x, top.y)),
                              nullptr, v.object, nullptr, true);
            continue;
        }
        // Keep the touchdown point fixed, even if a later order moves
        // the aircraft. A lost carrier releases the rider into a fall.
        auto i = line.rider;
        auto &actor = routes.objects[i];
        line.travel += dt;
        double u = std::min(1., line.travel / .35);
        double seconds = std::max(0., line.travel - .35);
        double ramp = std::min(seconds, .65);
        double distance = 9.81 * ramp * (seconds - ramp * .5);
        auto at =
            line.from + (line.top - Vertex{0, 0, 1.65} - line.from) * (u * u * (3 - 2 * u));
        at.z -= distance;
        actor.x = at.x;
        actor.y = at.y;
        actor.z = std::max(at.z, line.top.z - line.drop);
        actor.heading = routes.objects[v.object].heading - 90;
        if (u == 1 && actor.z <= line.top.z - line.drop) {
            leave(actor.id);
            descending.erase(i);
            people.rappelling(i, false);
            if (events.life.alive(actor.id)) {
                landed.insert(i);
                patrol.landed(i);
                clearLanding(i, t);
            }
            line.rider = SIZE_MAX;
        }
    }
}

inline bool Scene::Data::safeExit(const Terrain &t, const Instance &obj, Vertex p, Vertex exit,
                                  Jump &jump) const {
    double z = t.height(exit.x, exit.y);
    // A dock has a solid deck with water underneath. Ignore the
    // source vehicle when looking down from the step height.
    auto drop = trace({exit.x, exit.y, p.z + .45}, {0, 0, -1}, 3.45, nullptr, obj.object,
                      nullptr, true);
    if (drop < 3.45)
        z = std::max(z, p.z + .45 - drop);
    if (z < t.water || p.z - z > 3. || z > p.z + .45)
        return false;
    if (trace({exit.x, exit.y, z + .06}, {0, 0, 1}, 1.85) < 1.85)
        return false;
    bool clear = true;
    for (double height : {.45, 1.1, 1.68})
        for (int a = 0; a < 360; a += 45)
            if (trace({exit.x, exit.y, z + height}, facing(a), .35) < .35)
                clear = false;
    if (!clear)
        return false;
    jump = {p, {exit.x, exit.y, z}};
    jump.duration = std::max(.6, std::hypot(exit.x - p.x, exit.y - p.y) / 5.5);
    for (int i = 1; i <= 16 && clear; ++i) {
        auto at = jump.at(i / 16.);
        if (at.z < t.surface(at.x, at.y) - .05 ||
            trace(at + Vertex{0, 0, .1}, {0, 0, 1}, 1.58, nullptr, obj.object, nullptr, true) <
                1.58)
            clear = false;
    }
    return clear;
}

inline void Scene::Data::leave(int id) {
    routes.passengers.erase(id);
    ride.passengerExit(id);
    wac.passengerExit(id);
}

inline void Scene::Data::passengers(double dt, const Terrain &t) {
    for (auto [i, seat] : gunners) {
        auto &state = routes.objects[i];
        auto &obj = world.objects[seat];
        if (!combat.engaged(i))
            state.heading = routes.objects[obj.object].heading + (obj.type == 6284 ? 90 : 0);
        auto at = emplacements.feet(obj, state.heading);
        state.x = at.x;
        state.y = at.y;
        state.z = at.z;
    }
    // The last leg of the pickup route runs from the pier onto the stern.
    // Start the crossing while the soldier still has footing on the pier.
    if (harborCrossing) {
        for (size_t seat : dynamic) {
            const auto &hull = world.objects[seat];
            if (hull.type != 6252 || !hull.visible)
                continue;
            for (size_t i = actorStart; i < routes.objects.size(); ++i) {
                const auto &o = routes.objects[i];
                if (o.route != 18 || o.waypoint != 2 || o.group != 1 || !squadRunner(o) ||
                    passengerBoat.count(i) || !events.life.alive(o.id))
                    continue;
                auto from = hull.local(Vertex{o.x, o.y, o.z} - hull.position);
                if (std::abs(from.x) > 3.95 || from.y < 1.8 || from.y > 2.3 ||
                    from.z < -12.5 || from.z > -9.)
                    continue;
                for (double x : {-1.2, 0., 1.2}) {
                    Vertex goal{x, 2.4, -7.};
                    if (std::any_of(passengerBoat.begin(), passengerBoat.end(), [&](auto &r) {
                            return r.second.seat == seat && r.second.finish.x == x;
                        }))
                        continue;
                    double drop = 1.;
                    for (const auto &tri : *hull.mesh)
                        drop = std::min(drop, intersect(goal, {0, -1, 0}, tri));
                    if (drop < .15 || drop > .6)
                        continue;
                    goal.y -= drop;
                    Boarding path{seat, from, goal};
                    if (clearRail(path, t, int(i))) {
                        passengerBoat.emplace(i, path);
                        break;
                    }
                }
            }
        }
    }
    for (auto it = swimmers.begin(); it != swimmers.end();) {
        auto i = *it;
        auto &o = routes.objects[i];
        auto last = patrol.lastPoint(routes.objects, i);
        Boarding path;
        if (!last || !events.life.alive(o.id) || !board(t, {o.x, o.y, o.z}, {}, path, last)) {
            ++it;
            continue;
        }
        passengerBoat.emplace(i, path);
        people.swimming(i, false);
        it = swimmers.erase(it);
    }
    for (auto it = passengerBoat.begin(); it != passengerBoat.end();) {
        auto &[i, path] = *it;
        auto &state = routes.objects[i];
        auto &obj = world.objects[path.seat];
        bool launch = harborCrossing && obj.type == 6252;
        if (launch && !events.life.alive(state.id)) {
            leave(state.id);
            it = passengerBoat.erase(it);
            continue;
        }
        if (launch && !path.exiting && path.phase == 1 &&
            (state.route == 19 || state.route == 126)) {
            Boarding exit{path.seat, {path.finish.x, -1.37, -10.5}, path.finish, 0, true};
            if (clearRail(exit, t, int(i)))
                path = exit;
        }
        auto at = path.step(obj, dt);
        if (path.exiting && path.phase == 1) {
            leave(state.id);
            state.x = at.x;
            state.y = at.y;
            state.z = std::max(t.height(at.x, at.y), t.water - 1.37);
            swimmers.insert(i);
            people.swimming(i, true);
            water.current.splash({at.x, at.y, t.water}, .5);
            it = passengerBoat.erase(it);
            continue;
        }
        ++it;
        if (path.phase == 1)
            routes.passengers[state.id] = routes.objects[obj.object].id;
        state.x = at.x;
        state.y = at.y;
        state.z = at.z;
        if (!combat.engaged(i))
            state.heading = routes.objects[obj.object].heading;
    }
    for (auto it = unloading.begin(); it != unloading.end();) {
        size_t i = it->first;
        auto &u = it->second;
        auto &r = ramps.at(u.aircraft);
        auto &v = world.objects[r.instance];
        auto &o = routes.objects[i];
        if (!events.life.alive(o.id)) {
            it = unloading.erase(it);
            continue;
        }
        if (r.open < 1 || (u.delay -= dt) > 0) {
            ++it;
            continue;
        }
        if (people.passenger(world, i) >= 0)
            people.disembark(world, i, combat);
        o.heading = routes.objects[v.object].heading + 180;
        auto &local = u.local;
        local.x += std::clamp(-.045 - local.x, -dt * 3., dt * 3.);
        local.z -= dt * 4.;
        if (local.z >= -6.36415)
            local.y = deck(local.z);
        else {
            u.fall += dt * 9.81;
            local.y -= dt * u.fall;
        }
        auto pos = v.point(local);
        o.x = pos.x;
        o.y = pos.y;
        o.z = pos.z;
        if (local.z >= -6.36415 || o.z > t.surface(o.x, o.y)) {
            ++it;
            continue;
        }
        o.z = t.height(o.x, o.y);
        if (o.z < t.water) {
            water.current.splash({o.x, o.y, t.water}, std::clamp(u.fall * .13, .3, 1.));
            o.z = std::max(o.z, t.water - 1.37);
            swimmers.insert(i);
            people.swimming(i, true);
        }
        leave(o.id);
        it = unloading.erase(it);
    }
    for (auto it = routes.passengers.begin(); it != routes.passengers.end();) {
        int id = it++->first;
        if (!events.life.alive(id))
            leave(id);
    }
    for (auto it = exits.begin(); it != exits.end();) {
        auto &state = routes.objects[it->first];
        auto &j = it->second;
        j.time = std::min(j.duration, j.time + dt);
        auto at = j.at(j.time / j.duration);
        state.x = at.x;
        state.y = at.y;
        state.z = at.z;
        if (j.time == j.duration) {
            leave(state.id);
            it = exits.erase(it);
        } else
            ++it;
    }
}

bool Scene::reboard(const Player &p, const Terrain &t) {
    if (!data || !p.alive || p.carrier || p.posture != Posture::Standing)
        return false;
    auto &d = *data;
    const auto &seat = d.returnSeat;
    if (d.ride.active() || d.climbing || d.roll || !d.immersion.grounded ||
        d.jump.time < d.jump.duration || d.selected != Slot::Primary ||
        d.events.result != EventRuntime::Result::Running)
        return false;
    auto reserved = [&](size_t index, Vertex at) {
        for (size_t j = 0; j < d.team.size(); ++j) {
            if (j == d.current || !d.events.members[j]->alive)
                continue;
            const auto &peer = d.team[j];
            const auto &other = peer.boardingCabin ? peer.returnSeat : peer.ride;
            if (other.index == int(index) &&
                std::hypot(other.feet.x - at.x, other.feet.z - at.z) < .75)
                return true;
        }
        return false;
    };
    // BH01 stops at a ground-level waypoint without issuing a Land
    // order. The player arrived by Humvee and has no saved cabin seat.
    if (!seat.active() && d.pickupCabin) {
        Vertex feet{p.x, p.y, p.z};
        for (size_t index : d.dynamic) {
            const auto &v = d.world.objects[index];
            if (v.type != 1272 || !v.visible || !d.stationary.count(v.object))
                continue;
            const auto &state = d.routes.objects[v.object];
            auto depth = d.routes.gearDepth.find(v.object);
            if (depth == d.routes.gearDepth.end() || state.team != 1 ||
                !d.events.life.alive(state.id))
                continue;
            auto local = v.local(feet - v.position);
            if (std::abs(local.x) < 1.3 || std::abs(local.x) > 3.2 || std::abs(local.z) > 1.8 ||
                std::abs(local.y + depth->second) > .25)
                continue;
            auto foot = v.position - Vertex{0, 0, depth->second};
            if (std::abs(foot.z - t.height(foot.x, foot.y)) > .2 &&
                d.trace(foot + Vertex{0, 0, .2}, {0, 0, -1}, .4, nullptr, v.object, nullptr,
                        true) >= .4)
                continue;
            Vertex cabin{std::copysign(.58, local.x), .95 - depth->second,
                         std::clamp(local.z, -1., 1.35)};
            cabin.y = Carriage::deckSurface(v, cabin);
            if (!std::isfinite(cabin.y) || cabin.y + depth->second < .5)
                continue;
            auto end = v.point(cabin);
            Data::Jump path;
            if (reserved(index, cabin) || end.z - p.z > 1.4 || !d.safeExit(t, v, end, feet, path) ||
                std::abs(p.z - path.to.z) > .25)
                continue;
            d.returnSeat = {};
            d.returnSeat.index = int(index);
            d.returnSeat.ssn = state.id;
            d.returnSeat.feet = cabin;
            d.returnSeat.eyeHeight = 1.45;
            d.returnSeat.pickup = true;
            d.jump = {feet, end, path.duration};
            d.boardingCabin = true;
            return true;
        }
    }
    // The five-ton truck uses a shared rear entry and six bench sockets.
    // Reserve the destination now, but keep meride false during the climb.
    if (!d.truckSeats.empty()) {
        Vertex feet{p.x, p.y, p.z};
        for (size_t index : d.dynamic) {
            const auto &truck = d.world.objects[index];
            if (truck.type != 1290 || !truck.visible || !d.stationary.count(truck.object))
                continue;
            const auto &state = d.routes.objects[truck.object];
            auto here = truck.local(feet - truck.position);
            if (state.team != 1 || !d.events.life.alive(state.id) ||
                std::abs(here.x - d.truckEntry.x) > 1.4 ||
                std::abs(here.z - d.truckEntry.z) > 1.65 || std::abs(here.y) > .65)
                continue;
            for (const auto &socket : d.truckSeats) {
                if (reserved(index, socket.position))
                    continue;
                auto end = truck.point(socket.position);
                Vertex start = feet + Vertex{0, 0, .9};
                auto delta = end - start;
                double length = std::sqrt(dot(delta, delta));
                if (length < .5 || length > 9 ||
                    d.trace(start, delta * (1. / length), length, nullptr,
                            truck.object, nullptr, true) < length)
                    continue;
                d.returnSeat = {};
                d.returnSeat.index = int(index);
                d.returnSeat.ssn = state.id;
                d.returnSeat.feet = socket.position;
                d.returnSeat.seated = true;
                d.returnSeat.pickup = true;
                d.returnSeat.eyeHeight = .59;
                d.jump = {feet, end, .85};
                d.boardingCabin = true;
                return true;
            }
        }
    }
    if (!seat.active())
        return false;
    const auto &hull = d.world.objects.at(seat.index);
    if (!hull.visible || !d.stationary.count(hull.object) || !d.routes.landing.count(hull.object) ||
        (d.pickupCabin && reserved(seat.index, seat.feet)))
        return false;
    Vertex here{p.x, p.y, p.z};
    auto local = hull.local(here - hull.position);
    if (std::abs(local.x) < 1.25 || std::abs(local.x) > 3.2 ||
        std::abs(local.z - seat.feet.z) > 1.15)
        return false;
    // Reverse the checked exit arc. Keep meride false until the player
    // reaches the deck so the departure order cannot start mid-climb.
    Data::Jump path;
    auto deck = hull.point(seat.feet);
    if (deck.z - p.z > 1.4 || !d.safeExit(t, hull, deck, here, path) ||
        std::abs(p.z - path.to.z) > .25)
        return false;
    d.jump = {here, deck, path.duration};
    d.boardingCabin = true;
    return true;
}

bool Scene::dismount(Player &p, const Terrain &t) {
    if (!data || !p.alive || !data->ride.active() || data->wac.seatbelt == 1)
        return false;
    auto &d = *data;
    auto &obj = d.world.objects.at(d.ride.index);
    if (d.rhibLanding && obj.type == 6324 && d.walkingDeck) {
        Data::Boarding path{size_t(d.ride.index), {}, d.ride.feet};
        if (!d.launchSwimmer(path, t))
            return false;
        d.climb = path;
        d.climbing = true;
        d.walkingDeck = false;
        d.ride = {};
        d.routes.carrier = -1;
        p.carrier = 0;
        return true;
    }
    if (obj.type == 6252 && d.walkingDeck) {
        auto feet = d.ride.feet;
        if (feet.z < -5.25 || feet.z > -3. || std::abs(feet.x) < 1. || t.water <= 0)
            return false;
        Data::Boarding path{size_t(d.ride.index), {std::copysign(3.9, feet.x), -1.37, feet.z},
                            feet, 0, true};
        if (!d.clearRail(path, t))
            return false;
        d.climb = path;
        d.climbing = true;
        d.walkingDeck = false;
        d.ride = {};
        d.routes.carrier = -1;
        p.carrier = 0;
        return true;
    }
    if (obj.type == 6284)
        return false; // Walk out through the open cargo door.
    if (RouteRuntime::transport(obj.type) && !d.stationary.count(obj.object))
        return false;
    // Peers submit the exit action on the same tick. Reserve the end
    // of each jump until the passenger can stand there, then use their
    // live position. Slot order is identical on every peer.
    auto occupied = [&](Vertex point) {
        for (size_t i = 0; i < d.team.size(); ++i) {
            if (i == d.current)
                continue;
            const auto &other = *d.events.members.at(i);
            if (other.carrier)
                continue;
            const auto &jump = d.team[i].jump;
            auto feet = jump.time < jump.duration ? jump.to : Vertex{other.x, other.y, other.z};
            if (std::abs(point.z - feet.z) < 1.85 &&
                std::hypot(point.x - feet.x, point.y - feet.y) < .75)
                return true;
        }
        return false;
    };
    if (obj.type == 1290 && d.ride.seated) {
        if (!d.stationary.count(obj.object))
            return false;
        Data::Jump jump;
        auto exit = obj.point(d.truckEntry);
        if (!d.safeExit(t, obj, {p.x, p.y, p.z}, exit, jump) || occupied(jump.to))
            return false;
        d.jump = jump;
        d.ride = {};
        d.routes.carrier = -1;
        p.carrier = 0;
        return true;
    }
    // Search both sides for clear ground. Never eject a player at altitude
    // or into an adjacent vehicle, a building or deep water.
    for (double side : {1., -1.}) {
        bool boat = obj.type == 1256 || obj.type == 6214 || obj.type == 6324;
        for (double offset = 1.8; offset <= (boat ? 5.1 : 2.8); offset += .25) {
            auto exit = obj.point({side * offset, 0, d.ride.feet.z});
            Data::Jump jump;
            if (!d.safeExit(t, obj, {p.x, p.y, p.z}, exit, jump) || occupied(jump.to))
                continue;
            d.jump = jump;
            if (obj.type == 1272 && d.routes.landing.count(obj.object) && !d.ride.armed())
                d.returnSeat = d.ride;
            else
                d.returnSeat = {};
            p.carrier = 0;
            d.ride = {};
            p.usingGun = false;
            d.walkingDeck = false;
            d.effects.gun(d.assets, weaponFile(d.primary));
            d.kick = 0;
            return true;
        }
    }
    return false;
}
} // namespace bhd
