#pragma once
#include "material.hpp"

namespace bhd {
// Repeating UV-space microrelief. The source art supplies the larger
// shapes and markings. Each tile stores height derivatives and roughness.
struct Grain {
    float dx, dy, tint, rough;
};
inline const Grain &grain(Finish kind, unsigned x, unsigned y) {
    static constexpr unsigned side = 128;
    using Tile = std::vector<Grain>;
    static const auto maps = [] {
        std::array<Tile, size_t(Finish::Count)> result;
        for (size_t k = 0; k < result.size(); ++k) {
            auto &tile = result[k];
            tile.resize(side * side);
            auto random = [](unsigned i, unsigned j) {
                unsigned h = (i % side) * 0x9e3779b9u + (j % side) * 0x85ebca6bu;
                h = (h ^ (h >> 16)) * 0x7feb352du;
                h = (h ^ (h >> 15)) * 0x846ca68bu;
                return float(h >> 8) / 16777216.f - .5f;
            };
            auto height = [&](unsigned i, unsigned j) {
                i %= side;
                j %= side;
                float r = random(i, j);
                switch (Finish(k)) {
                case Finish::Fabric: {
                    bool warp = ((i / 4 + j / 4) & 1) == 0;
                    return .42f * std::sin((warp ? i : j) * 1.57079633f) + .16f * r;
                }
                case Finish::Scales: {
                    float u = float((i + 8 * (j / 8)) % 16) - 7.5f, v = float(j % 8) - 3.5f;
                    return .8f * std::max(0.f, 1.f - u * u / 60 - v * v / 15) + .13f * r;
                }
                case Finish::Bark:
                    return .62f * random(i, j / 16) + .4f * r;
                case Finish::Steel:
                    return .24f * r + .22f * random(i / 32, j);
                case Finish::Leaf:
                    return .12f * r + .16f * std::sin((i + j) * .39269908f);
                case Finish::Skin:
                    return r * .23f;
                case Finish::Paint:
                    return r * .31f;
                default:
                    return r * .64f + .28f * random(i / 4, j / 4);
                }
            };
            constexpr float rough[] = {.88f, .55f, .36f, .84f, .58f, .48f, .68f, .87f};
            for (unsigned j = 0; j < side; j++)
                for (unsigned i = 0; i < side; i++) {
                    float a = height(i, j);
                    tile[j * side + i] = {(height(i - 1, j) - height(i + 1, j)) * .32f,
                                          (height(i, j - 1) - height(i, j + 1)) * .32f,
                                          1 + a * .21f, rough[k] + .15f * a};
                }
        }
        return result;
    }();
    return maps[size_t(kind)][(y % side) * side + (x % side)];
}

// Camera-space tangent frame, shared by all samples of a clipped triangle.
struct Facet {
    Vertex geom{}, tangent{}, bitangent{}, sun{};
    Vertex normal[3]{};
    int mip = 0;
    double detail = 0, frequency = 2048, energy = 1;
    void setup(Vertex a, Vertex b, Vertex c, Vertex ta, Vertex tb, Vertex tc, const Surface &map,
               double focal, double horizon, double cx, Vertex direction, double power) {
        sun = direction;
        energy = power;
        auto eye = [&](Vertex p) {
            return Vertex{(p.x - cx) / focal, (p.y - horizon) / focal, 1} * (1. / p.z);
        };
        auto e = eye(b) - eye(a), f = eye(c) - eye(a), u = tb - ta, v = tc - ta;
        geom = unitNormal(cross(f, e));
        double sign = u.x * v.y - u.y * v.x < 0 ? -1 : 1;
        tangent = unitNormal((e * v.y - f * u.y) * sign);
        bitangent = unitNormal((f * u.x - e * v.x) * sign);
        auto x = b - a, y = c - a;
        double area = std::abs(x.x * y.y - x.y * y.x);
        const auto &base = map.levels.front();
        double density = std::sqrt(std::abs(u.x * v.y - u.y * v.x) / area);
        if (!std::isfinite(density))
            density = 1;
        double texels = density * std::sqrt(double(base.width) * base.height);
        mip = std::max(0, std::ilogb(std::max(1., texels * 1.15)));
        if (map.kind == Finish::Scales)
            frequency = 1024;
        detail = std::clamp(1.45 - density * frequency * .55, 0., 1.);
    }
    uint32_t shade(uint32_t rgb, Vertex uv, Vertex weights, Vertex view,
                   const Surface &surface, const double haze[3]) const {
        auto kind = surface.kind;
        auto n = unitNormal(normal[0] * weights.x + normal[1] * weights.y + normal[2] * weights.z);
        if (dot(n, n) < .5)
            n = geom;
        if (dot(n, view) < 0)
            n = n * (-1);
        auto index = [&](double v) {
            return std::isfinite(v) ? unsigned((v - std::floor(v)) * frequency) : 0u;
        };
        const auto &g = grain(kind, index(uv.x), index(uv.y));
        double rough = g.rough * detail + grain(kind, 0, 0).rough * (1 - detail);
        double dx = g.dx * detail, dy = g.dy * detail;
        if (mip <= surface.sourceLevel && !surface.relief.empty() && std::isfinite(uv.x) &&
            std::isfinite(uv.y)) {
            const auto &m = surface.levels[surface.sourceLevel];
            int x = int((uv.x - std::floor(uv.x)) * m.width) & (m.width - 1);
            int y = int((uv.y - std::floor(uv.y)) * m.height) & (m.height - 1);
            auto relief = surface.relief[y * m.width + x];
            double slope = kind == Finish::Skin ? .0006 : kind == Finish::Stone ? .0022 : .0014;
            dx += relief.x * slope;
            dy += relief.y * slope;
            rough = std::clamp(rough + .0016 * relief.rough, .24, .98);
        }
        double metallic = kind == Finish::Steel ? .64 : kind == Finish::Paint ? .13 : 0;
        double occlusion = 1;
        if (surface.metalFactor >= 0) {
            metallic = surface.metalFactor;
            rough = surface.roughFactor;
            dx = dy = 0;
            if (surface.ormMap) {
                auto c = texel(*surface.ormMap, uv.x, uv.y);
                rough *= ((c >> 8) & 255) / 255.;
                metallic *= (c & 255) / 255.;
            }
            rough = std::max(.1, rough);
            if (surface.normalMap) {
                auto c = texel(*surface.normalMap, uv.x, uv.y);
                double z = std::max(1., (c & 255) - 127.5);
                dx = (((c >> 16) & 255) - 127.5) / z;
                dy = (((c >> 8) & 255) - 127.5) / z;
            }
            if (surface.occlusionMap)
                occlusion = (texel(*surface.occlusionMap, uv.x, uv.y) >> 16) / 255.;
        }
        if (dx || dy)
            n = unitNormal(n + tangent * dx + bitangent * dy);
        double nl = std::clamp(dot(n, sun), 0., 1.), nv = std::clamp(dot(n, view), .03, 1.);
        auto half = unitNormal(sun + view);
        double nh = std::clamp(dot(n, half), 0., 1.), vh = std::clamp(dot(view, half), 0., 1.);
        double a2 = rough * rough * rough * rough, k = (rough + 1) * (rough + 1) * .125;
        double denom = nh * nh * (a2 - 1) + 1;
        double spec = a2 * nl / (4 * denom * denom * (nv * (1 - k) + k) * (nl * (1 - k) + k));
        double f = 1 - vh;
        f = f * f * f * f * f;
        // Match the enhanced Vulkan mesh pass in linear light.
        double sky = .5 - .5 * n.y;
        double luma = .299 * haze[0] + .587 * haze[1] + .114 * haze[2] + 48;
        double grazing = 1 - nv;
        grazing = grazing * grazing * grazing * grazing * grazing;
        // Broad wrap light for skin and a thin backlit edge on leaves.
        if (kind == Finish::Skin)
            nl = .19 + .81 * nl;
        if (kind == Finish::Leaf)
            nl += .45 * std::max(0., -dot(n, sun));

        double response = surface.sourceLevel || surface.metalFactor >= 0 ? 1 : 1 + detail * (g.tint - 1);
        constexpr double ground[] = {1.05, .98, .90};
        double value[3];
        for (int i = 0; i < 3; ++i) {
            double tint = std::clamp((haze[i] + 48) / luma, .72, 1.28);
            double bounce = ground[i] * (1 - sky) + (.45 + .55 * tint) * sky;
            double ambient = bounce * (.72 + .44 * sky - .15 * energy) * occlusion;
            double diffuse = (ambient + energy * nl * .86) * (1 - .39 * metallic);
            double v = ((rgb >> (16 - i * 8)) & 255) / 255.;
            double albedo = v * v * response;
            double f0 = .04 + (albedo - .04) * metallic;
            double rim = f0 + (1 - f0) * grazing;
            value[i] = diffuse * albedo + energy * spec * (f0 + (1 - f0) * f) * .65 +
                       bounce * rim * occlusion * (1 - rough) * (.04 + .12 * metallic);
        }
        double peak = std::max({value[0], value[1], value[2]});
        double excess = peak - .72;
        double gain = peak > .72 ? (.72 + .28 * excess / (.28 + excess)) / peak : 1;
        auto channel = [&](int i) {
            return uint32_t(255 * std::sqrt(std::clamp(value[i] * gain, 0., 1.)) + .5);
        };
        return (channel(0) << 16) | (channel(1) << 8) | channel(2);
    }
};
} // namespace bhd
