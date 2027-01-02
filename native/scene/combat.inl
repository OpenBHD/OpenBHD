namespace bhd {
inline bool Scene::Data::strike(int index, Vertex point, Vertex normal, int points, int team,
                                bool explosive, int weaponSource, bool playerAttack) {
    if (index >= 0) {
        const auto &obj = routes.objects[index];
        // Provisional hull armour. Rifle fire chips a Humvee but cannot
        // penetrate the LAV. Both take the full exposed blast.
        bool hull = armedHumvee(obj.type) || obj.type == 1216;
        if (hull && !explosive)
            points = obj.type == 1216 ? 0 : points / 25;
        // The unarmoured technical and the two radio units can be
        // hit directly. Lifecycle enforces the mission protection flag.
        if (obj.type == 1239 && !explosive)
            points /= 5;
        // Provisional attrition for the TS04 riflemen. Limit this to
        // their direct hits, leaving passenger and player fire unchanged.
        bool airHit = weaponSource == 6305 && obj.type == 1272 && obj.team != team;
        if (airHit)
            points = 2;
        if ((airHit || obj.type == 1048 || obj.type == 1631 || obj.type == 1632 ||
             (obj.type == 1239 && obj.team != team) ||
             (explosive && (demolitionTarget(obj.type) || parkedTechnical(obj.type))) ||
             ((hull || obj.type == 1232) && obj.team != team)) &&
            events.life.damageStructure(obj.id,
                                        obj.type == 1232 ? std::max(1, points / 25) : points)) {
            effects.hit(elapsed, point, normal, true);
            if (!events.life.alive(obj.id) && obj.type != 1868)
                effects.blast(elapsed, point);
            return true;
        }
        if (obj.type == 2151 || obj.type == 2152)
            return true;
        if (size_t(index) >= actorStart) {
            // Only a solo player's own shot or charge can cause a team kill.
            const bool friendly = obj.team == team;
            if ((range && !(retailDamage && playerAttack)) ||
                (friendly && (!playerAttack || !events.members.empty() || legacyAllyProtection)) ||
                !events.life.alive(obj.id) ||
                events.life.indestructible(obj.id))
                return false;
            int before = combat.health(index);
            bool killed = combat.damage(index, points);
            // SSN condition 6 counts the entire hit, including overkill.
            events.healthLoss(obj.id, retailDamage ? points : before - combat.health(index));
            if (killed) {
                events.life.kill(obj.id);
                if (friendly) {
                    routes.objects[index].alive = false;
                    events.result = EventRuntime::Result::RedWin;
                }
            }
            return true;
        }
    }
    effects.hit(elapsed, point, normal,
                index >= 0 && routes.controls(index));
    return false;
}

// Scripted artillery has no shooter or team. Share blast occlusion,
// sound and provisional falloff with rockets, without faking an SSN.
inline void Scene::Data::burst(Player &p, const Terrain &t, Vertex center, int source, int hit,
                               Vertex point, Vertex ray, bool satchel) {
    Object sound;
    sound.type = -1;
    sound.x = point.x;
    sound.y = point.y;
    sound.z = point.z;
    reports.push_back(sound);
    effects.blast(elapsed, point, satchel);
    int team = satchel ? 1 : source < 0 ? -1 : routes.objects[source].team;
    auto contact = [&](int ssn) {
        if (satchel)
            events.contact(EventRuntime::Contact::Hit, 10000, ssn);
        else if (source >= 0)
            events.contact(EventRuntime::Contact::Hit, routes.objects[source].id, ssn);
    };
    if (hit >= 0)
        contact(routes.objects[hit].id);
    if (hit == -2)
        contact(10000);
    // Offset toward the incoming side so a solid wall shields its
    // far side. Ignore the victim's own mesh for the occlusion ray.
    auto exposed = [&](Vertex victim, int index) {
        if (index == hit)
            return Rockets::damage(0);
        auto origin = point - ray * .04;
        auto delta = victim - origin;
        double distance = std::sqrt(dot(delta, delta));
        int damage = Rockets::damage(satchel ? distance * .5 : distance);
        if (!damage || distance < .01)
            return damage;
        int blocker = -1;
        return cast(t, origin, delta * (1. / distance), distance, index, blocker) < distance
                   ? 0
                   : damage;
    };
    for (const auto &v : world.objects) {
        if ((v.type != 1232 && v.type != 1239 && v.type != 1631 && v.type != 1632 &&
             v.type != 1048 && !(satchel && parkedTechnical(v.type)) &&
             !demolitionTarget(v.type) && !armedHumvee(v.type) &&
             v.type != 1216) ||
            !v.visible)
            continue;
        int damage = exposed(v.point({0, v.type == 1232 ? -1.2 : 1., 0}), v.object);
        // A rope bridge has its origin down in the river. Test the
        // actual deck beneath the settled pack, including the far end
        // of a span. A charge on the bank must not hit a submerged pivot.
        if (v.type == 6274) {
            damage = 0;
            if (satchel) {
                auto local = v.local(point - v.position);
                for (const auto &tri : *v.mesh)
                    if (intersect(local, {0, -1, 0}, tri) < .15) {
                        damage = Rockets::damage(0);
                        break;
                    }
            }
        }
        // One charge in the BH18 emplacement takes out both tubes,
        // including the one behind the internal barricade. Keep the
        // wider demolition radius separate from personnel damage.
        if (satchel && (v.type == 1868 || v.type == 6325)) {
            auto delta = v.position - point;
            damage = dot(delta, delta) <= 100 ? 150 : 0;
        }
        if (damage && events.life.alive(routes.objects[v.object].id)) {
            if (satchel)
                contact(routes.objects[v.object].id);
            strike(v.object, point, ray * (-1), damage, team, true);
        }
    }
    if (source < 0 || team == 2) {
        Combat::explosion(p, exposed(center, -2), point);
        for (auto *peer : events.members)
            if (peer != &p && peer->alive)
                Combat::explosion(*peer, exposed(eye(*peer, t) - Vertex{0, 0, .6}, -3), point);
    }
    for (size_t i = actorStart; i < routes.objects.size(); ++i) {
        auto &o = routes.objects[i];
        if ((!satchel && o.team == team) || !events.life.alive(o.id))
            continue;
        int damage = exposed({o.x, o.y, o.z + 1}, int(i));
        if (damage)
            strike(int(i), point, ray * (-1), damage, team, true, 0, satchel);
    }
}

inline void Scene::Data::artillery(Player &p, const Terrain &t, const WacRuntime::Strike &order) {
    Vertex point{order.x, order.y, order.z}, down{0, 0, -1};
    if (order.kind == WacRuntime::Strike::Flashbang)
        return missionFx.flashbang(elapsed, point);
    if (order.kind == WacRuntime::Strike::Smoke)
        return missionFx.smokeGrenade(elapsed, point);
    int hit = -1;
    if (order.kind == WacRuntime::Strike::Mortar) {
        // A vertical strike stops at the first roof, deck or ground.
        double floor = t.surface(point.x, point.y);
        point.z = floor + 256.;
        point.z -= trace(point, down, 256., &hit, -1, nullptr, true);
        if (hit < 0 && t.water > 0 && floor == t.water)
            water.current.splash(point, 1.);
    }
    burst(p, t, eye(camera(p), t) - Vertex{0, 0, .6}, -1, hit, point, down);
}

inline void Scene::Data::projectiles(Player &p, const Terrain &t, double dt) {
    const auto center = eye(camera(p), t) - Vertex{0, 0, .6};
    rockets.step(
        dt,
        [&](int source, Vertex o, Vertex ray, double length, int &hit) {
            auto end = cast(t, o, ray, length, source, hit);
            // The local player has no third-person instance in the world.
            // Test a vertical stack of spheres against the same segment.
            for (double h : {-.62, 0., .42}) {
                auto offset = center + Vertex{0, 0, h} - o;
                double along = dot(offset, ray);
                double square = .32 * .32 - dot(offset, offset) + along * along;
                if (square < 0 || along < 0)
                    continue;
                auto contact = std::max(0., along - std::sqrt(square));
                if (contact < end) {
                    end = contact;
                    hit = -2;
                }
            }
            return end;
        },
        [&](Vertex a, Vertex b) { effects.rocket(elapsed, a, b); },
        [&](int source, int hit, Vertex point, Vertex ray) {
            burst(p, t, center, source, hit, point, ray);
        });
}

inline void Scene::Data::gunRuns(const Terrain &t, double dt) {
    if (dt <= 0 || primaryGuns.empty())
        return;
    for (auto i : dynamic) {
        const auto &v = world.objects[i];
        if (v.type != 1232 || !v.visible)
            continue;
        const auto &o = routes.objects[v.object];
        auto u = events.life.find(o.id);
        if (!u || !u->firing || u->land || u->dead)
            continue;
        double &due = nextSalvo[v.object];
        due = std::max(due, elapsed - dt);
        double pitch = u->firingAngle * degree;
        auto ray = v.direction({0, std::sin(pitch), std::cos(pitch)});
        // Fire from both PRIM controls. WAC target explosions are
        // independent of the straight gun rays and their first hits.
        while (due < elapsed - 1e-9) {
            reports.push_back(o);
            for (auto mount : primaryGuns) {
                auto tip = v.point(mount);
                effects.shot(due, tip, tip, v.direction({mount.x < 0 ? -1. : 1., 0, 0}));
                int index = -1;
                Vertex normal{};
                auto end = cast(t, tip, ray, 500, v.object, index, &normal);
                if (end >= 500)
                    continue;
                if (index >= 0)
                    events.contact(EventRuntime::Contact::Hit, o.id, routes.objects[index].id);
                auto at = tip + ray * end;
                if (index < 0 && t.water > 0 && at.z <= t.water &&
                    t.height(at.x, at.y) < t.water)
                    water.current.splash(at, .55);
                else
                    strike(index, at, normal, 40, o.team);
            }
            due += .08;
        }
    }
}

inline void Scene::Data::fight(Player &p, const Terrain &t, double dt) {
    gunRuns(t, dt);
    projectiles(p, t, dt);
    auto active = [&](int i) {
        int id = routes.objects[i].id;
        if (auto seat = gunners.find(i); seat != gunners.end()) {
            const auto &v = world.objects[seat->second];
            if (armedHumvee(v.type) && !events.life.alive(routes.objects[v.object].id))
                return false;
        }
        return (!passengerBoat.count(i) || passengerBoat.at(i).phase == 1) &&
               !descending.count(i) && !unloading.count(i) && !swimmers.count(i) &&
               events.life.alive(id);
    };
    auto visible = [&](int source, int target, Vertex o, Vertex ray) {
        if (events.life.blind(routes.objects[source].id))
            return false;
        double length = std::sqrt(dot(ray, ray));
        int i;
        auto end = cast(t, o, ray * (1. / length), length, source, i);
        if (i != target && end < length)
            return false;
        if (combat.target(source) != target)
            events.contact(EventRuntime::Contact::Seen, routes.objects[source].id,
                           target == int(routes.objects.size()) ? 10000
                                                                : routes.objects[target].id);
        return true;
    };
    auto shot = [&](int source, Vertex o, Vertex ray, double distance, bool player) {
        reports.push_back(routes.objects[source]);
        if (auto it = gunners.find(source); it != gunners.end()) {
            auto tip =
                emplacements.muzzle(world.objects[it->second], routes.objects[source].heading);
            auto aim = o + ray * distance;
            o = tip;
            ray = unitNormal(aim - tip);
            distance = std::sqrt(dot(aim - tip, aim - tip));
        }
        if (routes.objects[source].type == Rockets::soldier) {
            rockets.launch(source, o, ray);
            return false;
        }
        effects.shot(elapsed, o + ray * .75, o + ray * .32, {ray.y, -ray.x, 0});
        int i;
        Vertex normal{};
        double limit = player ? distance : std::max(distance, 320.);
        auto end = cast(t, o, ray, limit, source, i, &normal);
        if (end >= limit) {
            if (player)
                events.contact(EventRuntime::Contact::Hit, routes.objects[source].id, 10000);
            return player;
        }
        if (i >= 0)
            events.contact(EventRuntime::Contact::Hit, routes.objects[source].id,
                           routes.objects[i].id);
        strike(i, o + ray * end, normal, 25, routes.objects[source].team, false,
               routes.objects[source].type);
        return false;
    };
    combat.step(dt, p, eye(camera(p), t), routes.objects, active, visible, shot, &events.life, &events.members);
    for (size_t i = actorStart; i < routes.objects.size(); ++i) {
        int target = combat.target(i);
        if (target < 0 || !active(i) || !combat.engaged(i))
            continue;
        if (target == int(routes.objects.size()) ? p.alive : active(target))
            events.contact(EventRuntime::Contact::Targeted, routes.objects[i].id,
                           target == int(routes.objects.size()) ? 10000
                                                                : routes.objects[target].id);
    }
}
} // namespace bhd
