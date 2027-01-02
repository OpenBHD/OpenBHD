namespace bhd {
// Render-only pose. Never move the actual player, seats or collision geometry.
void Scene::Data::deathView(const Terrain &t, Player &camera, double &pitch, double age) {
    if (!attemptedDeathRig) {
        attemptedDeathRig = true;
        try {
            soldier = loadRig(assets, "delta01.3di");
            fallenPose = loadMotion(assets, camera.carrier ? "dt1deagb.bad" : "deadknee.bad");
        } catch (const std::runtime_error &) {
            // Keep the transition usable on installations missing the actor rig.
            fallenPose = {};
        }
    }
    auto &body = casualty;
    const bool mounted = camera.carrier != 0;
    auto forward = facing(camera.heading);
    Vertex feet{camera.x, camera.y, camera.z};
    if (mounted && ride.active()) {
        feet = ride.eye(world.objects.at(ride.index), camera) - Vertex{0, 0, 1.68};
        // Clear the gunner's hatch before dropping to the ground.
        feet = feet - forward * (3.6 * std::min(1., age / .85));
        feet.z = std::max(t.height(feet.x, feet.y), feet.z - 2.5 * age * age);
    }
    body.position = feet;
    body.c = forward.y;
    body.s = forward.x;
    const double duration = fallenPose.duration();
    const double fall = std::clamp(age / (mounted ? 1.75 : 3.2), 0., 1.);
    if (duration > 0 && (fall != lastFall || !body.mesh)) {
        const double sample = std::min(fall * duration, std::nextafter(duration, 0.));
        body.mesh = std::make_shared<std::vector<Triangle>>(soldier.pose(fallenPose.sample(soldier, sample)));
        lastFall = fall;
    }

    if (mounted) camera.heading -= 90.;
    auto behind = facing(camera.heading) * -1.;
    const double lower = std::clamp((age - (mounted ? .55 : 1.85)) / .65, 0., 1.);
    Vertex centre = feet + Vertex{0, 0, 1.15 - .9 * std::min(1., fall * 1.35)};
    // The ejection clip has its own vertical translation above the hatch.
    // Aim at the torso and keep the carrier from shortening the camera arm.
    if (mounted) centre.z += 1.4 * (1. - lower);
    const int exclude = mounted && ride.active() ? world.objects.at(ride.index).object : -1;
    const double reach = mounted ? 3.2 : 4.4 - 1.55 * std::min(1., age);
    const double distance = std::max(.1, trace(centre, behind, reach, nullptr, exclude, nullptr, true) - .1);
    Vertex eyePoint = centre + behind * distance;
    eyePoint.z = std::max(t.height(eyePoint.x, eyePoint.y) + .25,
                          feet.z + 1.5 - 1.13 * lower + (mounted ? 2. * (1. - lower) : 0.));
    camera.x = eyePoint.x;
    camera.y = eyePoint.y;
    camera.carrier = -1;
    camera.z = eyePoint.z - camera.eyeHeight();
    pitch = std::atan2(centre.z - eyePoint.z, distance) / degree;
}
} // namespace bhd
