namespace bhd {
// World, route and script data are shared. The movement solver and renderer
// always refer to the active participant's private first-person state.
void Scene::participant(size_t slot) {
    auto &d = *data;
    if (slot == d.current) return;
    auto exchange = [&](Data::Personal &a) {
        using std::swap;
        swap(d.ride, a.ride);
        swap(d.returnSeat, a.returnSeat);
        swap(d.routes.carrier, a.carrier);
        swap(d.walkingDeck, a.walkingDeck);
        swap(d.boardingCabin, a.boardingCabin);
        swap(d.climbing, a.climbing);
        swap(d.climb, a.climb);
        swap(d.grip, a.grip);
        swap(d.jump, a.jump);
        swap(d.immersion, a.immersion);
        swap(d.velocity, a.velocity);
        swap(d.kick, a.kick);
        swap(d.gait, a.gait);
        swap(d.stride, a.stride);
        swap(d.fired, a.fired);
        swap(d.lean, a.lean);
        swap(d.turnFraction, a.turnFraction);
        swap(d.roll, a.roll);
        swap(d.selected, a.selected);
    };
    exchange(d.team.at(d.current));
    exchange(d.team.at(slot));
    d.current = slot;
}

void Scene::team(const std::vector<Player *> &players, size_t local, bool revive) {
    auto &d = *data;
    d.events.members = players;
    d.local = local;
    if (local)
        d.effects.gun(d.assets, weaponFile(d.primary));
    d.team.resize(players.size());
    d.soldier = loadRig(d.assets, "delta01.3di");
    d.idlePose = loadMotion(d.assets, "dt1idlea.bad");
    d.runPose = loadMotion(d.assets, "dt1runf.bad");
    d.kneelPose = loadMotion(d.assets, "dt1kneel.bad");
    d.seatedPose = loadMotion(d.assets, "dv_sit_i.bad");
    if (revive)
        d.fallenPose = loadMotion(d.assets, "dt1death.bad");
    d.held.emplace(d.assets, d.primary);
    if (!d.ride.active()) return;
    const auto &obj = d.world.objects.at(d.ride.index);
    for (size_t i = 1; i < players.size(); ++i) {
        auto &p = *players[i];
        Vertex offset = obj.local(Vertex{p.x, p.y, p.z} - obj.position);
        if (std::hypot(offset.x, offset.z) > 6 || std::abs(offset.y) > 5)
            continue;
        auto &seat = d.team[i];
        seat.carrier = d.routes.carrier;
        seat.ride.index = d.ride.index;
        seat.ride.ssn = p.carrier = d.ride.ssn;
        seat.ride.passenger(obj, offset, d.walkingDeck);
        auto at = obj.point(seat.ride.feet);
        p.x = at.x;
        p.y = at.y;
        p.z = at.z;
        seat.walkingDeck = d.walkingDeck;
        seat.yaw = std::atan2(obj.s, obj.c);
    }
}

void Scene::versus(bool teams) {
    data->competitive = true;
    data->teamDeathmatch = teams;
}

// Move the active state out before discarding a casualty's momentum and posture.
void Scene::respawn(size_t slot) {
    auto &d = *data;
    if (slot == d.current) participant(slot ? 0 : 1);
    d.team.at(slot) = Data::Personal{};
}

// Trace only up to the first world impact. A friendly body blocks a shot
// without taking damage. Co-op never enters this path.
bool Scene::Data::shootPeer(Vertex origin, Vertex ray, double limit, int damage) {
    size_t victim = current;
    for (size_t i = 0; i < events.members.size(); ++i) {
        const auto &p = *events.members[i];
        if (i == current || !p.alive) continue;
        auto forward = facing(p.heading);
        auto shift = Vertex{forward.y, -forward.x, 0} * (team[i].lean * .55);
        auto base = Vertex{p.x, p.y, p.z};
        auto sphere = [&](Vertex center, double radius) {
            auto v = center - origin;
            double along = dot(ray, v);
            double discriminant = along * along + radius * radius - dot(v, v);
            if (discriminant < 0 || along < 0) return;
            double entry = std::max(0., along - std::sqrt(discriminant));
            if (entry < limit) {
                victim = i;
                limit = entry;
            }
        };
        double height = p.eyeHeight();
        sphere(base + shift + Vertex{0, 0, height}, .17);
        if (p.posture == Posture::Prone) {
            for (int n = -3; n <= 1; ++n)
                sphere(base + forward * (.31 * n) + Vertex{0, 0, .22}, .24);
        } else {
            for (double z = .21; z < height - .05; z += .25)
                sphere(base + shift * (z / height) + Vertex{0, 0, z}, .26);
        }
    }
    if (victim == current) return false;
    if (!teamDeathmatch || victim % 2 != current % 2) {
        Combat::explosion(*events.members[victim], damage, origin);
        ++hits;
    }
    return true;
}

void Scene::leader(size_t slot) { data->lead = slot; }

// Check the short step from the leader before using an automatic
// formation offset. A marker can be in free space across a thin wall.
bool Scene::clearFormation(const Player &leader, const Player &candidate) const {
    Vertex step{candidate.x - leader.x, candidate.y - leader.y, candidate.z - leader.z};
    double distance = std::sqrt(dot(step, step));
    if (distance < .001) return true;
    for (double height : {.48, 1.1, 1.68}) {
        Vertex origin{leader.x, leader.y, leader.z + height};
        if (data->trace(origin, step * (1 / distance), distance, nullptr, -1, nullptr, true) < distance)
            return false;
    }
    return true;
}

bool Scene::canRevive(size_t helper, size_t fallen, const Terrain &t) const {
    const auto &d = *data;
    auto grounded = [&](size_t i) {
        const auto &p = *d.events.members.at(i);
        if (p.carrier || p.submerged || (t.water > 0 && p.z < t.water))
            return false;
        if (i == d.current)
            return d.immersion.grounded && !d.climbing && d.jump.time >= d.jump.duration;
        const auto &slot = d.team.at(i);
        return slot.immersion.grounded && !slot.climbing && slot.jump.time >= slot.jump.duration;
    };
    if (!grounded(helper) || !grounded(fallen)) return false;
    auto &a = *d.events.members[helper];
    auto &b = *d.events.members[fallen];
    Vertex origin{a.x, a.y, a.z + std::min(a.eyeHeight(), .9)};
    auto ray = Vertex{b.x, b.y, b.z + .3} - origin;
    for (double f : {.25, .5, .75}) {
        auto point = origin + ray * f;
        if (t.height(point.x, point.y) > point.z) return false;
    }
    double distance = std::sqrt(dot(ray, ray));
    return distance < .001 || d.trace(origin, ray * (1 / distance), distance,
                                       nullptr, -1, nullptr, true) >= distance;
}

inline void Scene::Data::poseTeam() {
    for (size_t i = 0; i < events.members.size(); ++i) {
        if (i == current) continue;
        auto &peer = team[i];
        auto &p = *events.members[i];
        auto &model = peer.body;
        if (p.alive) peer.fell = -1;
        model.visible = p.alive || (!p.carrier && fallenPose.duration() > 0);
        if (!model.visible) continue;
        model.position = {p.x, p.y, p.z};
        model.c = std::cos(p.heading * degree);
        model.s = std::sin(p.heading * degree);
        if (!p.alive) {
            if (peer.fell < 0) peer.fell = elapsed;
            double age = std::min(elapsed - peer.fell, std::nextafter(fallenPose.duration(), 0.));
            model.mesh = std::make_shared<std::vector<Triangle>>(
                soldier.pose(fallenPose.sample(soldier, age)));
            continue;
        }
        if (peer.ride.weapon == "h50cal" && peer.ride.armed()) {
            // The gunner stands in the hatch. Anchor the eyes to the gun
            // camera and leave the carried rifle stowed while on the .50.
            const auto &hull = world.objects.at(peer.ride.index);
            model.position = peer.ride.eye(hull, p) - facing(p.heading) * .28 -
                             Vertex{0, 0, 1.68};
            model.mesh = std::make_shared<std::vector<Triangle>>(
                soldier.pose(idlePose.sample(soldier, elapsed)));
            continue;
        }
        if (p.carrier)
            model.position.z += peer.ride.hipHeight;
        const Motion &clip = p.carrier ? seatedPose : p.posture != Posture::Standing ? kneelPose
                              : peer.stride > .15 ? runPose : idlePose;
        auto pose = clip.sample(soldier, elapsed);
        auto mesh = soldier.pose(pose);
        held->append(mesh, soldier, pose);
        model.mesh = std::make_shared<std::vector<Triangle>>(std::move(mesh));
    }
}
} // namespace bhd
