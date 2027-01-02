namespace bhd {
inline Scene::Data::Data(const std::filesystem::path &root, const Mission &m, const Terrain &terrain)
    : info(loadBriefing(root, m)), events(m), wac(m, root), world(loadWorld(root, m)),
      patrol(m), nav(root, m), combat(m),
      rockets(!m.launcherRules()), assets(root), actorStart(m.actorStart), routes(m),
      wheels(m.objects.size()), range(m.code == "BH00"),
      legacyAllyProtection(m.legacyAllyProtection), retailDamage(m.retailDamage()) {
    rhibLanding = m.profile == SimulationProfile::Current && m.code == "TS06";
    harborCrossing = m.code == "TS01" && routes.harborBoat(6252);
    bridgeSteps = m.profile == SimulationProfile::Current &&
                  std::any_of(m.objects.begin(), m.objects.end(),
                              [](const Object &o) { return o.type == 6275; });
    events.manageOrders();
    dialogue.load(root, m);
    wac.weather.sky = {101, 138, 165};
    wac.weather.fog = wac.weather.skyFog = {228, 217, 194};
    wac.weather.ground = {128, 128, 128};
    wac.weather.sun = {255, 255, 255};
    Environment env;
    if (!m.environment.empty()) {
        env.load(root, m, wac.weather);
        evening = m.environment.rfind("dusk", 0) == 0;
        sky.load(root, env.first, env.second);
    }
    ride.board(root, m, world, routes.carrier);
    emplacements.load(root, world);
    for (const auto &obj : world.objects) {
        if (!obj.helicopter())
            continue;
        auto pivot = obj.joints.front().pivot;
        double radius = 0;
        for (const auto &tri : *obj.mesh)
            if (tri.joint == 1)
                for (auto v : {tri.a, tri.b, tri.c})
                    radius = std::max(radius, std::hypot(v.x - pivot.x, v.z - pivot.z));
        bladeRadius.emplace(obj.object, radius);
    }
    if (MaterialLoad::current)
        rigid.prepare(world);
    for (size_t i = 0; i < world.objects.size(); ++i) {
        auto &v = world.objects[i];
        if (v.type == 6284)
            ramps.emplace(m.objects[v.object].id, Ramp{i});
        if (ropeAircraft(v.type))
            lines.emplace(m.objects[v.object].id, Line{i});
    }
    if (!lines.empty())
        cable.load(root);
    people.load(root, m, terrain, world, combat);
    for (size_t i = actorStart; i < m.objects.size(); ++i) {
        int seat = people.passenger(world, i);
        if (seat >= 0)
            routes.passengers.emplace(m.objects[i].id,
                                      m.objects[world.objects[seat].object].id);
    }
    for (size_t seat = 0; seat < world.objects.size(); ++seat) {
        const auto &v = world.objects[seat];
        if (!armedHumvee(v.type) || v.object == routes.carrier || !v.visible)
            continue;
        const auto &truck = m.objects[v.object];
        size_t gunner = SIZE_MAX;
        for (size_t i = actorStart; i < m.objects.size(); ++i) {
            const auto &o = m.objects[i];
            // Several allied gunners start on neutral vehicles.
            if ((truck.team && o.team != truck.team) || !events.life.alive(o.id) ||
                actorModel(o.type).empty() || routes.passengers.count(o.id) ||
                !emplacements.onTurret(v, {o.x, o.y, o.z},
                                       truck.group > 0 && routes.controls(v.object)))
                continue;
            if (gunner != SIZE_MAX) {
                gunner = SIZE_MAX;
                break;
            }
            gunner = i;
        }
        if (gunner == SIZE_MAX)
            continue;
        combat.arm(gunner);
        people.manGun(gunner, true);
        gunners[gunner] = seat;
        routes.passengers.emplace(m.objects[gunner].id, truck.id);
    }
    wildlife.load(root, m, world);
    grass.load(root, m);
    indexWorld();
    pickupCabin = m.profile == SimulationProfile::Current;
    if (m.profile == SimulationProfile::Current &&
        std::any_of(dynamic.begin(), dynamic.end(),
                    [&](size_t i) { return world.objects[i].type == 1290; })) {
        bool entry = false;
        for (const auto &pt : sockets(root, "f5tond.3di")) {
            if (pt.name == "e1") {
                truckEntry = pt.position;
                entry = true;
            }
            if (pt.name.size() == 2 && pt.name[0] == 's' &&
                pt.name[1] >= '1' && pt.name[1] <= '6')
                truckSeats.push_back(pt);
        }
        if (!entry || truckSeats.size() != 6)
            truckSeats.clear();
        std::sort(truckSeats.begin(), truckSeats.end(), [](const Socket &a, const Socket &b) {
            return a.position.z < b.position.z;
        });
    }
    if (m.profile == SimulationProfile::Current) {
        for (size_t i = 0; i < world.objects.size(); ++i) {
            const auto &obj = world.objects[i];
            for (size_t j = 0; j < obj.joints.size(); ++j)
                if (obj.joints[j].kind == Joint::door)
                    doors.push_back({i, j});
        }
    }
    // A helicopter marker can be inside the roof it lands on. Resolve
    // the supporting surface once and keep the wheels clear of it.
    for (const auto &v : world.objects)
        if ((RouteRuntime::transport(v.type) || v.type == 1232) && routes.controls(v.object)) {
            if (v.type == 1232 && primaryGuns.empty()) {
                for (const auto &pt : sockets(root, "fah6a.3di"))
                    if (pt.name == "prim")
                        primaryGuns.push_back(pt.position);
                if (primaryGuns.size() != 2)
                    throw std::runtime_error("Missing AH-6 gun controls");
            }
            double depth = 0;
            for (const auto &tri : *v.mesh)
                depth = std::max({depth, -tri.a.y, -tri.b.y, -tri.c.y});
            routes.gearDepth[v.object] = depth;
        }
    if (!routes.gearDepth.empty())
        for (size_t i = 0; i < m.objects.size(); ++i) {
            const auto &o = m.objects[i];
            if (o.type != 6005)
                continue;
            double floor = terrain.height(o.x, o.y);
            double drop =
                trace({o.x, o.y, o.z + 1.}, {0, 0, -1}, 6., nullptr, -1, nullptr, true);
            if (drop < 6.)
                floor = std::max(floor, o.z + 1. - drop);
            routes.support[i] = floor;
        }
    // Editor markers are often a metre above street level, including
    // the three soldiers at the BH08 spawn. Resolve a short drop once,
    // preserving rooftops, elevated spawns and vehicle passengers.
    for (auto &actor : world.objects) {
        if (size_t(actor.object) < actorStart || actor.type == 1550)
            continue;
        auto &o = routes.objects[actor.object];
        double floor = terrain.height(o.x, o.y);
        // In TS01 the ground patrols at Foxtrot and the village have
        // marker heights up to 2.49 m below the rendered terrain.
        // The eastern 6305 in the aircraft range is 4.62 m below
        // grade. A buried muzzle cannot see the helicopter overhead.
        bool groundShooter = o.type == 6305 && m.profile == SimulationProfile::Current;
        if ((harborCrossing || groundShooter) && o.team == 2 && o.route == 0 && o.z < floor &&
            floor >= terrain.water && initialCarrier(m, o) < 0) {
            actor.position.z = o.z = floor;
            continue;
        }
        if (o.z <= floor + .03 || o.z > floor + 1.6 || floor < terrain.water ||
            initialCarrier(m, o) >= 0)
            continue;
        auto distance = trace({o.x, o.y, o.z + .05}, {0, 0, -1}, o.z + .05 - floor, nullptr,
                              actor.object, nullptr, true);
        actor.position.z = o.z = o.z + .05 - distance;
    }
    lamps.load(world);
    effects.load(root);
    fires.load(root, m);
    missionFx.load(root, m);
    bool sabre = m.code.substr(0, 2) == "TS";
    bool jungle = sabre && m.code <= "TS05";
    fifty = ride.weapon == "h50cal" || ride.weapon == "ug50cal";
    auto mountFile = fifty ? "b50_1st.3di" : ride.weapon + ".3di";
    effects.gun(root, ride.armed() ? mountFile : weaponFile(m.primary));
    if (ride.armed()) {
        if (fifty)
            mounted.load(root, mountFile, sabre, jungle);
        gun = modelMesh(root, mountFile);
        if (gun.empty())
            throw std::runtime_error("Missing mounted gun " + ride.weapon);
    }
    if (ride.hasMinigun() && !ride.armed())
        gun = modelMesh(root, "minigun.3di");
    if (std::any_of(world.objects.begin(), world.objects.end(),
                    [](auto &obj) { return obj.type == 6214 || obj.type == 6324; })) {
        auto read = [&](const char *file, const char *name) {
            for (auto &point : sockets(root, file))
                if (point.name == name)
                    return point.position;
            throw std::runtime_error(std::string("Missing RHIB control ") + name);
        };
        socket = read("rhib.3di", "ewep01");
        gunEye = read("ug50cal.3di", "camera");
        useGun = read("ug50cal.3di", "usegun");
        bow = modelMesh(root, "ug50cal.3di");
        if (!ride.armed() && !ride.hasMinigun() && sabre) {
            fifty = true;
            mounted.load(root, "b50_1st.3di", sabre, jungle);
            gun = modelMesh(root, "b50_1st.3di");
        }
    }
    for (size_t i = 0; i < world.objects.size(); ++i)
        if (world.objects[i].type == 2042)
            ammoBoxes.push_back(i);
    if (m.satchels) {
        remaining = packLimit;
        bool ts = m.code.substr(0, 2) == "TS", jungle = ts && m.code <= "TS05";
        chargeHands.load(root, "stch_1st.3di", ts, jungle);
        triggerHands.load(root, "det_1st.3di", ts, jungle);
        charge = modelMesh(root, "stch_1st.3di");
        trigger = modelMesh(root, "det_1st.3di");
        pack = modelMesh(root, "stch_3ad.3di");
    }
    primary = m.primary;
    hands.load(root, weaponFile(primary), m.code.substr(0, 2) == "TS",
               m.code >= "TS01" && m.code <= "TS05");
    weapon = modelMesh(root, weaponFile(primary));
    if (weapon.empty())
        throw std::runtime_error("Unsupported primary " + primary);
}

void Scene::load(const std::filesystem::path &root, const Mission &m, const Terrain &terrain,
                 bool enhanced) {
    MaterialLoad loading(enhanced);
    data = std::make_shared<Data>(root, m, terrain);
    data->enhanced = enhanced;
    if (enhanced) {
        Rigid::refine(data->weapon, weaponFile(data->primary));
        Rigid::refine(data->gun);
    }
    status = m.title;
    nightVision = m.code == "BH08";
}
} // namespace bhd
