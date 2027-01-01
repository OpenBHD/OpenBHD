namespace bhd {
inline bool Scene::Data::useLadder(Player &p, double dt, double forward, double turn) {
    if (grip.active() && grip.index >= ladders.size()) grip = {};
    if (ladders.empty() || p.carrier || roll || p.posture != Posture::Standing ||
        climbing || jump.time < jump.duration)
        return false;
    Vertex feet{p.x, p.y, p.z};
    if (!grip.active()) {
        if (!immersion.grounded || forward <= 0 || dt <= 0) return false;
        for (size_t i = 0; i < ladders.size(); ++i) {
            auto &l = ladders[i];
            if (!world.objects[l.instance].visible) continue;
            bool down = std::abs(p.z - l.roof.z) < .25;
            auto offset = feet - (down ? l.roof : l.foot);
            auto approach = l.outward * (down ? 1. : -1.);
            if (std::abs(offset.z) > .25 || dot(offset, offset) > .75 * .75 ||
                dot(facing(p.heading), approach) < .72 || dot(offset, approach) > .27 ||
                std::abs(cross(offset, approach).z) > .42)
                continue;
            grip = {i, 0, down, feet};
            break;
        }
        if (!grip.active()) return false;
    }
    auto &l = ladders[grip.index];
    if (!world.objects[l.instance].visible) {
        grip = {};
        return false;
    }
    p.step(dt, 0, 0, turn);
    velocity = 0;
    immersion.grounded = false;
    // Traverse the lip above the last rung before stepping down onto
    // the roof. Include the approach so reversing also returns to it.
    Vertex edge{l.roof.x, l.roof.y, l.lip.z};
    std::array<Vertex, 5> path{grip.start, l.foot, l.lip, edge, l.roof};
    if (grip.descending) path = {grip.start, l.roof, edge, l.lip, l.foot};
    double next = std::max(0., grip.distance + 2. * dt * std::clamp(forward, -1., 1.));
    double remaining = next;
    Vertex to = path.back();
    bool finish = true;
    for (size_t i = 1; i < path.size(); ++i) {
        auto delta = path[i] - path[i - 1];
        double length = std::sqrt(dot(delta, delta));
        if (remaining < length) {
            to = path[i - 1] + delta * (remaining / length);
            finish = false;
            break;
        }
        remaining -= length;
    }
    auto delta = to - feet;
    double travel = std::sqrt(dot(delta, delta));
    // A script can reposition the building. Release the climber instead
    // of carrying them across the map when the collision index changes.
    if (travel > 2. * dt + 1.e-6) {
        grip = {};
        return false;
    }
    if (travel > 1.e-7) {
        for (double height : {.08, .9, 1.68}) {
            if (trace(feet + Vertex{0, 0, height}, delta * (1. / travel), travel) < travel) {
                if (grip.distance == 0) {
                    grip = {};
                    immersion.grounded = true;
                }
                return true;
            }
        }
    }
    p.x = to.x;
    p.y = to.y;
    p.z = to.z;
    grip.distance = next;
    if (!next || finish) {
        grip = {};
        immersion.grounded = true;
    }
    return true;
}
} // namespace bhd
