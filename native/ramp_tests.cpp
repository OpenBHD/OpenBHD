#include "raster.hpp"
#include <cassert>
#include <iostream>

using namespace bhd;

int main(int argc, char **argv) {
    if (argc < 2)
        return 0;
    Mission m;
    Object aircraft;
    aircraft.type = 6284;
    aircraft.heading = 90;
    aircraft.x = 17;
    aircraft.y = -25;
    aircraft.z = 12;
    m.objects = {aircraft, aircraft};
    auto world = loadWorld(argv[1], m);
    auto &v = world.objects.at(0);
    assert(v.helicopter() && v.joints.size() == 3);
    auto &hinge = v.joints.back();
    assert(hinge.kind == Joint::cargoRamp);
    auto near = [](Vertex a, Vertex b) {
        auto d = a - b;
        return dot(d, d) < 1.e-8;
    };
    assert(near(hinge.pivot, {-.0038, 1.1096, -3.5516}));
    Vertex tip{-.0451, 2.5938, -6.158};
    auto deck = [&] {
        double height = -INFINITY;
        for (const auto &t : *v.mesh)
            if (t.joint == 3)
                height = std::max(height, 4. - intersect({-.1, 4, -6.3}, {0, -1, 0}, v.posed(t)));
        return height;
    };
    bool found = false;
    for (const auto &t : *v.mesh)
        if (t.joint == 3 && (near(t.a, tip) || near(t.b, tip) || near(t.c, tip)))
            found = true;
    assert(found && !std::isfinite(deck()));
    v.pose(1, 2, 3, .4);
    auto rotor = v.joints.front().x;
    assert(near(hinge.apply(tip), tip));
    v.ramp(.5);
    auto mid = hinge.apply(tip);
    assert(mid.y < 1.36 && mid.y > 1.34 && mid.z < -6.54);
    v.ramp(1.2);
    auto opened = hinge.apply(tip);
    assert(near(opened, {-.0451, .06761, -6.36415}));
    assert(near(hinge.apply(hinge.pivot), hinge.pivot));
    assert(near(v.point(opened), {10.63585, -24.9549, 12.06761}));
    assert(near(v.joints.front().x, rotor) && deck() > .07 && deck() < .1);
    assert(near(world.objects[1].joints.back().apply(tip), tip));
    v.pose(3, 7, 9, -.1);
    assert(near(hinge.apply(tip), opened));
    v.ramp(-.5);
    assert(near(hinge.apply(tip), tip) && !std::isfinite(deck()));
    std::cout << "MH53 cargo ramp passed\n";
}
