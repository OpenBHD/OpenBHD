namespace bhd {
// A single leg ray sees the next riser beyond the current tread as a
// wall. Probe the floor in short increments before accepting the climb.
inline bool Scene::Data::stairStep(Player &p, Vertex direction, double distance, double head,
                                  int obstacle) const {
    if (!immersion.grounded || p.carrier || p.posture == Posture::Prone ||
        obstacle < 0 || !mapBuilding(routes.objects[obstacle].type))
        return false;
    Vertex feet{p.x, p.y, p.z};
    // Sample both the new foot position and the 30 cm forward clearance.
    // A 14 cm interval catches each tread of the 25 cm radio station stairs.
    double floor = p.z, landing = p.z;
    for (double along = 0; along < distance + .3;) {
        double end = along < distance ? distance : distance + .3;
        along = std::min(end, along + .14);
        auto at = feet + direction * along;
        at.z = floor + .34;
        int support = -1;
        Vertex normal{};
        double down = trace(at, {0, 0, -1}, .4, &support, -1, &normal);
        if (support != obstacle || normal.z < .68 * std::sqrt(dot(normal, normal)))
            return false;
        double next = at.z - down;
        if (next > p.z + along * 1.05 + .27)
            return false;
        if (along <= distance) {
            at.z = next + .1;
            if (next > floor && trace(at, {0, 0, 1}, head) < head)
                return false;
            landing = next;
        }
        floor = next;
    }
    // A low wall with flat ground behind it is not a staircase.
    if (floor < p.z + .47) return false;
    for (double height : {head * (1.1 / 1.68), head}) {
        auto origin = feet + Vertex{0, 0, height};
        if (trace(origin, direction, distance + .3) < distance + .3)
            return false;
    }
    p.z = landing;
    return true;
}

inline void Scene::Data::indexWorld() {
    cells.clear();
    ladders.clear();
    dynamic.clear();
    for (size_t i = 0; i < world.objects.size(); ++i) {
        const auto &obj = world.objects[i];
        RoofLadder::collect(ladders, i, obj);
        double r = obj.radius + 2;
        if (size_t(obj.object) >= actorStart ||
            routes.controls(obj.object) || r > 70) {
            dynamic.push_back(i);
            continue;
        }
        for (int x = cell(obj.position.x - r); x <= cell(obj.position.x + r); ++x)
            for (int y = cell(obj.position.y - r); y <= cell(obj.position.y + r); ++y)
                cells[{x, y}].push_back(i);
    }
}

inline double Scene::Data::trace(Vertex origin, Vertex ray, double limit, int *index, int exclude,
                                 Vertex *normal, bool sceneryOnly, bool *head) const {
    const auto *shooter = !sceneryOnly && exclude >= 0 && size_t(exclude) < routes.objects.size()
                              ? events.life.find(routes.objects[exclude].id)
                              : nullptr;
    auto test = [&](const Instance &obj) {
        if (!obj.visible || obj.object == exclude ||
            (sceneryOnly && size_t(obj.object) >= actorStart))
            return;
        if ((obj.type >= 2085 && obj.type <= 2100) || obj.type == 2304)
            return;
        auto off = origin - obj.position;
        auto closest = off + ray * std::clamp(-dot(off, ray) / dot(ray, ray), 0., limit);
        if (dot(closest, closest) > obj.radius * obj.radius)
            return;
        auto local = obj.local(off), dir = obj.local(ray);
        // The TS04 ambush sits inside the crossed leaf cards of tt03a.
        // Keep its solid branches and trunk. Only combat rays from the
        // riflemen pass through the foliage, never ground/support traces.
        bool leaves = obj.type == 6194 && shooter && shooter->type == 6305;
        for (const auto &tri : *obj.mesh) {
            if (leaves && tri.cutout)
                continue;
            auto dist =
                tri.joint ? intersect(local, dir, obj.posed(tri)) : intersect(local, dir, tri);
            if (dist < limit) {
                limit = dist;
                if (head) *head = tri.head;
                if (index)
                    *index = obj.object;
                if (normal) {
                    auto face = obj.posed(tri);
                    auto n = cross(face.b - face.a, face.c - face.a);
                    n = obj.point(n) - obj.position;
                    *normal = dot(n, ray) > 0 ? n * (-1) : n;
                }
            }
        }
    };
    if (limit * limit * dot(ray, ray) <= 4) {
        auto it = cells.find({cell(origin.x), cell(origin.y)});
        if (it != cells.end())
            for (auto i : it->second)
                test(world.objects[i]);
        for (auto i : dynamic)
            test(world.objects[i]);
    } else
        for (auto &obj : world.objects)
            test(obj);
    return limit;
}

// Ray is a unit vector. Distances are in world metres.
inline double Scene::Data::cast(const Terrain &t, Vertex o, Vertex ray, double limit, int source,
                                int &index, Vertex *normal, bool *head) const {
    index = -1;
    double end = trace(o, ray, limit, &index, source, normal, false, head);
    for (double z = .05; z < end; z += .2) {
        auto v = o + ray * z;
        if (v.z <= t.surface(v.x, v.y)) {
            index = -1;
            if (normal)
                *normal = {0, 0, 1};
            return z;
        }
    }
    return end;
}
} // namespace bhd
