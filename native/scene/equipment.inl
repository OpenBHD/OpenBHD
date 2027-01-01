namespace bhd {
inline bool Scene::Data::nearGun() const {
    if (bow.empty() || !ride.active() ||
        (world.objects[ride.index].type != 6214 && world.objects[ride.index].type != 6324))
        return false;
    auto delta = ride.feet - (socket + useGun);
    return std::hypot(delta.x, delta.z) < 2.55 && std::abs(delta.y) < 1.2;
}

inline void Scene::Data::resupply(const Player &p, Rifle *gun) {
    if (p.carrier || !p.alive)
        return;
    bool packs = !charge.empty() && remaining < packLimit;
    bool ammo = gun && !gun->mounted() && gun->magazine + gun->reserve < gun->profile.total;
    if (!packs && !ammo)
        return;
    for (auto i : ammoBoxes) {
        auto &v = world.objects[i];
        auto &box = routes.objects[v.object];
        if (!v.visible || !events.life.alive(box.id) || std::abs(p.z - box.z) > 1.3 ||
            std::hypot(p.x - box.x, p.y - box.y) > 1.35)
            continue;
        if (!events.life.apply({0, 22, 0, box.id, -1, -1, -1, 0}))
            continue;
        v.visible = false;
        if (packs)
            remaining = packLimit;
        if (ammo)
            gun->reserve = gun->profile.total - gun->magazine;
        break;
    }
}

GunPrompt Scene::gunPrompt(const Player &p, double pitch) const {
    if (!data || !p.alive || data->ride.armed())
        return {};
    bool bow = data->walkingDeck && data->nearGun() && p.carrier == data->ride.ssn;
    if (!bow && !data->ride.canUseMinigun(p))
        return {};
    const auto &ride = data->ride;
    const auto &obj = data->world.objects.at(ride.index);
    // Anchor above the same UseGun point that decides reach and occupancy.
    auto anchor = bow ? data->socket + data->useGun : ride.handle;
    auto delta = obj.point(anchor + Vertex{0, .17, 0}) - ride.eye(obj, p);
    auto forward = facing(p.heading);
    double z = dot(delta, forward);
    if (z <= .01)
        return {};
    double x = worldLens * (delta.x * forward.y - delta.y * forward.x) / z;
    double y = worldLens * (std::tan(pitch * degree) - delta.z / z);
    return {x, y, std::abs(x) < 2 && std::abs(y) < .48, bow};
}

std::string Scene::equipped() const {
    return data->ride.armed() ? data->ride.weapon : data->primary;
}

bool Scene::toggleBowGun(Player &p) {
    if (!data || !p.alive || !p.carrier)
        return false;
    auto &d = *data;
    if (d.ride.hasMinigun()) {
        if (!d.ride.toggleMinigun(p, d.routes.objects[d.routes.carrier].heading))
            return false;
        d.effects.gun(d.assets, d.ride.armed() ? "minigun.3di" : weaponFile(d.primary));
    } else if (d.ride.weapon == "ug50cal") {
        d.ride.weapon.clear();
        p.usingGun = false;
        d.walkingDeck = true;
        d.effects.gun(d.assets, weaponFile(d.primary));
    } else {
        if (!d.walkingDeck || !d.nearGun() || !d.fifty || d.gun.empty())
            return false;
        d.ride.weapon = "ug50cal";
        d.ride.mount = d.socket;
        d.ride.camera = d.gunEye;
        p.usingGun = true;
        p.heading = d.routes.objects[d.routes.carrier].heading;
        d.walkingDeck = false;
        d.effects.gun(d.assets, "b50_1st.3di");
    }
    d.kick = 0;
    d.fired = -10;
    return true;
}

bool Scene::friendlyInSight(const Terrain &t, const Player &p, double pitch) const {
    if (!data || !p.alive)
        return false;
    auto &d = *data;
    auto camera = d.camera(p);
    d.shake(camera, pitch);
    auto origin = eye(camera, t);
    auto ray = facing(camera.heading);
    ray.z = std::tan(pitch * degree);
    ray = unitNormal(ray);
    // Only pay for an occlusion query when a live allied model overlaps
    // the aim ray. Include the visible crew, excluding the player's mount.
    double limit = 0;
    for (const auto &v : d.world.objects) {
        if (!v.visible || v.object == d.routes.carrier || size_t(v.object) < d.actorStart)
            continue;
        auto &o = d.routes.objects[v.object];
        if (o.team != 1 || !d.events.life.alive(o.id))
            continue;
        auto offset = v.position - origin;
        double along = dot(offset, ray);
        auto delta = offset - ray * along;
        if (along > 0 && dot(delta, delta) <= v.radius * v.radius)
            limit = std::max(limit, along + v.radius);
    }
    if (!limit)
        return false;
    int hit;
    d.cast(t, origin, ray, std::min(800., limit), -1, hit);
    if (hit < 0 || size_t(hit) < d.actorStart)
        return false;
    auto &o = d.routes.objects[hit];
    return o.team == 1 && d.events.life.alive(o.id);
}

Scene::Slot Scene::slot() const { return data ? data->selected : Slot::Primary; }

int Scene::charges() const { return data ? data->remaining : 0; }

bool Scene::select(const Player &p, Slot choice) {
    if (!data || !p.alive || data->ride.armed() ||
        data->events.result != EventRuntime::Result::Running ||
        (choice != Slot::Primary && (p.carrier || data->trigger.empty())) ||
        (choice == Slot::Charge && !data->remaining && data->planted.empty()))
        return false;
    data->selected = choice;
    return true;
}

bool Scene::useEquipment(const Terrain &t, const Player &p, double pitch) {
    if (!data || !p.alive || data->grip.active() || p.carrier || data->ride.armed() ||
        data->events.result != EventRuntime::Result::Running ||
        (t.water > 0 && p.z + p.eyeHeight() <= t.water))
        return false;
    auto &d = *data;
    if (d.detonate || d.elapsed - d.used < .6)
        return false;
    if (d.selected == Slot::Detonator && !d.planted.empty()) {
        d.detonate = true;
    } else if (d.selected == Slot::Charge && d.remaining) {
        // Sweep a short toss to the first obstruction, then let the pack
        // settle on the floor, including roof and sandbag geometry.
        auto camera = d.camera(p);
        auto start = eye(camera, t);
        auto dir = facing(camera.heading);
        dir.z = std::tan(std::clamp(pitch, -80., 80.) * degree);
        dir = dir * (1. / std::sqrt(dot(dir, dir)));
        int hit;
        auto point = start + dir * std::max(0., d.cast(t, start, dir, 2.6, -1, hit) - .12);
        double drop = std::min(point.z - t.surface(point.x, point.y),
                               d.trace(point, {0, 0, -1}, 12., nullptr, -1, nullptr, true));
        if (drop >= 12. || drop < -.05)
            return false;
        point.z += .07 - drop;
        d.planted.push_back(point);
        --d.remaining;
    } else
        return false;
    d.used = d.elapsed;
    return true;
}

bool Scene::fire(const Terrain &t, const Player &p, double pitch) {
    if (!data || !p.alive || data->grip.active() || data->events.result != EventRuntime::Result::Running ||
        (t.water > 0 && !p.carrier && p.z + p.eyeHeight() <= t.water))
        return false;
    auto &d = *data;
    if (d.selected != Slot::Primary)
        return false;
    d.fired = d.elapsed;
    ++d.shots;
    d.people.gunshot(d.routes.objects, d.events.life, p, d.elapsed);
    d.kick = .09;
    if (d.current == d.local)
        d.effects.fire(d.elapsed);
    auto camera = d.camera(p);
    d.shake(camera, pitch);
    auto ray = facing(camera.heading);
    ray.z = std::tan(pitch * degree);
    ray = ray * (1. / std::sqrt(dot(ray, ray)));
    auto o = eye(camera, t);
    if (d.current != d.local) {
        d.effects.shot(d.elapsed, o + ray * .75, o + ray * .32, {ray.y, -ray.x, 0});
        Object report;
        report.team = 1;
        report.x = p.x;
        report.y = p.y;
        report.z = p.z;
        d.reports.push_back(report);
    }
    int index;
    Vertex normal{};
    bool head = false;
    auto end = d.cast(t, o, ray, 800, -1, index, &normal, &head);
    if (d.competitive && d.shootPeer(o, ray, end, 34))
        return true;
    auto hit = o + ray * end;
    if (index < 0 && end < 800 && t.water > 0 && hit.z <= t.water &&
        t.height(hit.x, hit.y) < t.water) {
        d.water.current.splash({hit.x, hit.y, t.water}, .62);
        return false;
    }
    int damage = d.ride.armed()              ? 65
                 : d.primary == "WPN_Barret" ? 100
                 : d.primary == "WPN_M21"    ? 55
                                             : 34;
    // Separate actor damage from the provisional vehicle penetration rules.
    if (d.retailDamage && !d.ride.armed() && index >= 0 && size_t(index) >= d.actorStart)
        damage = rifleProfile(d.primary).actorDamage() * (head ? 3 : 1);
    if (index >= 0 && end < 800 && index != d.routes.carrier)
        d.events.contact(EventRuntime::Contact::Hit, 10000, d.routes.objects[index].id);
    if (end >= 800 || !d.strike(index, o + ray * end, normal, damage, 1, false, 0, true))
        return false;
    ++d.hits;
    return true;
}
} // namespace bhd
