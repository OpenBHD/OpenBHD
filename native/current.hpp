#pragma once
#include "sky.hpp"
#include "raster.hpp"
#include "terrain.hpp"

namespace bhd {
// Local damped surface waves. Cells stay in world coordinates as the
// active square follows the camera. One cell is a quarter metre.
class Current {
    static constexpr int N = 128, scale = 4;
    static constexpr double step = 1. / 60;
    struct Cell {
        float height = 0, velocity = 0, foam = 0;
        bool wet = false;
    };
    std::vector<Cell> grid;
    int left = 0, bottom = 0;
    double pending = 0;
    Cell &at(int x, int y) { return grid[(x & (N - 1)) + N * (y & (N - 1))]; }
    bool inside(int x, int y) const {
        return !grid.empty() && x > left && x < left + N - 2 && y > bottom && y < bottom + N - 2;
    }
    struct Drop {
        Vertex point, speed;
        double age;
    };
    std::vector<Drop> drops;
    struct Wash {
        double x, y, ring, width, strength;
    };
    std::vector<Wash> downwash;
    void tick() {
        // c = 2.6 m/s. Courant number 0.173, below 1/sqrt(2).
        for (int y = bottom + 1; y < bottom + N - 1; y++)
            for (int x = left + 1; x < left + N - 1; x++) {
                auto &a = at(x, y);
                if (!a.wet)
                    continue;
                float lap = at(x - 1, y).height + at(x + 1, y).height + at(x, y - 1).height +
                            at(x, y + 1).height - 4 * a.height;
                a.velocity = (a.velocity + 1.80267f * lap) * .979f;
            }
        for (auto &a : grid) {
            a.height = std::clamp(a.height + a.velocity / 60, -.19f, .19f);
            a.foam *= .979f;
        }
    }

  public:
    struct Sample {
        double height = 0, dx = 0, dy = 0, foam = 0;
    };
    Sample sample(double x, double y) const {
        x *= scale;
        y *= scale;
        int i = int(std::floor(x)), j = int(std::floor(y));
        if (!inside(i, j))
            return {};
        auto cell = [&](int a, int b) { return grid[(a & (N - 1)) + N * (b & (N - 1))]; };
        auto a = cell(i, j), b = cell(i + 1, j), c = cell(i, j + 1), d = cell(i + 1, j + 1);
        double u = x - i, v = y - j;
        auto mix = [&](double p, double q, double r, double s) {
            return (1 - v) * (p + u * (q - p)) + v * (r + u * (s - r));
        };
        return {mix(a.height, b.height, c.height, d.height),
                scale * ((1 - v) * (b.height - a.height) + v * (d.height - c.height)),
                scale * ((1 - u) * (c.height - a.height) + u * (d.height - b.height)),
                mix(a.foam, b.foam, c.foam, d.foam)};
    }
    // The finite wave grid moves with the player. Preserve distant
    // rotor footprints beyond it and fade the trailing foam at its edge.
    double surfaceFoam(double x, double y, double local, double noise,
                       double *aeration = nullptr) const {
        if (local > 0) {
            double edge = std::min({x * scale - left, y * scale - bottom, left + N - 2 - x * scale,
                                    bottom + N - 2 - y * scale});
            local *= std::clamp((edge - 1.) / 10., 0., 1.);
        }
        for (const auto &wash : downwash) {
            double dx = x - wash.x, dy = y - wash.y;
            double extent = wash.ring + 2.2 * wash.width;
            if (std::abs(dx) > extent || std::abs(dy) > extent)
                continue;
            double offset = (std::sqrt(dx * dx + dy * dy) - wash.ring) / wash.width;
            double f = std::max(0., 1. - std::abs(offset + .27 * noise));
            local = std::max(local, wash.strength * f * f);
            if (aeration) {
                // Rotor outflow spreads from the disk interior past the blade tips.
                double band = std::clamp(1.55 - .68 * std::abs(offset + .8 + .45 * noise), 0., 1.);
                *aeration = std::max(*aeration, band * wash.strength);
            }
        }
        return local;
    }
    void advance(const Terrain &t, double x, double y, double dt) {
        downwash.clear();
        if (t.water <= 0)
            return;
        int l = int(std::floor(x * scale)) - N / 2, b = int(std::floor(y * scale)) - N / 2;
        bool init = grid.empty();
        if (init || l != left || b != bottom) {
            grid.resize(N * N);
            for (int j = b; j < b + N; j++)
                for (int i = l; i < l + N; i++) {
                    if (!init && inside(i, j) && i > l && j > b && i < l + N - 1 && j < b + N - 1)
                        continue;
                    auto &a = at(i, j);
                    a = {};
                    a.wet = t.height(i * .25, j * .25) < t.water;
                }
            left = l;
            bottom = b;
        }
        pending += std::clamp(dt, 0., .1);
        while (pending + 1e-10 >= step) {
            tick();
            pending -= step;
        }
        for (auto &d : drops) {
            d.age += dt;
            d.point = d.point + d.speed * dt;
            d.speed.z -= 9.81 * dt;
        }
        drops.erase(std::remove_if(drops.begin(), drops.end(),
                                   [&](auto &d) { return d.point.z < t.water || d.age > 1.5; }),
                    drops.end());
    }
    void push(double x, double y, double impulse, double foam) {
        int i = int(std::round(x * scale)), j = int(std::round(y * scale));
        for (int v = j - 2; v <= j + 2; v++)
            for (int u = i - 2; u <= i + 2; u++) {
                if (!inside(u, v))
                    continue;
                auto &a = at(u, v);
                if (!a.wet)
                    continue;
                double dx = x * scale - u, dy = y * scale - v;
                double f = std::max(0., 1 - (dx * dx + dy * dy) * .25);
                a.velocity = std::clamp(float(a.velocity + impulse * f), -2.f, 2.f);
                a.foam = std::min(1.f, float(a.foam + foam * f));
            }
    }
    // The rotor forces a shallow depression with an expanding annulus
    // of aerated water. Deposit momentum in wet cells, not screen space.
    void rotor(Vertex hub, double radius, double level, double dt) {
        double height = hub.z - level;
        if (grid.empty() || level <= 0 || dt <= 0 || radius < 1 || height <= 0 ||
            height >= 4 * radius)
            return;
        double ring = radius + .21 * height;
        double width = radius * .21;
        double extent = ring + width;
        int x0 = std::max(left + 1, int(std::floor((hub.x - extent) * scale)));
        int x1 = std::min(left + N - 3, int(std::ceil((hub.x + extent) * scale)));
        int y0 = std::max(bottom + 1, int(std::floor((hub.y - extent) * scale)));
        int y1 = std::min(bottom + N - 3, int(std::ceil((hub.y + extent) * scale)));
        double strength = std::min(1., (4 * radius - height) / (2.5 * radius));
        if (std::hypot(hub.x - (left + N / 2) / double(scale),
                       hub.y - (bottom + N / 2) / double(scale)) < 300)
            downwash.push_back({hub.x, hub.y, ring, width, std::sqrt(strength)});
        double drive = std::min(dt, .1) * strength;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                auto &a = at(x, y);
                if (!a.wet)
                    continue;
                double dx = double(x) / scale - hub.x, dy = double(y) / scale - hub.y;
                double d = std::sqrt(dx * dx + dy * dy);
                double f = std::max(0., 1. - std::abs(d - ring) / width);
                double pressure = std::max(0., 1. - d / ring);
                a.velocity =
                    std::clamp(float(a.velocity + drive * (.39 * f - .23 * pressure)), -2.f, 2.f);
                a.foam = std::min(1.f, float(a.foam + drive * 4. * f * f));
            }
    }
    void splash(Vertex point, double strength) {
        strength = std::clamp(strength, .1, 1.);
        push(point.x, point.y, -strength * 2, strength);
        for (int i = 0; i < int(100 * strength) && drops.size() < 400; i++) {
            double angle = i * 2.399963, speed = (.7 + (i * 17 % 31) * .085) * strength;
            drops.push_back({point,
                             {speed * std::cos(angle), speed * std::sin(angle),
                              (1.8 + (i * 13 % 37) * .114) * strength},
                             0});
        }
    }
    void spray(const Raster &r) const {
        for (auto &drop : drops) {
            auto c = r.camera(drop.point);
            if (c.z < .12)
                continue;
            auto q = r.project(c);
            double radius = std::clamp(.009 * r.focal * q.z, 1., 5.);
            for (int y = std::max(0, int(q.y - radius)); y < std::min(double(r.h), q.y + radius);
                 y++)
                for (int x = std::max(0, int(q.x - radius));
                     x < std::min(double(r.w), q.x + radius); x++) {
                    int n = y * r.w + x;
                    double f =
                        1 - ((x - q.x) * (x - q.x) + (y - q.y) * (y - q.y)) / (radius * radius);
                    if (f > 0 && ((r.pending && r.pending->onDevice()) || q.z > r.depth[n])) {
                        auto c = r.lighting ? r.lighting->shade(0xd6ebea, 1 / q.z) : 0xd6ebea;
                        if (r.pending && r.pending->onDevice())
                            r.spritePixel(x, y, q.z, c, float(unsigned(190 * f)) / 256);
                        else
                            r.pixels[n] = sky::mix(r.pixels[n], c, unsigned(190 * f));
                    }
                }
        }
    }
};
} // namespace bhd
