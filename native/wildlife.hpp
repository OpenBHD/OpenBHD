#pragma once
#include "events.hpp"
#include "current.hpp"
#include "motion.hpp"
#include "raster.hpp"
#include "terrain.hpp"
#include <map>

namespace bhd {
// People owns the original actor instances and death animation. Reuse
// those slots for live crocodiles so bullets hit the same skinned mesh.
class Wildlife {
    static constexpr double degree = .017453292519943295;
    enum Clip { Idle, Rest, Walk, Swim, Bite, Lunge, Count };
    struct Sequence {
        Motion clip;
        double speed = 0, contact = 0;
    };
    struct Animal {
        size_t object, instance;
        Clip clip = Idle;
        double time = 0;
        bool struck = false;
        int frame = -1;
        double bottom = 0;
        std::shared_ptr<std::vector<Triangle>> mesh{};
    };
    struct Redirect {
        size_t prerequisite, object;
        int route;
        double delay, due = -1;
    };
    using Point = std::pair<int, int>;
    std::map<Point, size_t> markers;
    std::vector<Animal> animals;
    std::vector<Redirect> redirects;
    std::array<Sequence, Count> sequences;
    Rig rig;
    double elapsed = 0;

    void sequence(const std::filesystem::path &root, Clip id, const char *file) {
        auto &s = sequences[id];
        auto data = gpp::read(root, file);
        s.clip = Motion(data, gpp::read(root, "crocrset.bad"));
        if (s.clip.sample(rig, 0).size() != 23)
            throw std::runtime_error("Unexpected crocodile skeleton");
        uint32_t frames, offset;
        std::memcpy(&frames, data.data() + 12, 4);
        std::memcpy(&offset, data.data() + 64, 4);
        if (!frames || size_t(offset) + 24ull * frames > data.size())
            throw std::runtime_error("Invalid crocodile animation");
        if (id == Walk || id == Swim) {
            // The forward delta in the BAD root keys sets the travel
            // per stride. The extra loop-end key is excluded.
            for (size_t i = 0; i < frames; ++i) {
                float d;
                std::memcpy(&d, data.data() + offset + 24 * i + 8, 4);
                s.speed += d;
            }
            s.speed /= s.clip.duration();
            if (!(s.speed > 0 && s.speed < 10))
                throw std::runtime_error("Invalid crocodile stride");
        }
        if (id == Bite || id == Lunge) {
            // BN05 and BN06 pivot at the two jaws. Use the first closing
            // frame of each stock clip, and allow at most one hit.
            for (size_t i = 1; i < frames; ++i) {
                auto pose = s.clip.sample(rig, i / 30.);
                if (dot(pose[4].z, pose[5].z) > .99) {
                    s.contact = i / 30.;
                    break;
                }
            }
        }
    }
    void dispatch(std::vector<Object> &objects, const EventRuntime &events) {
        for (auto &r : redirects) {
            if (r.due < 0 && r.prerequisite < events.triggered.size() &&
                events.triggered[r.prerequisite])
                r.due = elapsed + r.delay;
            if (r.due < 0 || r.due > elapsed + 1e-9)
                continue;
            r.due = INFINITY;
            auto &o = objects.at(r.object);
            int number = -1;
            double best = INFINITY;
            for (auto it = markers.lower_bound({r.route, 0});
                 it != markers.end() && it->first.first == r.route; ++it) {
                if (it->second >= objects.size()) {
                    number = -1;
                    break;
                }
                auto &wp = objects[it->second];
                double d = std::hypot(wp.x - o.x, wp.y - o.y);
                if (d < best) {
                    best = d;
                    number = it->first.second;
                } else if (d == best)
                    number = -1;
            }
            if (number >= 0) {
                o.route = r.route;
                o.waypoint = number;
            }
        }
    }
    static void select(Animal &a, Clip clip) {
        if (a.clip == clip)
            return;
        a.clip = clip;
        a.time = 0;
        a.frame = -1;
        a.struck = false;
    }
    void advance(Animal &a, Object &o, const std::vector<Object> &objects, const Terrain &terrain,
                 const EventRuntime &events, Player &p, double dt) {
        double dx = p.x - o.x, dy = p.y - o.y;
        double distance = std::hypot(dx, dy);
        double h = terrain.height(o.x, o.y);
        bool wet = terrain.water > h;
        double height = std::max(h, terrain.water);
        bool canAttack = p.alive && !p.carrier && o.team == 2 && !events.life.blind(o.id) &&
                         p.z < height + 1. && p.z + (wet ? 1.68 : 1.) > height &&
                         distance <= o.attackDistance;
        bool attacking = a.clip == Bite || a.clip == Lunge;
        if (attacking && a.time >= sequences[a.clip].clip.duration()) {
            select(a, wet ? Rest : Idle);
            attacking = false;
        }
        if (!attacking) {
            bool move = false;
            if (canAttack)
                move = distance > 1.95;
            else {
                auto it = markers.find({o.route, o.waypoint});
                if (it != markers.end() && it->second < objects.size()) {
                    const auto &wp = objects[it->second];
                    dx = wp.x - o.x;
                    dy = wp.y - o.y;
                    distance = std::hypot(dx, dy);
                    move = distance > std::max(.01, double(wp.waypointDistance));
                    if (!move &&
                        (wp.advancement == -1 ||
                         (wp.advancement >= 0 && size_t(wp.advancement) < events.triggered.size() &&
                          events.triggered[wp.advancement])))
                        ++o.waypoint;
                }
            }
            // Turn rate and bite damage are provisional. Retain the BMS
            // attack radius and avoid snapping around to hit a target.
            double turn = 0;
            if ((move || canAttack) && distance > .001) {
                double desired = std::atan2(dx, dy) / degree;
                turn = std::remainder(desired - o.heading, 360.);
                o.heading += std::clamp(turn, -115. * dt, 115. * dt);
            }
            if (canAttack && !move && std::abs(turn) < 25)
                select(a, wet ? Lunge : Bite);
            else if (move && std::abs(turn) < 50) {
                select(a, wet ? Swim : Walk);
                double step = std::min(distance, dt * sequences[a.clip].speed);
                double x = o.x + step * std::sin(o.heading * degree);
                double y = o.y + step * std::cos(o.heading * degree);
                if (std::abs(terrain.surface(x, y) - height) < .35) {
                    o.x = x;
                    o.y = y;
                }
            } else
                select(a, wet ? Rest : Idle);
        }
        a.time += dt;
        if ((a.clip == Bite || a.clip == Lunge) && !a.struck && sequences[a.clip].contact > 0 &&
            a.time >= sequences[a.clip].contact) {
            a.struck = true;
            if (canAttack && distance <= 2. &&
                dx * std::sin(o.heading * degree) + dy * std::cos(o.heading * degree) >
                    .75 * distance) {
                p.health = std::max(0, p.health - 25);
                p.alive = p.health > 0;
                p.hurt = .5;
                p.hurtHeading = std::atan2(-dx, -dy) / degree;
            }
        }
    }
    void update(Animal &a, Object &o, Instance &instance, const Terrain &terrain) {
        auto &clip = sequences[a.clip].clip;
        double t = a.time;
        if (a.clip == Bite || a.clip == Lunge)
            t = std::min(t, std::nextafter(clip.duration(), 0.));
        int frame = int(std::fmod(t, clip.duration()) * 30.);
        if (frame != a.frame) {
            a.frame = frame;
            *a.mesh = rig.pose(clip.sample(rig, t));
            a.bottom = 0;
            for (auto &tri : *a.mesh)
                a.bottom = std::min({a.bottom, tri.a.y, tri.b.y, tri.c.y});
        }
        instance.mesh = a.mesh;
        double ground = terrain.height(o.x, o.y);
        o.z = std::max(terrain.water, ground - a.bottom);
        instance.position = {o.x, o.y, o.z};
        instance.c = std::cos(o.heading * degree);
        instance.s = std::sin(o.heading * degree);
    }

  public:
    size_t size() const { return animals.size(); }
    void load(const std::filesystem::path &root, const Mission &m, const World &world) {
        *this = Wildlife{};
        for (size_t i = 0; i < world.objects.size(); ++i) {
            auto &obj = world.objects[i];
            if (obj.type != 1550 || obj.object < 0 || size_t(obj.object) < m.actorStart ||
                size_t(obj.object) >= m.objects.size() || m.objects[obj.object].type != 1550)
                continue;
            Animal a{size_t(obj.object), i};
            a.mesh = std::make_shared<std::vector<Triangle>>();
            a.time = (m.objects[a.object].id & 3) * .25;
            animals.push_back(std::move(a));
        }
        if (animals.empty())
            return;
        rig = loadRig(root, "croc.3di");
        sequence(root, Idle, "crc_idle.bad");
        sequence(root, Rest, "crc_srst.bad");
        sequence(root, Walk, "crc_walk.bad");
        sequence(root, Swim, "crc_swim.bad");
        sequence(root, Bite, "crc_atk1.bad");
        sequence(root, Lunge, "crc_satk.bad");
        for (size_t i = 0; i < m.objects.size(); ++i) {
            auto &o = m.objects[i];
            if (o.type != 6005 || o.route <= 0 || o.route >= 125)
                continue;
            auto [it, unique] = markers.emplace(Point{o.route, o.waypoint}, i);
            if (!unique)
                it->second = m.objects.size();
        }
        // BH03 uses a delayed single-event dependency followed by six
        // nearest-point redirects. One list is empty in the retail BMS.
        for (auto &e : m.events) {
            if (e.flags || e.interval || e.delay < 0 || e.triggers.size() != 1)
                continue;
            auto &t = e.triggers.front();
            if ((t[0] != 0 && t[0] != 2) || t[3] < 0 ||
                t != Record{t[0], 3, 0, t[3], -1, -1, -1, 0})
                continue;
            for (auto &cmd : e.actions)
                if (cmd[4] > 0 && cmd[4] < 125 &&
                    cmd == Record{0, 19, 0, cmd[3], cmd[4], -1, -1, 0})
                    for (auto &a : animals)
                        if (m.objects[a.object].id == cmd[3])
                            redirects.push_back(
                                {size_t(t[3]), a.object, cmd[4], e.delay / (64. * 65536)});
        }
    }
    void step(double dt, const Terrain &terrain, World &world, std::vector<Object> &objects,
              Player &p, const EventRuntime &events, Current *current = nullptr) {
        if (animals.empty() || dt < 0 || dt > 60 || !std::isfinite(dt))
            return;
        dispatch(objects, events);
        while (dt > 1e-10) {
            double tick = std::min(dt, 1. / 30);
            for (auto &a : animals) {
                auto &o = objects.at(a.object);
                if (!events.life.alive(o.id))
                    continue;
                double x = o.x, y = o.y;
                bool struck = a.struck;
                advance(a, o, objects, terrain, events, p, tick);
                if (current && terrain.water > terrain.height(o.x, o.y)) {
                    double dx = o.x - x, dy = o.y - y;
                    double travel = std::hypot(dx, dy);
                    if (travel > 0) {
                        current->push(o.x, o.y, -travel * .68, travel * .24);
                        current->push(x - dx / travel, y - dy / travel, travel * .63, travel * .23);
                    }
                    if (!struck && a.struck && a.clip == Lunge) {
                        double h = o.heading * degree;
                        current->splash({o.x + std::sin(h), o.y + std::cos(h), terrain.water}, .62);
                    }
                }
            }
            dt -= tick;
            elapsed += tick;
            dispatch(objects, events);
        }
        for (auto &a : animals) {
            auto &o = objects.at(a.object);
            if (events.life.alive(o.id))
                update(a, o, world.objects.at(a.instance), terrain);
        }
    }
};
} // namespace bhd
