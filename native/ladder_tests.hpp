#pragma once
#include "ladder.hpp"
#include "session.hpp"
#include <cassert>

namespace bhd::qa {
// Isolate movement from combat. Positions come from the installed mesh.
// Both participants share the scene but use separate input and climb state.
inline void roofAccess(const std::filesystem::path &root, Mission m, const Terrain &t) {
    for (auto &o : m.objects)
        if (o.team == 2) o.attributes |= 1;
    auto place = [](Player &p, Vertex at, Vertex aim) {
        p.x = at.x;
        p.y = at.y;
        p.z = at.z;
        p.heading = std::atan2(aim.x, aim.y) * 57.29577951308232;
    };
    auto near = [](const Player &p, Vertex at) {
        return std::hypot(p.x - at.x, p.y - at.y, p.z - at.z) < .02;
    };
    for (bool rotate : {false, true}) {
        if (rotate)
            for (auto &o : m.objects)
                if (o.type == 1119) o.heading += 90;
        Session game;
        game.begin(root, m, t, false);
        auto &scene = game.scene;
        auto &objects = scene.world()->objects;
        std::vector<RoofLadder> ladders;
        for (size_t i = 0; i < objects.size(); ++i)
            RoofLadder::collect(ladders, i, objects[i]);
        assert(ladders.size() == 2);
        // Cover one opening in a private mesh. The shaft test must
        // reject it without suppressing the other ladder.
        auto blocked = objects.at(ladders.front().instance);
        auto mesh = std::make_shared<std::vector<Triangle>>(*blocked.mesh);
        auto center = blocked.local(ladders.front().lip - blocked.position);
        center.y -= 1.;
        Triangle lid{};
        lid.a = center + Vertex{-1, 0, -1};
        lid.b = center + Vertex{1, 0, -1};
        lid.c = center + Vertex{0, 0, 1};
        mesh->push_back(lid);
        blocked.mesh = mesh;
        std::vector<RoofLadder> usable;
        RoofLadder::collect(usable, 0, blocked);
        assert(usable.size() == 1 && dot(usable[0].foot - ladders[1].foot,
                                         usable[0].foot - ladders[1].foot) < .0001);
        auto &p = game.player;
        Player guest(m.start);
        scene.team({&p, &guest}, 0);
        const auto &other = ladders.back();
        place(guest, other.foot, other.outward * -1.);
        scene.participant(1);
        scene.move(guest, t, .05, 0, 0, 0);
        for (int i = 0; i < 10; ++i) scene.move(guest, t, .05, 1, 0, 0);
        assert(std::abs(guest.z - other.foot.z - 1.) < .02);
        scene.participant(0);
        for (auto &l : ladders) {
            assert(std::abs(l.foot.z - 49.446) < .03 && std::abs(l.roof.z - 54.646) < .03);
            double dt = rotate ? .016 : .1;
            auto advance = [&](int direction) { scene.move(p, t, dt, direction, 0, 0); };
            auto start = l.foot + l.outward * .55;
            place(p, start, l.outward * -1.);
            advance(0);
            for (int i = 0; i < int(1. / dt); ++i) advance(1);
            assert(p.z > l.foot.z + 1 && p.z < l.roof.z);
            double height = p.z;
            advance(0);
            assert(std::abs(p.z - height) < .0001);
            assert(!scene.jump(p, t) && !scene.changePosture(p, Posture::Prone));
            int ammo = game.rifle.magazine;
            auto frame = game.input(Action::Frame, dt);
            frame.held = true;
            bool fired = game.apply(t, frame);
            assert(!fired && game.rifle.magazine == ammo);
            for (int i = 0; i < int(1. / dt); ++i) advance(-1);
            assert(near(p, start));
            for (int i = 0; i < int(5. / dt) && !near(p, l.roof); ++i) advance(1);
            assert(near(p, l.roof));
            advance(0);
            p.heading += 180;
            for (int i = 0; i < int(5. / dt) && !near(p, l.foot); ++i) advance(1);
            assert(near(p, l.foot));
        }
        scene.participant(1);
        scene.move(guest, t, .1, 1, 0, 0);
        assert(std::abs(guest.z - other.foot.z - 1.2) < .02);
        guest.alive = false;
        scene.move(guest, t, .1, 1, 0, 0);
        assert(std::abs(guest.z - other.foot.z - 1.2) < .02);
    }
}
} // namespace bhd::qa
