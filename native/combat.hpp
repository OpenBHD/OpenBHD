#pragma once
#include "raster.hpp"
#include "rockets.hpp"
#include "lifecycle.hpp"

namespace bhd {
// The BMS supplies team, heading, field of view and engagement distance.
// Timing, aim error and damage here are provisional gameplay parameters.
class Combat {
    static constexpr double radians = .017453292519943295;
    struct Fighter {
        bool armed = false;
        Vertex lastAim{};
        double lastSample = 0;
        int lastOrder = 0, lastGroup = 0;
        int hp = 100, target = -1, burst = 0;
        double next = 0, alertUntil = 0, fired = -1;
        uint32_t rng = 1;
        double random() {
            rng = rng * 1664525u + 1013904223u;
            return double(rng >> 8) / 16777216.;
        }
    };
    std::vector<Fighter> units;
    std::vector<size_t> vehicles;
    double time = 0;
    size_t begin;
    bool limitHumveeAcquisition, timedLauncher, airTargets, retailDamage;
    static double angle(Vertex a) { return std::fmod(360. + std::atan2(a.x, a.y) / radians, 360.); }
    // Signed health in the retail BMX actor record. See DAMAGE.md.
    static int startingHealth(int type) {
        if ((type >= 1696 && type <= 1704) || type == 1716)
            return 40;
        if (type == 1667 || type == 1752 || type == 1754 || type == 1772 || type == 4514)
            return 500;
        if ((type >= 6200 && type <= 6202) || type == 6217 || type == 6218)
            return 450;
        if (type == 1656)
            return 250;
        if (type == 1709)
            return 300;
        if ((type >= 1658 && type <= 1661) || type == 1711 || type == 1712 ||
            (type >= 1755 && type <= 1757) || type == 1761 || type == 1762 ||
            type == 1765 || type == 1766 || type == 4516 || type == 4517 ||
            type == 4521 || type == 4523 || type == 4524 || type == 6186 || type == 6199 ||
            type == 6204 || (type >= 6237 && type <= 6243) || (type >= 6246 && type <= 6249) ||
            type == 6305 || type == 6356 || type == 6357 || type == 6368)
            return 2;
        return 100;
    }
    static void hurt(Player &p, int damage, Vertex source) {
        if (!p.alive)
            return;
        p.health = std::max(0, p.health - damage);
        p.hurt = .5;
        p.hurtHeading = angle(source - Vertex{p.x, p.y, p.z});
        p.alive = p.health > 0;
    }

  public:
    explicit Combat(const Mission &m) : units(m.objects.size()), begin(m.actorStart),
        limitHumveeAcquisition(m.acquisitionRules()),
        timedLauncher(m.launcherRules()), airTargets(m.profile == SimulationProfile::Current),
        retailDamage(m.retailDamage()) {
        for (size_t i = 0; i < begin; ++i) {
            const auto &o = m.objects[i];
            if (airTargets && o.type == 4300 && (o.attributes & (1u << 21))) {
                vehicles.push_back(i);
                continue;
            }
            // In addition to ordinary convoy targets, MED can explicitly
            // name aircraft (BH11 and BH16) and technicals (BH04, TS05).
            if ((o.group > 0 || (airTargets && (armedHumvee(o.type) || o.type == 1272))) &&
                (armedHumvee(o.type) || o.type == 1216 || o.type == 1226 || o.type == 1236 ||
                 o.type == 1243 || o.type == 1239 || o.type == 2135 ||
                 (o.type == 1272 && airTargets)))
                vehicles.push_back(i);
        }
        for (size_t i = begin; i < units.size(); ++i) {
            if (retailDamage)
                units[i].hp = startingHealth(m.objects[i].type);
            units[i].rng = uint32_t(m.objects[i].id + 1) * 2654435761u;
            units[i].next = .2 + .4 * units[i].random();
        }
    }
    static void explosion(Player &p, int points, Vertex source) {
        if (points > 0)
            hurt(p, points, source);
    }
    double shotAge(size_t i) const { return time - units.at(i).fired; }
    int target(size_t i) const { return units.at(i).target; }
    bool engaged(size_t i) const { return units.at(i).target >= 0 && units[i].hp > 0; }
    bool firing(size_t i) const { return time - units.at(i).fired < .22; }
    void arm(size_t i) { units.at(i).armed = true; }
    int health(size_t i) const { return units.at(i).hp; }
    void setHealth(size_t i, int hp) {
        if (i >= begin && i < units.size() && units[i].hp > 0 && hp > 0 && hp <= 10000)
            units[i].hp = hp;
    }
    bool damage(size_t i, int points) {
        if (i < begin || i >= units.size() || points <= 0 || units[i].hp == 0)
            return false;
        auto &u = units[i];
        u.alertUntil = time + 6;
        u.hp = std::max(0, u.hp - points);
        return !u.hp;
    }
    // A visibility query returns true only when the segment is unoccluded.
    // Impact callbacks use the actual ray and can hit intervening geometry.
    template <class Active, class Visible, class Shot>
    void step(double dt, Player &p, Vertex eye, std::vector<Object> &objects, Active active,
              Visible visible, Shot shot, const Lifecycle *orders = nullptr,
              const std::vector<Player *> *squad = nullptr) {
        time += dt;
        p.hurt = std::max(0., p.hurt - dt);
        if (squad)
            for (auto *member : *squad)
                if (member != &p)
                    member->hurt = std::max(0., member->hurt - dt);
        for (size_t i = begin; i < units.size(); ++i) {
            auto &u = units[i];
            auto &o = objects[i];
            if (!u.armed || !u.hp || u.next > time || (o.team != 1 && o.team != 2) || !active(i))
                continue;
            Vertex origin{o.x, o.y, o.z + 1.46};
            Vertex fromPlayer = eye - origin;
            Player *victim = &p;
            if (squad && o.team == 2)
                for (auto *member : *squad) {
                    if (member == &p || !member->alive) continue;
                    auto delta = Vertex{member->x, member->y, member->z + member->eyeHeight()} - origin;
                    if (!victim->alive || dot(delta, delta) < dot(fromPlayer, fromPlayer)) {
                        fromPlayer = delta;
                        victim = member;
                    }
                }
            const auto *order = orders ? orders->find(o.id) : nullptr;
            bool scripted = order && order->attackDistance >= 0;
            double range = scripted ? order->attackDistance : std::clamp(o.attackDistance, 1, 320);
            // Keep the local simulation limit unless the script extends it.
            double radius = scripted ? std::max(240., range) : 240.;
            // A distant observer still sees the aircraft engagement. Keep
            // the ordinary acquisition cutoff for unrelated targets.
            bool distant = dot(fromPlayer, fromPlayer) > radius * radius;
            if (!range || (distant && !(airTargets && o.type == 6305))) {
                u.target = -1;
                continue;
            }
            double nearest = range * range;
            int target = -1;
            Vertex aim{};
            // Keep tracking a visible opponent until contact breaks or a
            // scripted targeting order changes. Do not jump between nearby
            // convoy members on successive rounds of the same burst.
            int requested = order ? order->target : 0;
            int group = order ? order->targetGroup : 0;
            int preferred = -1;
            auto candidate = [&](int id, Vertex point) {
                bool player = id == int(units.size());
                if (distant && (player || objects[id].type != 1272))
                    return;
                int ssn = player ? 10000 : objects[id].id;
                bool member = group > 0 && group == (player ? 1 : objects[id].group);
                if (order && order->exclusive && (order->directOrder ? requested != ssn : !member))
                    return;
                // A previously acquired fallback cannot mask a newly visible
                // priority group. Keep the current lock within each tier.
                int priority = (requested > 0 && requested == ssn ? 4 : 0) + (member ? 2 : 0) +
                               (id == u.target && requested == u.lastOrder && group == u.lastGroup);

                if (priority < preferred)
                    return;
                auto ray = point - origin;
                double dist = dot(ray, ray);
                // Two stationary Humvees in the original range test. At
                // attack distance 140 the RPG soldiers acquire at 40.4 m
                // but not 41 m. Explicit orders and existing locks were
                // not part of that experiment.
                constexpr double humveeRange = 40.5;
                if (!player && limitHumveeAcquisition && o.type == Rockets::soldier &&
                    objects[id].type == 1226 && u.target != id && !scripted &&
                    !member && requested != ssn && dist > humveeRange * humveeRange)
                    return;
                if (dist >= (priority > preferred ? range * range : nearest) || dist < .01)
                    return;
                double turn = std::remainder(angle(ray) - o.heading, 360.);
                if (u.alertUntil < time && std::abs(turn) > std::clamp(o.fov, 0, 360) * .5)
                    return;
                if (!visible(int(i), id, origin, ray))
                    return;
                preferred = priority;
                nearest = dist;
                target = id;
                aim = ray;
            };
            if (o.team == 2 && victim->alive)
                candidate(int(units.size()), (victim == &p ? eye : origin + fromPlayer) - Vertex{0, 0, .3});
            // An exposed gunner is one possible target. The vehicles
            // ahead of the player also draw fire when in sight.
            for (size_t j : vehicles) {
                const auto &other = objects[j];
                // A protected drum becomes a target after a team change.
                // Neutral scenery must not compete with live opponents.
                if (other.type == 4300) {
                    if (other.team == 3 - o.team && active(j))
                        candidate(int(j), {other.x, other.y, other.z + .5});
                    continue;
                }
                // Ungrouped Humvees in TS07 are named individually.
                if (other.group <= 0 && !(order && order->directOrder && requested == other.id))
                    continue;
                bool convoy = armedHumvee(other.type) || other.type == 1216 || other.type == 1226;
                bool direct = requested > 0 && requested == other.id;
                bool ordered = group && other.group == group;
                bool blackHawk = other.type == 1272;
                if (other.team != 3 - o.team ||
                    (!direct && (blackHawk ? o.type != 6305 : !convoy && !ordered)) ||
                    (p.carrier == other.id && !ordered && !direct) || !active(j))
                    continue;
                // Helicopter origins sit at the rotor, above the cabin.
                bool aircraft = blackHawk || other.type == 1236 || other.type == 1243;
                candidate(int(j), {other.x, other.y, other.z + (aircraft ? -1.5 : 1.25)});
            }
            for (size_t j = begin; j < units.size(); ++j) {
                const auto &other = objects[j];
                if (other.team != 3 - o.team || !units[j].armed || !units[j].hp)
                    continue;
                double dx = o.x - other.x, dy = o.y - other.y;
                if ((dx * dx + dy * dy >= nearest && u.target != int(j) && requested != other.id &&
                     !(group && other.group == group)) ||
                    !active(j))
                    continue;
                candidate(int(j), {other.x, other.y, other.z + 1.28});
            }
            if (target < 0) {
                u.target = -1;
                u.next = time + .23;
                continue;
            }
            o.heading = angle(aim);
            auto point = origin + aim;
            auto change = point - u.lastAim;
            double elapsed = time - u.lastSample;
            u.lastSample = time;
            u.lastAim = point;
            u.lastOrder = requested;
            u.lastGroup = group;
            if (target != u.target) {
                u.target = target;
                u.burst = 0;
                double delay = timedLauncher && o.type == Rockets::soldier
                                   ? 1.45
                                   : (o.alert == 2 ? .24 : .55);
                u.next = time + delay + u.random() * .25;
                continue;
            }
            // Keep tracking during the long interval. Losing sight or
            // changing targets must not reset the launcher's clock.
            if (timedLauncher && o.type == Rockets::soldier && u.fired >= 0 &&
                time < u.fired + Rockets::interval) {
                u.next = std::min(time + .23, u.fired + Rockets::interval);
                continue;
            }
            double distance = std::sqrt(nearest);
            // Approximate tracking latency from the last two visible
            // positions. Ignore discontinuities such as a teleport.
            double lag = elapsed > 0 && dot(change, change) < elapsed * elapsed * 1600
                             ? std::min(.14, elapsed) / elapsed
                             : 0.;
            auto direction = (aim - change * lag) * (1. / distance);
            // Stationary BH00 launcher trials include ground strikes well
            // short of the hull and misses at ten metres. The wider cone
            // is provisional. Keep one random draw for both weapon types.
            double spread = timedLauncher && o.type == Rockets::soldier
                                ? .045 + u.random() * .04
                                : .009 + u.random() * .013;
            // Approximation: apply the authored percentage to aim error.
            // The retail dispersion curve is unknown.
            if (order && order->accuracy >= 0)
                spread *= (100 - order->accuracy) * .01;
            direction.x += spread * (u.random() * 2 - 1);
            direction.y += spread * (u.random() * 2 - 1);
            direction.z += spread * (u.random() * 2 - 1);
            if (dot(direction, direction) < 1.e-10)
                continue;
            direction = direction * (1. / std::sqrt(dot(direction, direction)));
            auto delta = direction * dot(direction, aim) - aim;
            bool player = target == int(units.size());
            bool intersects = player && delta.x * delta.x + delta.y * delta.y < .26 * .26 &&
                              std::abs(delta.z) < .52;
            u.fired = time;
            if (shot(int(i), origin, direction, distance, intersects) && intersects)
                hurt(*victim, retailDamage && o.type == 1696 ? 15 : 18, origin);
            if (o.type == Rockets::soldier) {
                u.burst = 0;
                u.next = time + (timedLauncher ? .23 : Rockets::legacyInterval);
            } else if (++u.burst == 3) {
                u.burst = 0;
                u.next = time + .9 + .6 * u.random();
            } else
                u.next = time + .14;
        }
    }
};
} // namespace bhd
