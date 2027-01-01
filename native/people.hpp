#pragma once
#include "actors.hpp"
#include "carriage.hpp"
#include "combat.hpp"
#include "gunner.hpp"
#include "held.hpp"
#include "lifecycle.hpp"
#include "motion.hpp"
#include "raster.hpp"
#include "terrain.hpp"
#include <map>
#include <set>

namespace bhd {
// One skinned mesh per visible model, pose and phase. Reuse it for the
// camera, optical sight and ray queries, including seated passengers.
class People {
    static constexpr double degree = .017453292519943295;
    struct Animation {
        const Rig *rig;
        const Motion *clip;
        int frame = -1;
        std::shared_ptr<std::vector<Triangle>> mesh;
        double lift = 0;
        bool humvee = false;
        void update(double time) {
            int tick = int(std::fmod(time, clip->duration()) * 30.);
            if (tick == frame)
                return;
            frame = tick;
            auto bones = clip->sample(*rig, time);
            if (humvee)
                gunner::align(*rig, bones);
            if (lift)
                for (auto &bone : bones)
                    bone.offset.y += lift;
            *mesh = rig->pose(bones);
        }
    };
    struct Gait {
        Motion clip;
        double distance;
        int frames;
    };
    struct Person {
        size_t instance;
        Animation *animation;
        int carrier;
        Vertex local;
        double yaw, phase;
        bool croc;
        const Motion *death;
        const Gait *walk, *run;
        double travelled = 0;
        double died = -1;
        std::shared_ptr<std::vector<Triangle>> action{};
        Animation *standing = nullptr;
        size_t object = SIZE_MAX;
        const Motion *rope = nullptr;
        double descending = -1;
        Animation *stroke = nullptr, *tread = nullptr;
        bool inWater = false, onGun = false;
        Animation *cower = nullptr;
        double startledUntil = -1;
        void pose(Instance &obj, const std::vector<BonePose> &bones) {
            if (!action)
                action = std::make_shared<std::vector<Triangle>>();
            *action = animation->rig->pose(bones);
            obj.mesh = action;
        }
    };
    std::map<std::string, Rig> rigs;
    std::map<std::string, Motion> clips;
    std::map<std::tuple<std::string, std::string, int>, Animation> animations;
    struct Gunner {
        Rig rig;
        Animation idle{};
    };
    std::map<const Rig *, Gunner> gunners;
    std::filesystem::path assets;
    std::vector<Person> people;
    std::vector<size_t> civilians;
    std::map<const Rig *, std::shared_ptr<const std::vector<Triangle>>> fallen;

    std::map<std::string, Gait> gaits;
    struct Stride {
        const Rig *rig;
        const Gait *gait;
        int frame;
        std::shared_ptr<const std::vector<Triangle>> mesh;
    };
    std::array<Stride, 64> strides{};
    size_t replace = 0, firstWalker = 0;
    double previous = 0;
    const Gait *gait(const std::filesystem::path &root, const char *name) {
        auto [it, added] = gaits.try_emplace(name);
        if (added) {
            auto &g = it->second;
            auto data = gpp::read(root, name);
            g.clip = Motion(data, gpp::read(root, "dt1rst.bad"));
            // The third float in every BAD root key is forward travel
            // for one frame. Exclude the repeated end key of the loop.
            uint32_t offset;
            std::memcpy(&offset, data.data() + 64, 4);
            uint32_t frames;
            std::memcpy(&frames, data.data() + 12, 4);
            g.frames = int(frames);
            if (g.frames <= 0 || size_t(offset) + 24 * g.frames > data.size())
                throw std::runtime_error("Invalid locomotion clip");
            g.distance = 0;
            for (int i = 0; i < g.frames; ++i) {
                float delta;
                std::memcpy(&delta, data.data() + offset + 24 * i + 8, 4);
                g.distance += delta;
            }
            if (!(g.distance > .1 && g.distance < 50))
                throw std::runtime_error("Invalid gait distance");
        }
        return &it->second;
    }
    bool stride(Person &person, Instance &obj, const Gait &g, int &budget) {
        auto rig = person.animation->rig;
        int frame = int(std::fmod(person.travelled, g.distance) / g.distance * g.frames);
        for (const auto &s : strides)
            if (s.rig == rig && s.gait == &g && s.frame == frame) {
                obj.mesh = s.mesh;
                return true;
            }
        if (!budget)
            return false;
        --budget;
        auto pose = g.clip.sample(*rig, g.clip.duration() * frame / g.frames);
        obj.mesh = std::make_shared<std::vector<Triangle>>(rig->pose(pose));
        strides[replace] = {rig, &g, frame, obj.mesh};
        replace = (replace + 1) % strides.size();
        return true;
    }

    // A gun can be part of the BN17 hand itself. Move both arms around
    // the right shoulder so the support hand follows the same rigid arc.
    static void recoil(Person &person, Instance &obj, double time, double age) {
        const Rig &rig = *person.animation->rig;
        auto pose = person.animation->clip->sample(rig, time);
        if (pose.size() < 19)
            return;
        auto pivot = rig.bones[5].pivot + pose[5].offset;
        double amount = std::exp(-age * 24.);
        double c = std::cos(.052 * amount), s = std::sin(.052 * amount);
        auto rotate = [&](Vertex v) { return Vertex{v.x, c * v.y + s * v.z, c * v.z - s * v.y}; };
        for (int i : {5, 6, 9, 10, 15, 16}) {
            auto &joint = pose[i];
            auto v = rig.bones[i].pivot + joint.offset - pivot;
            joint.offset = joint.offset + rotate(v) - v - Vertex{0, 0, .026 * amount};
            joint.x = rotate(joint.x);
            joint.y = rotate(joint.y);
            joint.z = rotate(joint.z);
        }
        person.pose(obj, pose);
    }

    void collapse(Person &person, Instance &obj, double elapsed) {
        if (person.died < 0)
            person.died = elapsed;
        auto rig = person.animation->rig;
        auto &clip = *person.death;
        double age = elapsed - person.died;
        if (age < clip.duration()) {
            person.pose(obj, clip.sample(*rig, age));
            return;
        }
        // Motion::sample wraps at duration. Hold the last frame and share
        // it between all fallen instances of this model.
        auto &last = fallen[rig];
        if (!last) {
            auto final = clip.sample(*rig, std::nextafter(clip.duration(), 0.));
            last = std::make_shared<std::vector<Triangle>>(rig->pose(final));
        }
        person.action.reset();
        obj.mesh = last;
    }

    // In localres.pff c4mscl8f, the suspended legs swing below two
    // vertically staggered grips. Center the animated hands on the
    // descent line without modifying the wrist or elbow rotations.
    static void descend(Person &person, Instance &obj, double elapsed) {
        const auto &rig = *person.animation->rig;
        auto bones = person.rope->sample(rig, elapsed - person.descending);
        if (bones.size() < 19)
            return;
        auto left = rig.bones[15].pivot + bones[15].offset;
        auto right = rig.bones[16].pivot + bones[16].offset;
        Vertex center{(left.x + right.x) * .5, 0, (left.z + right.z) * .5};
        for (auto &bone : bones)
            bone.offset = bone.offset - center;
        person.pose(obj, bones);
    }

    static bool cabin(int type) {
        return type == 1269 || type == 1272 || type == 1287 || ropeAircraft(type);
    }
    static std::map<size_t, Socket> assignSeats(const std::filesystem::path &root, const Mission &m,
                                                const World &w, const std::map<int, int> &vehicles,
                                                const std::vector<Actor> &roster) {
        std::map<int, std::vector<Socket>> points;
        std::vector<std::tuple<double, int, size_t, size_t>> candidates;
        for (auto &actor : roster) {
            auto it = vehicles.find(actor.carrier);
            if (it == vehicles.end())
                continue;
            auto &v = w.objects[it->second];
            if (v.type != 1236 && v.type != 6284)
                continue;
            auto &o = m.objects[actor.object];
            auto at = v.local(Vertex{o.x, o.y, o.z} - v.position);
            auto [list, added] = points.try_emplace(v.type);
            if (added)
                list->second = sockets(root, v.type == 1236 ? "fah6b.3di" : "mh53.3di");
            for (size_t i = 0; i < list->second.size(); ++i) {
                auto &point = list->second[i];
                // The Little Bird's "sit" duplicates s4. Ignore aliases and
                // keep the forward MH53 door gunner away from the bench.
                if (point.name.size() < 2 || point.name[0] != 's' ||
                    point.name.find_first_not_of("0123456789", 1) != std::string::npos ||
                    point.position.x * at.x <= 0)
                    continue;
                double d = std::hypot(at.x - point.position.x, at.z - point.position.z);
                if (d < 1.)
                    candidates.emplace_back(d, it->second, actor.object, i);
            }
        }
        // TS06 has two actors closest to the same socket. Assign the
        // tighter match first, and give the other the remaining option.
        std::sort(candidates.begin(), candidates.end());
        std::set<std::pair<int, size_t>> used;
        std::map<size_t, Socket> result;
        for (auto &[distance, instance, object, seat] : candidates)
            if (!result.count(object) && used.emplace(instance, seat).second)
                result.emplace(object, points.at(w.objects[instance].type)[seat]);
        return result;
    }
    static bool bench(const Instance &v, const Socket *seat, Vertex &at, double &yaw) {
        if (seat) {
            at = seat->position;
            // The stock MH53's right-hand sockets have the same direction
            // as the left ones. Legs face the aisle on both benches.
            yaw = std::copysign(90., at.x) * (v.type == 1236 ? 1. : -1.);
        } else if (v.type != 6284)
            return false;

        // Seat controls lie above the cushion. The seated BAD pose places
        // the pelvis at its origin. Use the actual horizontal face below
        // each socket, or the deck under the forward door gunner.
        double surface = -INFINITY;
        const double start = seat ? at.y : at.y + .4;
        for (auto &tri : *v.mesh) {
            auto n = cross(tri.b - tri.a, tri.c - tri.a);
            if (n.y * n.y < .94 * dot(n, n))
                continue;
            double down = intersect({at.x, start, at.z}, {0, -1, 0}, tri);
            if (down < (seat ? .25 : 1.))
                surface = std::max(surface, start - down);
        }
        if (std::isfinite(surface))
            at.y = surface;
        return seat != nullptr;
    }

    static bool place(const Instance &vehicle, Vertex &at) {
        // The rear bench is a raised horizontal surface above the cabin
        // deck. Cast from inside the hull so the roof cannot become a seat.
        double floor = -INFINITY;
        if (vehicle.type == 1256 || vehicle.type == 1288) {
            for (const auto &tri : *vehicle.mesh) {
                auto d = intersect(at + Vertex{0, .25, 0}, {0, -1, 0}, tri);
                if (d < 1.6)
                    floor = std::max(floor, at.y + .25 - d);
            }
            if (std::isfinite(floor))
                at.y = floor;
            return false;
        }
        if (!cabin(vehicle.type))
            return false;
        for (const auto &tri : *vehicle.mesh) {
            auto n = cross(tri.b - tri.a, tri.c - tri.a);
            if (n.y * n.y < .94 * dot(n, n))
                continue;
            auto d = intersect({at.x, -1, at.z}, {0, -1, 0}, tri);
            floor = std::max(floor, -1 - d);
        }
        if (!std::isfinite(floor))
            return false;
        at.y = floor;
        return floor > -2.25 && floor < -1.8;
    }

  public:
    size_t size() const { return people.size(); }
    void load(const std::filesystem::path &root, const Mission &m, const Terrain &terrain, World &w,
              Combat &combat) {
        assets = root;
        std::map<int, int> vehicles;
        for (size_t i = 0; i < w.objects.size(); ++i) {
            auto &obj = w.objects[i];
            if (obj.object >= 0 && size_t(obj.object) < m.actorStart)
                vehicles.emplace(m.objects[obj.object].id, int(i));
        }
        bool civilianOrder = false;
        for (const auto &event : m.events)
            for (const auto &a : event.actions)
                if (a[1] == 3 && a[2] == 21)
                    civilianOrder = true;
        auto roster = actors(m);
        auto seats = assignSeats(root, m, w, vehicles, roster);
        for (const auto &actor : roster) {
            if (actor.model.empty())
                continue;
            const auto &o = m.objects.at(actor.object);
            auto [rig, inserted] = rigs.try_emplace(actor.model);
            if (inserted)
                rig->second = loadRig(root, actor.model + ".3di");
            if (rig->second.bones.size() < 19)
                continue;
            Vertex pos{o.x, o.y, o.z}, local{};
            double yaw = o.heading;
            int carrier = -1;
            bool armed = Held::equipped(rig->second);
            std::string clip = armed ? "dt1idlea.bad" : "cvidlea1.bad";
            bool croc = actor.model == "croc";
            bool swimming = croc && terrain.water > terrain.height(pos.x, pos.y);
            if (croc)
                clip = swimming ? "crc_swim.bad" : "crc_idle.bad";
            if (actor.carrier >= 0) {
                auto it = vehicles.find(actor.carrier);
                if (it == vehicles.end())
                    continue;
                carrier = it->second;
                const auto &v = w.objects[carrier];
                local = v.local(pos - v.position);
                yaw -= m.objects[v.object].heading;
                if ((v.type == 6214 || v.type == 6252) && terrain.water > 0) {
                    // Some boats are authored on the seabed. Their crew
                    // positions use sea level, even before the first tick.
                    double deck = -INFINITY;
                    for (auto &tri : *v.mesh) {
                        auto drop = intersect({local.x, 1.2, local.z}, {0, -1, 0}, tri);
                        if (drop < 1.4)
                            deck = std::max(deck, 1.2 - drop);
                    }
                    if (std::isfinite(deck))
                        local.y = deck;
                }
                if (v.type == 1236 || v.type == 6284) {
                    auto it = seats.find(actor.object);
                    if (bench(v, it == seats.end() ? nullptr : &it->second, local, yaw))
                        clip = "dv_sit_i.bad";
                } else if (place(v, local) && !ropeAircraft(v.type))
                    clip = "dv_sit_i.bad";
                else if (cabin(v.type))
                    clip = "dt1kneel.bad";
                pos = v.point(local);
            }
            int phase = actor.ssn & 3;
            auto animation = [&, skeleton = &rig->second](const std::string &name,
                                                          double lift = 0) -> Animation & {
                auto [motion, fresh] = clips.try_emplace(name);
                if (fresh)
                    motion->second = loadMotion(root, name);
                auto [item, first] =
                    animations.try_emplace(std::make_tuple(actor.model, name, phase));
                auto &anim = item->second;
                if (first) {
                    anim = {skeleton, &motion->second, -1,
                            std::make_shared<std::vector<Triangle>>(), lift};
                    anim.update(phase * .25 * motion->second.duration());
                }
                return anim;
            };
            auto &anim = animation(clip);
            double offset = phase * .25 * anim.clip->duration();
            if (croc) {
                double ground = terrain.height(pos.x, pos.y);
                double bottom = 0;
                for (auto &tri : *anim.mesh)
                    bottom = std::min({bottom, tri.a.y, tri.b.y, tri.c.y});
                pos.z = swimming ? terrain.water : ground - bottom;
            }
            if (armed && !croc && carrier < 0)
                combat.arm(actor.object);
            auto [death, added] = clips.try_emplace(croc ? "crc_dth2.bad" : "dt1death.bad");
            if (added)
                death->second = loadMotion(root, death->first);
            bool mobile = !croc;
            auto walk = mobile ? gait(root, armed ? "dvwlk_f.bad" : "c4wlk01f.bad") : nullptr;
            auto run = mobile ? gait(root, armed ? "dt1runf.bad" : "jogc02.bad") : nullptr;
            people.push_back({w.objects.size(), &anim, carrier, local, yaw, offset, croc,
                              &death->second, walk, run});
            auto &person = people.back();
            person.object = actor.object;
            if (civilianOrder && !o.team && !croc && carrier < 0) {
                person.cower = &animation("ccower2.bad");
                civilians.push_back(people.size() - 1);
            }
            if (carrier >= 0 && !croc) {
                person.standing = &animation(armed ? "dt1idlea.bad" : "cvidlea1.bad");
                if (w.objects[carrier].type == 6284 ||
                    (m.code == "TS01" && m.profile == SimulationProfile::Current && squadRunner(o))) {
                    // The swimmer's simulation origin is 1.37 m below the surface.
                    // BN15 sits at 0.79..0.92 m during the stroke and 1.09..1.13 m
                    // at rest. Preserve the bob within each clip.
                    person.stroke = &animation("dt1swimf.bad", .55);
                    person.tread = &animation("c4swmidf.bad", .29);
                }
                if (ropeAircraft(w.objects[carrier].type)) {
                    auto [rope, added] = clips.try_emplace("c4mscl8f.bad");
                    if (added)
                        rope->second = loadMotion(root, rope->first);
                    person.rope = &rope->second;
                }
            }
            double a =
                (carrier < 0 ? o.heading : yaw + m.objects[w.objects[carrier].object].heading) *
                degree;
            w.objects.push_back(
                {int(actor.object), o.type, pos, std::cos(a), std::sin(a), 2.5, anim.mesh});
            w.objects.back().curvature = rig->second.curvature;
            w.triangles += anim.mesh->size();
        }
    }
    // BH10's cabin conversation alternates a kneeling look and resting
    // posture. These are visual matches, not verified ADM slot names.
    void idle(const std::filesystem::path &root, const World &w, size_t index, int slot) {
        for (auto &person : people) {
            if (person.carrier < 0 || size_t(w.objects[person.instance].object) != index)
                continue;
            const std::string clip = slot == 8 ? "idlelook.bad" : "dt1kneel.bad";
            auto [motion, fresh] = clips.try_emplace(clip);
            if (fresh)
                motion->second = loadMotion(root, clip);
            auto &animation = animations[{"", clip, int(index)}];
            animation = {person.animation->rig, &motion->second, -1,
                         std::make_shared<std::vector<Triangle>>()};
            animation.update(0);
            person.animation = &animation;
            person.phase = -previous;
            return;
        }
    }
    void turn(const World &w, std::vector<Object> &states, size_t index, double heading) {
        states.at(index).heading = heading;
        // In BH10 the seated speaker turns toward the player behind
        // him. Apply the turn in cabin space as the aircraft banks.
        for (auto &person : people)
            if (person.carrier >= 0 && size_t(w.objects[person.instance].object) == index) {
                person.yaw = heading;
                states[index].heading = states[w.objects[person.carrier].object].heading + heading;
                break;
            }
    }
    int passenger(const World &w, size_t index) const {
        for (const auto &person : people)
            if (person.standing && size_t(w.objects[person.instance].object) == index)
                return person.carrier;
        return -1;
    }
    void disembark(World &w, size_t index, Combat &combat) {
        for (auto &person : people) {
            auto &obj = w.objects[person.instance];
            if (!person.standing || person.carrier < 0 || size_t(obj.object) != index)
                continue;
            person.carrier = -1;
            person.animation = person.standing;
            obj.mesh = person.animation->mesh;
            person.phase = person.animation->clip->duration() * .25 * (index & 3);
            if (Held::equipped(*person.animation->rig))
                combat.arm(index);
            return;
        }
    }
    void manGun(size_t index, bool humvee = false) {
        for (auto &person : people) {
            if (person.object != index)
                continue;
            person.onGun = true;
            if (humvee && !person.animation->humvee) {
                auto source = person.animation->rig;
                auto [entry, fresh] = gunners.try_emplace(source);
                auto &gun = entry->second;
                if (fresh) {
                    auto [clip, added] = clips.try_emplace("dt1mi2gu.bad");
                    if (added)
                        clip->second = loadMotion(assets, clip->first);
                    gun.rig = gunner::unarmed(*source);
                    gun.idle = {&gun.rig, &clip->second, -1,
                                std::make_shared<std::vector<Triangle>>(), 0, true};
                    gun.idle.update(0);
                }
                person.animation = &gun.idle;
                person.phase = 0;
            }
            return;
        }
    }
    void swimming(size_t index, bool active) {
        for (auto &person : people)
            if (person.object == index && person.stroke && person.carrier < 0) {
                person.inWater = active;
                return;
            }
    }
    void rappelling(size_t index, bool active) {
        for (auto &person : people) {
            if (person.object != index || !person.rope || person.carrier >= 0)
                continue;
            if (!active)
                person.descending = -1;
            else if (person.descending < 0)
                person.descending = previous;
            return;
        }
    }
    // Only the sighted actor with Coward enabled reacted in the
    // range probe. Radius and time in cover are provisional.
    void gunshot(const std::vector<Object> &states, const Lifecycle &life, const Player &p,
                 double elapsed) {
        for (size_t index : civilians) {
            auto &person = people[index];
            const auto &o = states.at(person.object);
            auto u = life.find(o.id);
            if (u && u->coward && !u->blind && !u->team && life.alive(o.id) &&
                std::hypot(o.x - p.x, o.y - p.y) <= 20 && std::abs(o.z - p.z) <= 5)
                person.startledUntil = elapsed + 3;
        }
    }
    void step(World &w, std::vector<Object> &states, const Player &p, double elapsed,
              const Lifecycle &life, const Combat &combat) {
        double dt = elapsed - previous;
        previous = elapsed;
        // Limit new walking meshes per step. Resume at the first skipped
        // actor next time so even a large patrol keeps making progress.
        int budget = 32;
        bool deferred = false;
        size_t start = firstWalker;
        for (size_t n = 0; n < people.size(); ++n) {
            size_t index = (start + n) % people.size();
            auto &person = people[index];
            auto &obj = w.objects[person.instance];
            auto &state = states[obj.object];
            auto old = obj.position;
            if (person.carrier >= 0) {
                auto &v = w.objects[person.carrier];
                obj.position = v.point(person.local);
                state.x = obj.position.x;
                state.y = obj.position.y;
                state.z = obj.position.z;
                state.heading = states[v.object].heading + person.yaw;
            } else if (!person.croc) {
                obj.position = {state.x, state.y, state.z};
            }
            obj.c = std::cos(state.heading * degree);
            obj.s = std::sin(state.heading * degree);
            if (person.animation->humvee)
                obj.curvature = person.animation->rig->curvature;
            obj.visible = life.active(state.id);
            if (!obj.visible)
                continue;
            if (!life.alive(state.id)) {
                collapse(person, obj, elapsed);
                continue;
            }
            person.died = -1;
            if (person.descending >= 0) {
                descend(person, obj, elapsed);
                continue;
            }
            if (person.inWater) {
                const double distance = std::hypot(state.x - old.x, state.y - old.y);
                auto &anim = *(dt > 0 && distance > dt * .05 ? person.stroke : person.tread);
                anim.update(elapsed + (state.id & 3) * .25 * anim.clip->duration());
                obj.mesh = anim.mesh;
                continue;
            }
            if (!person.animation->humvee && combat.firing(obj.object)) {
                recoil(person, obj, elapsed + person.phase, combat.shotAge(obj.object));
                continue;
            }
            person.action.reset();
            double dx = p.x - obj.position.x, dy = p.y - obj.position.y;
            bool nearPlayer = dx * dx + dy * dy < 160. * 160.;
            if (!person.onGun && person.carrier < 0 && person.walk && dt > 0 &&
                !combat.engaged(obj.object)) {
                double moved = std::hypot(state.x - old.x, state.y - old.y);
                double speed = moved / dt;
                if (speed > .05 && speed < 15.) {
                    person.travelled += moved;
                    if (nearPlayer) {
                        auto gait = speed >= 2.7 ? person.run : person.walk;
                        if (!stride(person, obj, *gait, budget) && !deferred) {
                            deferred = true;
                            firstWalker = index;
                        }
                        continue;
                    }
                }
            }
            if (person.cower && elapsed < person.startledUntil) {
                auto u = life.find(state.id);
                if (u && u->coward && !u->team && !u->blind) {
                    person.cower->update(elapsed + person.phase);
                    obj.mesh = person.cower->mesh;
                    continue;
                }
                person.startledUntil = -1;
            }
            obj.mesh = person.animation->mesh;
            if (nearPlayer)
                person.animation->update(elapsed + person.phase);
        }
    }
};
} // namespace bhd
