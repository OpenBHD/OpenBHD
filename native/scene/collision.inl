namespace bhd {
inline void Scene::Data::indexWorld() {
    cells.clear();
    ladders.clear();
    dynamic.clear();
    for (size_t i = 0; i < world.objects.size(); ++i) {
        const auto &obj = world.objects[i];
        RoofLadder::collect(ladders, i, obj);
        double r = obj.radius + 2;
        if (size_t(obj.object) >= actorStart ||
            RouteRuntime::vehicle(routes.objects[obj.object]) || r > 70) {
            dynamic.push_back(i);
            continue;
        }
        for (int x = cell(obj.position.x - r); x <= cell(obj.position.x + r); ++x)
            for (int y = cell(obj.position.y - r); y <= cell(obj.position.y + r); ++y)
                cells[{x, y}].push_back(i);
    }
}

inline double Scene::Data::trace(Vertex origin, Vertex ray, double limit, int *index, int exclude,
                                 Vertex *normal, bool sceneryOnly) const {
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
        for (const auto &tri : *obj.mesh) {
            auto dist =
                tri.joint ? intersect(local, dir, obj.posed(tri)) : intersect(local, dir, tri);
            if (dist < limit) {
                limit = dist;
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
                                int &index, Vertex *normal) const {
    index = -1;
    double end = trace(o, ray, limit, &index, source, normal);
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
