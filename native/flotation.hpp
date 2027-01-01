#pragma once
#include "current.hpp"
namespace bhd {
struct Flotation {
    // Four samples around the centre of displacement. The waterline is the
    // neutral draft of the retail mesh. Route orders supply propulsion.
    double heave = 0, speed = 0;
    double pitch = 0, pitchSpeed = 0, roll = 0, rollSpeed = 0;
    void step(Instance &obj, Current &field, double level, double time, double dt, double travel) {
        if (level <= 0)
            return;
        const bool large = obj.type == 1256 || obj.type == 6252;
        double length = large ? 6. : 3., beam = large ? 1.6 : .9;
        // Extents below 45 cm above the waterline measured on eboat01 and rhib.
        double aft = large ? 9.05 : 5.24, width = large ? 2.91 : 1.67;
        double target = 0, foreSlope = 0, sideSlope = 0;
        for (double x : {-beam, beam})
            for (double z : {-length, length}) {
                auto p = obj.point({x, 0, z});
                double height = .043 * std::sin(p.x * .39 + p.y * .24 - 2.12 * time) +
                                .018 * std::sin(p.y * .57 - p.x * .15 - 2.4 * time);
                double water = .25 * (height + field.sample(p.x, p.y).height);
                target += water;
                foreSlope += water / z;
                sideSlope += water / x;
            }
        double remaining = dt;
        while (remaining > 0) {
            double h = std::min(remaining, 1. / 120);
            auto integrate = [&](double &value, double &rate, double desired, double stiffness,
                                 double damping) {
                rate += (stiffness * (desired - value) - damping * rate) * h;
                value += h * rate;
            };
            integrate(heave, speed, target, 19, 5.8);
            integrate(pitch, pitchSpeed, std::atan(foreSlope), 12, 4.8);
            integrate(roll, rollSpeed, std::atan(sideSlope), 23, 6.1);
            remaining -= h;
        }
        obj.position.z = level + heave;
        obj.cp = std::cos(pitch);
        obj.sp = std::sin(pitch);
        obj.cr = std::cos(roll);
        obj.sr = std::sin(roll);
        if (dt <= 0 || travel < .1 * dt || travel > dt * 40)
            return;
        int samples = int(travel / .15) + 1;
        double amount = std::min(travel, dt * 8) / samples;
        for (int i = 0; i < samples; i++) {
            double offset = travel * i / samples;
            for (double side : {-1., 1.}) {
                auto bow = obj.point({width * side, 0, length - offset});
                field.push(bow.x, bow.y, amount * 1.9, amount * .85);
                auto stern = obj.point({width * .91 * side, 0, -aft - offset});
                field.push(stern.x, stern.y, -amount * 1.6, amount * 1.4);
            }
            for (double x : {-.55, 0., .55}) {
                auto wash = obj.point({x, 0, -aft - .25 - offset});
                field.push(wash.x, wash.y, amount * 1.3, amount * (x == 0 ? 2.4 : 1.25));
            }
        }
    }
};
struct Immersion {
    bool grounded = false;
    double stride = 0;
    double drowning = 0;
    void breathe(Player &p, double level, double dt) {
        p.submerged = !p.carrier && level > 0 && p.z + p.eyeHeight() <= level;
        if (!p.submerged) {
            drowning = 0;
            p.breath = std::min(1., p.breath + dt / 5.);
            return;
        }
        // Approximate 45 seconds from the rate of the retail Breath bar.
        double air = p.breath * 45.;
        p.breath = std::max(0., air - dt) / 45.;
        drowning += std::max(0., dt - air);
        while (drowning >= 1 && p.alive) {
            drowning -= 1;
            p.health = std::max(0, p.health - 10);
            p.alive = p.health > 0;
        }
    }
    bool right = false;
    double rate(const Player &p, double level) const {
        return level > 0 ? std::clamp(1 - (level - p.z) * .48, .35, 1.) : 1.;
    }
    void step(Player &p, double &velocity, double floor, double level, Current &field,
              double travel, double dt, double kick = 0) {
        bool wet = level > 0 && floor < level;
        bool entered = wet && p.z >= level;
        double remaining = dt;
        grounded = false;
        while (remaining > 0) {
            double h = std::min(remaining, 1. / 120);
            double depth = wet ? std::max(0., level - p.z) : 0;
            // Weight, displaced volume and quadratic drag. Neutral depth
            // is 1.37 m, leaving the eyes above the surface when at rest.
            double gravity = 9.81;
            velocity += h * (gravity * (std::min(1.23, depth / 1.37) - 1) -
                             std::min(1., depth) * (2.4 + .64 * std::abs(velocity)) * velocity);
            // Swim along the view angle. Fade upward strokes at the surface.
            double reach = std::clamp((depth - (kick > 0 ? 1.37 : .7)) * 3., 0., 1.);
            velocity += h * reach * std::clamp(kick, -1., 1.) * 18.;
            p.z += velocity * h;
            if (wet && entered && p.z < level) {
                field.splash({p.x, p.y, level}, std::clamp(-velocity * .17, .15, 1.));
                entered = false;
                p.waterSound = WaterSound::Entry;
                stride = 0;
            }
            if (p.z <= floor) {
                p.z = floor;
                velocity = 0;
                grounded = true;
            }
            remaining -= h;
        }
        if (wet && p.z < level && travel > 0) {
            field.push(p.x, p.y, -travel * 1.65, travel * .86);
            stride += travel;
            if (stride > .75) {
                stride = std::fmod(stride, .75);
                right = !right;
                p.waterSound = right ? WaterSound::Right : WaterSound::Left;
                double yaw = p.heading * .017453292519943295;
                double side = right ? .24 : -.24;
                auto stroke = Vertex{p.x + .52 * std::sin(yaw) + side * std::cos(yaw),
                                     p.y + .52 * std::cos(yaw) - side * std::sin(yaw), level};
                field.splash(stroke, .37);
            }
        }
    }
};
} // namespace bhd
