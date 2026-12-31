#include "flotation.hpp"
#include <cassert>
using namespace bhd;
int main() {
    Player walker(Object{});
    Immersion waterline;
    walker.z = 3.5;
    waterline.breathe(walker, 4, .1);
    assert(!walker.submerged);
    walker.setPosture(Posture::Prone);
    for (int i = 0; i < 5; ++i)
        walker.step(.1, 0, 0, 0);
    waterline.breathe(walker, 4, .1);
    assert(walker.submerged && walker.breath < 1);
    walker.setPosture(Posture::Crouching);
    walker.step(.25, 0, 0, 0);
    waterline.breathe(walker, 4, .1);
    assert(!walker.submerged);
    Terrain t;
    t.water = 4;
    Current field;
    field.advance(t, 0, 0, 0);
    field.splash({0, 0, 4}, 1);
    field.advance(t, 0, 0, .1);
    auto center = field.sample(0, 0);
    assert(center.height < 0 && center.foam > .6);
    field.advance(t, -4, 0, 0);
    assert(field.sample(0, 0).height == center.height);
    field.advance(t, -4, 0, .1);
    assert(field.sample(.75, 0).height < 0);
    field.advance(t, 90, 0, 0);
    assert(field.sample(90, 0).height == 0);
    field.advance(t, 0, 0, 0);
    assert(field.sample(0, 0).height == 0);
    Instance boat{0, 6214, {0, 0, 4}, 1, 0, 5, {}};
    Flotation hull;
    hull.step(boat, field, 4, 0, .1, .5);
    assert(field.sample(0, -5.75).foam > 0);
    for (int i = 1; i < 50; i++) {
        field.advance(t, 0, 0, .1);
        hull.step(boat, field, 4, i * .1, .1, 0);
        assert(std::abs(boat.position.z - 4) < .15);
    }
    assert(std::abs(hull.heave) > .0001);
    assert(std::abs(hull.pitch) > .00001 && std::abs(hull.roll) > .00001);
    boat.s = .6;
    boat.c = .8;
    Vertex deck{1.1, 1.2, -4.1};
    auto err = boat.local(boat.point(deck) - boat.position) - deck;
    assert(dot(err, err) < 1e-20);
    Current calm;
    Flotation tilt;
    calm.advance(t, 0, 0, 0);
    for (int i = 0; i < 20; i++)
        tilt.step(boat, calm, 4, .82, .05, 0);
    assert(std::abs(tilt.roll) < .05 && std::abs(tilt.pitch) < .04);
    Player p(Object{});
    Immersion immersion;
    double speed = 0;
    p.z = 6;
    for (int i = 0; i < 90; i++) {
        field.advance(t, 0, 0, .1);
        immersion.step(p, speed, 0, 4, field, 0, .1);
        if (i == 7)
            assert(field.sample(0, 0).foam > .5);
    }
    assert(!immersion.grounded && std::abs(p.z - 2.63) < .005);
    assert(immersion.rate(p, 4) < .4);
    for (int i = 0; i < 470; ++i) {
        immersion.step(p, speed, 0, 4, field, 0, .1, -.7);
        immersion.breathe(p, 4, .1);
    }
    assert(p.submerged && p.z == 0 && !p.breath && p.health == 90);
    for (int i = 0; i < 100; ++i) {
        immersion.step(p, speed, 0, 4, field, 0, .1, i < 15 ? .7 : 0.);
        immersion.breathe(p, 4, .1);
    }
    assert(!p.submerged && p.breath == 1 && std::abs(p.z - 2.63) < .005);
    p.carrier = 1;
    immersion.breathe(p, 10, 60);
    assert(p.alive && p.breath == 1);
    p.carrier = 0;
    immersion.breathe(p, 10, 60);
    assert(!p.alive && !p.health);
    immersion.step(p, speed, 3.7, 4, field, .3, .1);
    assert(immersion.grounded && p.z == 3.7 && field.sample(0, 0).foam > .2);
    immersion.step(p, speed, 4.1, 4, field, .3, .1);
    assert(immersion.grounded && immersion.rate(p, 4) == 1);
}
