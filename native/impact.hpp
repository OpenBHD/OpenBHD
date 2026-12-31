#pragma once
#include "carriage.hpp"

namespace bhd {
// Effects are cosmetic. A shot is submitted once by the simulation. Both
// the main camera and the magnified view can render it at the same time.
class Impact {
  public:
    struct Sprite {
        int w = 0, h = 0;
        std::vector<uint32_t> rgba;
        void load(const std::filesystem::path &root, const char *name) {
            auto b = member(root / "localres.pff", name);
            if (b.size() < 18 || b[1] || b[2] != 2 || (b[16] != 24 && b[16] != 32))
                throw std::runtime_error("Invalid effect texture");
            int width = b[12] + 256 * b[13], height = b[14] + 256 * b[15];
            size_t p = 18 + b[0], stride = b[16] / 8;
            if (!width || !height || width > 256 || height > 256 ||
                p + stride * width * height > b.size())
                throw std::runtime_error("Invalid effect size");
            w = width;
            h = height;
            rgba.resize(std::size_t(w) * h);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x, p += stride) {
                    int j = b[17] & 32 ? y : h - 1 - y;
                    int i = b[17] & 16 ? w - 1 - x : x;
                    unsigned a = stride == 4 ? b[p + 3] : 255;
                    rgba[j * w + i] = a << 24 | b[p + 2] << 16 | b[p + 1] << 8 | b[p];
                }
        }
        // The raster stores reciprocal depth. Transparent sprites test it
        // without replacing opaque geometry or hiding later particles.
        void draw(const Raster &r, Vertex camera, double diameter, double angle, double opacity,
                  uint32_t tint, bool add = false, double softness = 0) const {
            if (!w || !(camera.z > .035) || opacity <= 0)
                return;
            auto c = r.project(camera);
            double size = diameter * r.focal * c.z;
            if (!(size > .2) || !std::isfinite(size + c.x + c.y))
                return;
            opacity *= std::min(1., size);
            size = std::max(2., size);
            double cs = std::cos(angle) / size, sn = std::sin(angle) / size;
            double radius = .71 * size;
            if (c.x + radius < 0 || c.x - radius >= r.w || c.y + radius < 0 || c.y - radius >= r.h)
                return;
            if (r.pending && r.pending->onDevice()) {
                r.pending->sprite({rgba.data(), w, h, float(c.x), float(c.y), float(c.z),
                                   float(cs), float(sn), float(size), float(opacity),
                                   float(softness), tint, add});
                return;
            }
            int right = int(std::min(double(r.w - 1), c.x + radius));
            int bottom = int(std::min(double(r.h - 1), c.y + radius));
            for (int y = int(std::max(0., c.y - radius)); y <= bottom; ++y) {
                for (int x = int(std::max(0., c.x - radius)); x <= right; ++x) {
                    int n = y * r.w + x;
                    if (r.depth[n] > c.z)
                        continue;
                    double u = .5 + cs * (x - c.x) + sn * (y - c.y);
                    double v = .5 + cs * (y - c.y) - sn * (x - c.x);
                    if (!(u >= 0 && u < 1 && v >= 0 && v < 1))
                        continue;
                    // Filter enlarged 32-pixel flashes to avoid square blocks at the muzzle.
                    double tx = std::clamp(u * w - .5, 0., double(w - 1));
                    double ty = std::clamp(v * h - .5, 0., double(h - 1));
                    int i = int(tx), j = int(ty), i1 = std::min(i + 1, w - 1),
                        j1 = std::min(j + 1, h - 1);
                    auto sample = [&](unsigned shift) {
                        auto read = [&](int a, int b) {
                            return double((rgba[b * w + a] >> shift) & 255);
                        };
                        auto row = [&](int y) {
                            return read(i, y) * (1 - (tx - i)) + read(i1, y) * (tx - i);
                        };
                        return row(j) * (1 - (ty - j)) + row(j1) * (ty - j);
                    };
                    // Additive textures encode intensity against a black background.
                    double alpha = add ? opacity : opacity * sample(24) / 255.;
                    // Fade particles as they meet a road or wall. Pixels behind
                    // the depth buffer were already discarded above.
                    if (softness > 0 && r.depth[n] > 0)
                        alpha *= std::clamp((1. / r.depth[n] - camera.z) / softness, 0., 1.);
                    if (!alpha)
                        continue;
                    auto channel = [&](unsigned shift) {
                        double value = sample(shift) * ((tint >> shift) & 255) / 255.;
                        double dst = (r.pixels[n] >> shift) & 255;
                        return uint32_t(std::min(255., dst + (value - (add ? 0. : dst)) * alpha) +
                                        .5);
                    };
                    r.pixels[n] = channel(16) << 16 | channel(8) << 8 | channel(0);
                }
            }
        }
    };

  private:
    Sprite flash, dust, spark, brass, smoke, fireball, glow, pulse;
    // Keep the recent path as segments, independent of the firearm pool.
    // Generate samples by distance at draw time, including for a scope.
    struct Segment {
        Vertex from{}, to{};
        double time = -10;
        unsigned seed = 0;
    };
    struct Burst {
        Vertex point{};
        double time = -10;
        unsigned seed = 0;
        bool demolition = false;
    };
    std::array<Segment, 384> segments{};
    std::array<Burst, 32> bursts{};
    size_t nextSegment = 0, nextBurst = 0;
    unsigned rocketSeed = 0;
    enum Kind { earth, metal, worldGun, localGun };
    struct Event {
        Kind kind = earth;
        double time = 0;
        Vertex origin{}, axis{}, port{};
        unsigned seed = 0;
    };
    std::array<Event, 128> ring{};
    size_t count = 0, next = 0;
    unsigned serial = 0;
    // Vehicle trails use a separate pool so convoys cannot evict muzzle flashes.
    struct Trail {
        Vertex rear{}, right{};
        double time = -10, density = 0;
    };
    std::array<Trail, 192> trails{};
    size_t nextTrail = 0;
    struct Plume {
        Vertex origin, drift;
        double time, density, angle;
    };
    std::array<Plume, 192> plumes{};
    size_t nextPlume = 0;
    Vertex muzzle{}, port{};
    bool ready = false;
    void emit(Kind kind, double time, Vertex p, Vertex axis = {}, Vertex casing = {}) {
        ring[next] = {kind, time, p, axis, casing, ++serial};
        count = std::min(ring.size(), count + 1);
        next = (next + 1) % ring.size();
    }
    template <class Draw> void each(double now, Draw draw) const {
        for (size_t i = 0; i < count; ++i) {
            const auto &e = ring[(next + ring.size() - count + i) % ring.size()];
            double age = now - e.time;
            if (age >= 0 && age < .65)
                draw(e, age);
        }
    }
    static double random(unsigned &seed) {
        seed = 1664525u * seed + 1013904223u;
        return (seed >> 8) / 16777216.;
    }
    void discharge(const Raster &r, Vertex tip, Vertex eject, double age, unsigned seed) const {
        double roll = random(seed) * 6.283185;
        if (age < .055)
            flash.draw(r, tip, .42 + age * 1.7, roll, 1.8 * (1 - age / .055), 0xffd389, true);
        if (age < .5)
            brass.draw(r, eject, .062, roll + age * 29, std::min(1., (.5 - age) * 10), 0xffdc8b);
    }

    void rockets(const Raster &r, double now) const {
        // Bound fill work separately so smoke close to the camera cannot
        // exhaust the blast budget. Cull off-screen particles before paying.
        int pixels = 48000;
        auto sprite = [&](const Sprite &image, Vertex point, double diameter, double roll,
                          double opacity, uint32_t tint, bool add, double limit) {
            auto c = r.camera(point);
            if (!(c.z > .035) || !std::isfinite(c.z) || opacity <= .005)
                return;
            double size = std::min(limit, diameter * r.focal / c.z);
            if (!(size > .2))
                return;
            auto screen = r.project(c);
            double margin = size * .71 + 2;
            if (screen.x < -margin || screen.y < -margin || screen.x >= r.w + margin ||
                screen.y >= r.h + margin)
                return;
            int cost = int(size + 3) * int(size + 3);
            if (pixels < cost)
                return;
            pixels -= cost;
            image.draw(r, c, size * c.z / r.focal, roll, opacity, tint, add,
                       std::min(.55, diameter * .18));
        };
        // The newest segments get first use of the budget. The hot exhaust
        // lasts only a fraction of a tick; the smoke rises and spreads.
        int samples = 768;
        for (size_t i = 0; i < segments.size() && samples && pixels > 0; ++i) {
            const auto &s = segments[(nextSegment + segments.size() - 1 - i) % segments.size()];
            double age = now - s.time;
            if (!(age >= 0 && age < .8))
                continue;
            Vertex delta = s.to - s.from;
            double length = std::sqrt(dot(delta, delta));
            if (!std::isfinite(length))
                continue;
            if (age < .05)
                sprite(glow, s.to, .53, 0., 2.2 * (1. - age / .05), 0xffdd90, true, 64);
            int n = int(std::ceil(std::min(length, 10.) / .28));
            if (!n)
                continue;
            double density = std::min(1., length / (n * .28));
            unsigned seed = s.seed;
            for (int j = 0; j < n && samples; ++j, --samples) {
                double t = (j + .5) / n;
                double a = age + t * std::min(.1, length / 90.);
                double fade = std::max(0., 1. - a / .8);
                double spread = .025 + .3 * a;
                Vertex p = s.to - delta * t;
                p.x += spread * (random(seed) - .5);
                p.z += a * .52 + spread * (random(seed) - .5);
                double rotation = random(seed) * 6.28 + a;
                double size = .54 + 1.6 * a;
                sprite(smoke, p, size, rotation, .69 * fade * fade * (.54 / size) * density,
                       0xe5dfd4, false, 72);
            }
        }
        // The larger white pulse in the retail satchel capture remains
        // visible above the sandbags after the initial flash. Bound it
        // separately so nearby smoke cannot spend its entire fill budget.
        pixels = 600000;
        for (const auto &b : bursts) {
            double age = now - b.time;
            if (!b.demolition || age < 0 || age >= .72)
                continue;
            double expansion = 1. - std::exp(-8 * age);
            auto hot = b.point + Vertex{0, 0, .4 + expansion * 1.75};
            sprite(pulse, hot, 5. + 10. * expansion, 0., 6. * std::min(1., (.72 - age) * 3.),
                   0xfff8eb, true, 540);
        }
        pixels = 105000;
        for (size_t i = 0; i < bursts.size() && pixels > 0; ++i) {
            const auto &b = bursts[(nextBurst + bursts.size() - 1 - i) % bursts.size()];
            double age = now - b.time;
            if (!(age >= 0 && age < 1.6))
                continue;
            unsigned seed = b.seed;
            double roll = random(seed) * 6.28;
            double rise = age * (2. - .55 * age);
            auto center = b.point + Vertex{0, 0, rise + .34};
            if (age < .32)
                sprite(fireball, center, 1.4 + 3. * (1. - std::exp(-12 * age)), roll + age,
                       std::min(1., (.32 - age) * 5.), 0xffffff, false, 180);
            if (age < .15)
                sprite(glow, center, 4.2 + 7. * age, roll, 3. * (1. - age / .15), 0xffe6c3, true,
                       210);
            for (int j = 0; j < 6; ++j) {
                double angle = roll + j * 1.0472;
                double scale = .6 + random(seed) * .7;
                double offset = (.38 + age * 1.5) * scale;
                auto p = center + Vertex{std::cos(angle), std::sin(angle), scale - .6} * offset;
                double fade = std::clamp((age - .10) * 5., 0., 1.) * (1. - age / 1.6);
                sprite(smoke, p, (2.1 + age * 2.) * scale, angle + .4 * age, .95 * fade, 0x695d53,
                       false, 110);
            }
            if (age < .45) {
                for (int j = 0; j < 14; ++j) {
                    double angle = random(seed) * 6.28;
                    double speed = 3. + random(seed) * 8.;
                    Vertex v{std::cos(angle) * speed, std::sin(angle) * speed,
                             random(seed) * 8. - 1.};
                    auto p = b.point + v * age - Vertex{0, 0, 4.905 * age * age};
                    sprite(glow, p, .14, angle, 1.6 * (1. - age / .45), 0xffb257, true, 24);
                }
            }
        }
    }

  public:
    void load(const std::filesystem::path &root) {
        flash.load(root, "mbflash4.tga");
        dust.load(root, "dirtpuf.tga");
        spark.load(root, "metspark.tga");
        brass.load(root, "cshell.tga");
        smoke.load(root, "smokepuf.tga");
        fireball.load(root, "fire5.tga");
        glow.load(root, "spark1.tga");
        // Broad neutral core and soft circular falloff in the BH18 capture.
        pulse.w = pulse.h = 96;
        pulse.rgba.resize(std::size_t(pulse.w) * pulse.h);
        for (int y = 0; y < pulse.h; ++y)
            for (int x = 0; x < pulse.w; ++x) {
                double d = std::hypot(x - 47.5, y - 47.5) / 48.;
                unsigned gain = unsigned(255 * std::max(0., std::exp(-11 * d * d) - .001));
                pulse.rgba[y * pulse.w + x] = 0xff000000u | (gain * 0x010101);
            }
        segments.fill(Segment{});
        bursts.fill(Burst{});
        nextSegment = nextBurst = rocketSeed = 0;
        count = next = serial = nextTrail = 0;
        trails.fill(Trail{});
        plumes.fill(Plume{});
        nextPlume = 0;
    }
    void gun(const std::filesystem::path &root, const std::string &file) {
        bool tip = false, shell = false;
        for (const auto &s : sockets(root, file)) {
            if (s.name == "mflash01") {
                muzzle = s.position;
                tip = true;
            }
            if (s.name == "bcasing") {
                port = s.position;
                shell = true;
            }
        }
        ready = tip && shell;
        for (auto &e : ring)
            if (e.kind == localGun)
                e.time = -1;
    }
    void fire(double now) {
        if (ready)
            emit(localGun, now, muzzle, {}, port);
    }
    void trail(double now, Vertex rear, Vertex right, double speed) {
        trails[nextTrail] = {rear, right, now, std::clamp((speed - 2.) * .09, 0., .65)};
        nextTrail = (nextTrail + 1) % trails.size();
    }
    void rocket(double now, Vertex from, Vertex to) {
        segments[nextSegment] = {from, to, now, ++rocketSeed * 747796405u};
        nextSegment = (nextSegment + 1) % segments.size();
    }
    void blast(double now, Vertex point, bool demolition = false) {
        bursts[nextBurst] = {point, now, ++rocketSeed * 747796405u, demolition};
        nextBurst = (nextBurst + 1) % bursts.size();
    }
    void shot(double now, Vertex tip, Vertex casing, Vertex right) {
        emit(worldGun, now, tip, right, casing);
    }
    void hit(double now, Vertex point, Vertex normal, bool hard) {
        double length = std::sqrt(dot(normal, normal));
        normal = length > 1e-6 ? normal * (1. / length) : Vertex{0, 0, 1};
        emit(hard ? metal : earth, now, point + normal * .018, normal);
    }
    template <class Project> void local(const Raster &r, double now, Project project) const {
        each(now, [&](const Event &e, double age) {
            if (e.kind != localGun)
                return;
            auto shell =
                project(e.port) + Vertex{.025 + age * 2.2, age * (4.905 * age - 1.2), -age * .25};
            discharge(r, project(e.origin), shell, age, e.seed);
        });
    }
    // Sample the ground below the rotor disc. Each puff keeps its world
    // position after lift-off, independent of aircraft and camera motion.
    template <class Ground>
    void downwash(const Ground &t, Vertex hub, double radius, int id, double now, double dt) {
        if (dt <= 0 || radius < 1)
            return;
        int last = int(now * 20);
        for (int i = std::max(last - 4, int((now - dt) * 20)) + 1; i <= last; ++i) {
            double angle = i * 2.39996323 + id * .713;
            Vertex radial{std::cos(angle), std::sin(angle), 0};
            Vertex at = hub + radial * (.68 * radius);
            at.z = t.height(at.x, at.y);
            double clearance = hub.z - at.z;
            if (at.z < t.water || clearance <= 0 || clearance >= 2.6 * radius)
                continue;
            double strength = std::min(1., (2.6 - clearance / radius) / 1.8);
            auto drift = radial * (3.8 + 1.2 * std::sin(i * .7));
            drift.z = 1.45 + .55 * std::cos(i * .38);
            plumes[nextPlume] = {at, drift, i * .05, strength, angle};
            nextPlume = (nextPlume + 1) % plumes.size();
        }
    }
    void draw(const Raster &r, double now) const {
        double budget = 5. * r.w * r.h;
        for (size_t i = 0; i < plumes.size(); ++i) {
            const auto &p = plumes[(nextPlume + i) % plumes.size()];
            double age = now - p.time;
            if (!p.density || age <= 0 || age >= 2.4)
                continue;
            auto center = r.camera(p.origin + p.drift * (age / (1 + .23 * age)));
            if (center.z < .5)
                continue;
            double size = 3.6 + 3.3 * age;
            double span = size * r.focal / center.z;
            auto pos = r.project(center);
            if (pos.x < -.71 * span || pos.x > r.w + .71 * span || pos.y < -.71 * span ||
                pos.y > r.h + .71 * span)
                continue;
            double cost = std::min(span, double(r.w)) * std::min(span, double(r.h));
            if (cost > budget)
                continue;
            budget -= cost;
            double fade =
                std::min(1., age * 3) * (1 - age / 2.4) * std::clamp((center.z - .5) / 3., 0., 1.);
            dust.draw(r, center, size, p.angle + age * .33, p.density * fade * .73, 0xb5a18b, false,
                      1.);
        }
        if (rocketSeed)
            rockets(r, now);
        for (size_t i = 0; i < trails.size(); ++i) {
            auto index = (nextTrail + i) % trails.size();
            const auto &trail = trails[index];
            double age = now - trail.time;
            if (age < 0 || age >= 1.35 || !trail.density)
                continue;
            for (int side : {-1, 1}) {
                auto center =
                    trail.rear + trail.right * (side * (.78 + .24 * age)) + Vertex{0, 0, age * .56};
                double fade = 1. - age / 1.35;
                dust.draw(r, r.camera(center), 1.1 + age * 2.6, index * 2.4 + side * age,
                          trail.density * fade * fade, 0xffda9c);
            }
        }
        each(now, [&](const Event &e, double age) {
            if (e.kind == localGun)
                return;
            if (e.kind == worldGun) {
                auto shell =
                    e.port + e.axis * (.025 + age * 2.2) + Vertex{0, 0, age * (1.2 - 4.905 * age)};
                discharge(r, r.camera(e.origin), r.camera(shell), age, e.seed);
                return;
            }
            unsigned seed = e.seed * 747796405u;
            auto side = cross(e.axis, std::abs(e.axis.z) < .9 ? Vertex{0, 0, 1} : Vertex{1, 0, 0});
            side = side * (1. / std::sqrt(dot(side, side)));
            auto up = cross(e.axis, side);
            for (int i = 0; i < (e.kind == metal ? 7 : 3); ++i) {
                double angle = random(seed) * 6.283185;
                auto tangent = side * std::cos(angle) + up * std::sin(angle);
                if (e.kind == metal) {
                    double life = .09 + .16 * random(seed);
                    double outward = .7 + random(seed) * 1.7;
                    auto velocity = e.axis * outward + tangent * (1. + random(seed) * 3.);
                    if (age >= life)
                        continue;
                    auto p = e.origin + velocity * age - Vertex{0, 0, 4.905 * age * age};
                    auto v = velocity - Vertex{0, 0, 9.81 * age};
                    auto c = r.camera(p);
                    double roll = std::atan2(dot(v, r.right) * c.z - c.x * dot(v, r.forward),
                                             v.z * c.z + c.y * dot(v, r.forward));
                    spark.draw(r, c, .18, roll, 1.6 * (1 - age / life), 0xffce85, true);
                } else {
                    double life = .38 + .27 * random(seed);
                    auto drift =
                        e.axis * (.12 + .32 * random(seed)) + tangent * .34 + Vertex{0, 0, .32};
                    auto p = e.origin + drift * age;
                    dust.draw(r, r.camera(p), .24 + age * 1.2, angle + .5 * age,
                              .88 * std::max(0., 1 - age / life), 0xffd9aa);
                }
            }
        });
    }
};
} // namespace bhd
