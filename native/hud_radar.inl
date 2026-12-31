// Included by hud.hpp after the complete Hud declaration.
namespace bhd {
inline void Hud::compass(const Frame &f, const Player &p, const Terrain &t,
             const std::vector<Object> &objects, size_t actorStart, int x, int y,
             const Object *waypoint, const World *world, double mapZoom,
             bool reverseNorth) const {
    const double a = p.heading * .017453292519943295, sn = std::sin(a), cs = std::cos(a);
    const int r = std::max(1, int(std::round(88 * f.scale)));
    // The mission sets the visible terrain span. At zoom .5 the
    // TS07 trucks 30 m east of the player project about 66 px right.
    // TS02 and TS09 use .68, bringing the edge in to 25.6 m.
    const double radius = std::max(1., 80 * (1 - (mapZoom >= 0 && mapZoom < 1 ? mapZoom : .2)));
    const double meter = r / radius;
    // The radar uses the terrain colormap without the mission tile
    // overlays (see the TS07 apron). Empty sectors in TS05 and TS09
    // have the dark corner color of their own map, not generic water.
    auto ground = [&](double wx, double wy) -> uint32_t {
        if (!t.hasColor || t.colors.empty())
            return 0x594d31;
        int i = int(std::floor(wx)), j = int(std::floor(-wy));
        auto sample = [&](int u, int v) {
            if (!t.edits.cells.empty())
                if (auto cell = t.edits.at(u, -v); cell && cell->color >= 0)
                    return uint32_t(cell->color);
            int k = t.index(u, v);
            return k < 0 ? t.colors.front() : t.colors[k];
        };
        unsigned fx = unsigned((wx - i) * 256), fy = unsigned((-wy - j) * 256);
        return Image::mix(Image::mix(sample(i, j), sample(i + 1, j), fx),
                          Image::mix(sample(i, j + 1), sample(i + 1, j + 1), fx), fy);
    };
    const int extent = int(108 * f.scale);
    const bool hit = p.alive && p.hurt > 0 && p.hurtHeading >= 0 && p.hurtHeading < 360;
    const double angle = (p.hurtHeading - p.heading) * .017453292519943295;
    const double hs = std::sin(angle), hc = std::cos(angle);
    for (int dy = -extent; dy <= extent; dy++)
        for (int dx = -extent; dx <= extent; dx++) {
            double east = dx * cs - dy * sn, north = -dy * cs - dx * sn;
            if (dx * dx + dy * dy < r * r) {
                uint32_t terrain = ground(p.x + east / meter, p.y + north / meter);
                // A paired retail goggles toggle changes road green by
                // about 18 levels for a 95-level change behind the map.
                // Darken the atlas independently of its transparency.
                f.blend(x + dx, y + dy, Image::mix(0, terrain, 201), 206);
                if (!dx || !dy)
                    f.blend(x + dx, y + dy, 0xffffff, 60);
            }
            if (hit && dx * dx + dy * dy < r * r) {
                // The retail damage wedge points up in texture space.
                double k = 45. / r;
                auto mask = damage.filtered(63.5 + (dx * hc + dy * hs) * k,
                                            63.5 + (dy * hc - dx * hs) * k);
                f.blend(x + dx, y + dy, 0xffe000,
                        unsigned((mask >> 24) * std::min(1., p.hurt * 4)));
            }
            // Rotate both the north label and ring from the same texture.
            double factor = (reverseNorth ? -45. : 45.) / r;
            uint32_t c = ring.filtered(63.5 + east * factor, 63.5 - north * factor);
            // The ring image uses half-intensity green. Preserve the
            // black N while matching the brighter rim in retail captures.
            f.blend(x + dx, y + dy, std::min(0xff00u, (c & 0xff00) * 2), c >> 24);
        }
    auto project = [&](double east, double north) {
        return std::pair<int, int>{int(std::round((east * cs - north * sn) * meter)),
                                   int(std::round((-north * cs - east * sn) * meter))};
    };
    // Give each authored volume a separate ID so adjoining blocks
    // retain their boundary. Models without volumes share a roof mask.
    if (world && r > 2) {
        int stride = 2 * r + 3;
        std::vector<unsigned> roof(size_t(stride) * stride);
        unsigned nextVolume = 1;
        auto cell = [&](int i, int j) -> unsigned & {
            return roof[(j + r + 1) * stride + i + r + 1];
        };
        for (const auto &o : world->objects) {
            if (!o.visible || !o.mesh || !mapBuilding(o.type))
                continue;
            double east = o.position.x - p.x, north = o.position.y - p.y;
            if (east * east + north * north > (radius + o.radius) * (radius + o.radius))
                continue;
            double u = (east * cs - north * sn) * meter, v = (-north * cs - east * sn) * meter;
            double c = (o.c * cs + o.s * sn) * meter, q = (o.s * cs - o.c * sn) * meter;
            auto top = [&](Vertex a) {
                return Vertex{u + a.x * c + a.z * q, v + a.x * q - a.z * c, 0};
            };
            auto fill = [&](Vertex a, Vertex b, Vertex d, unsigned id) {
                if (a.y > b.y)
                    std::swap(a, b);
                if (b.y > d.y)
                    std::swap(b, d);
                if (a.y > b.y)
                    std::swap(a, b);
                if (d.y - a.y < .001)
                    return;
                for (int j = std::max(-r, int(std::ceil(a.y))); j < d.y && j <= r; ++j) {
                    auto edge = [&](Vertex l, Vertex h) {
                        return l.x + (h.x - l.x) * (j - l.y) / (h.y - l.y);
                    };
                    auto left = edge(a, d), right = j < b.y ? edge(a, b) : edge(b, d);
                    if (left > right)
                        std::swap(left, right);
                    for (int i = std::max(-r, int(std::ceil(left))); i <= right && i <= r; ++i)
                        cell(i, j) = id;
                }
            };
            if (o.footprint) {
                for (const auto &volume : *o.footprint) {
                    ++nextVolume;
                    for (const auto &tri : volume)
                        fill(top(tri[0]), top(tri[1]), top(tri[2]), nextVolume);
                }
            } else {
                for (const auto &tri : *o.mesh)
                    if (std::min({tri.a.y, tri.b.y, tri.c.y}) >= .5)
                        fill(top(tri.a), top(tri.b), top(tri.c), 1);
            }
        }
        for (int j = -r; j <= r; ++j)
            for (int i = -r; i <= r; ++i) {
                if (i * i + j * j >= (r - 2) * (r - 2))
                    continue;
                auto id = cell(i, j);
                if (id && id >= std::max({cell(i - 1, j), cell(i + 1, j),
                                          cell(i, j - 1), cell(i, j + 1)}))
                    f.blend(x + i, y + j, 0xaaaaaa, 240);
                else if (id || cell(i - 1, j) || cell(i + 1, j) || cell(i, j - 1) || cell(i, j + 1))
                    f.blend(x + i, y + j, 0, 145);
            }
    }
    // Retail TSD atlas, 19 cells of 16 pixels each. The pointed end of
    // a vehicle symbol faces up at heading zero.
    auto icon = [&](int cell, int dx, int dy, double angle, double width, uint32_t tint,
                    double across = 1.) {
        double c = std::cos(angle), s = std::sin(angle), k = 16. / (width * f.scale);
        int n = int(std::ceil(11. / k));
        for (int j = -n; j <= n; ++j)
            for (int i = -n; i <= n; ++i) {
                if ((dx + i) * (dx + i) + (dy + j) * (dy + j) >= r * r)
                    continue;
                double u = 7.5 + (i * c + j * s) * k / across;
                double v = 7.5 + (j * c - i * s) * k;
                if (u < 0 || u > 15 || v < 0 || v > 15)
                    continue;
                auto color = icons.filtered(u, v + cell * 16);
                auto ink = tint == 0xffffff ? color : Image::mix(0, tint, (color >> 8) & 255);
                f.blend(x + dx + i, y + dy + j, ink, color >> 24);
            }
    };
    constexpr uint32_t blue = 0x6080ff, neutral = 0x40ff40, yellow = 0xffe000;
    for (size_t i = 0; i < objects.size(); ++i) {
        const auto &o = objects[i];
        if (!o.alive || o.team == 2)
            continue;
        double east = o.x - p.x, north = o.y - p.y;
        if (east * east + north * north > (radius + 20) * (radius + 20))
            continue;
        auto [u, v] = project(east, north);
        double angle = (o.heading - p.heading) * .017453292519943295;
        auto tint = o.team == 1 || (p.carrier && o.id == p.carrier) ? blue : 0xaaaaaa;
        auto type = [&](std::initializer_list<int> values) {
            return std::find(values.begin(), values.end(), o.type) != values.end();
        };
        // In the range grid the supplies rotate with their cases. Lettered
        // markers and the blue flag stay upright at every object heading.
        if (type({2041, 2044}))
            icon(16, u, v, angle, 6, neutral);
        else if (type({2042, 2045}))
            icon(17, u, v, angle, 6, neutral);
        else if (type({1125, 1165, 1186}))
            icon(13, u, v, 0, 12, neutral);
        else if (type({4091}))
            icon(2, u, v, 0, 13, blue);
        else if (type({1869, 1879}))
            icon(12, u, v, 0, 11, yellow);
        else if (type({1871, 1877, 1880, 1881, 1882, 1902}))
            icon(4, u, v, 0, 11, o.team == 1 ? blue : yellow);
        else if (type({1887, 1901}))
            icon(0, u, v, angle, 11, o.team == 1 ? blue : neutral);
        // The parked C-130 (1250) is scenery in TS07 and BH15.
        else if (type({6259}))
            icon(18, u, v, angle, 28, tint);
        else if (type({6284}))
            icon(11, u, v, angle, 46, tint, .8);
        else if (type({1236})) {
            // The Lost Convoy escort uses h_bhawkf and has no
            // separately placed pilot to supply the friendly marker.
            if (o.team == 0 && o.model == "h_bhawkf")
                tint = blue;
            icon(11, u, v, angle, std::clamp(1040. / radius, 26., 54.), tint);
        } else if (type({1232, 1244, 6206}))
            icon(11, u, v, angle, 28, tint);
        else if (type({1242, 1243, 1269, 1272, 1287, 1289, 4643})) {
            // The TS01 transport pair is green even on the player's
            // own aircraft. The neutral BH03 Black Hawk remains blue.
            if (o.team == 0 && type({1287, 1289}))
                tint = 0x43c742;
            icon(11, u, v, angle, std::min(54., 54. * 40. / radius), tint);
        } else if (type({1256, 6214, 6252, 6324}))
            icon(15, u, v, angle, 15, o.team == 0 ? 0x43c742 : blue);
        // Parked and wrecked variants have no contact, even where the
        // corresponding driveable truck in the next column has one.
        else if (type({1221, 1234, 1251, 1254, 1257, 1259, 1283}))
            continue;
        else if (type({1220, 1253, 1258, 1261, 1265, 1266, 1285, 1286, 1290}))
            icon(10, u, v, angle, 11, o.team == 0 ? neutral : blue);
        else if (type({2121, 2134, 4622}))
            icon(9, u, v, angle, 10, tint);
        else if (type({1216, 1219, 1226, 1230, 1235, 1237, 1239, 1240, 1241, 1245, 1255, 1267,
                       1268, 1273, 1274, 1276, 1284, 1288, 2119, 2120, 4610, 6207, 6369})) {
            // The BH01 convoy includes unassigned Humvees with friendly crews.
            if (o.team == 0 && (o.type == 1276 || (o.group > 0 && type({1226, 1241, 1284}))))
                tint = blue;
            icon(10, u, v, angle, std::clamp(390. / radius, 10., 17.), tint);
        } else if (i >= actorStart && o.team == 1)
            icon(0, u, v, angle, 10, blue);
    }
    icon(3, 0, 0, 0, 13, blue);
    if (waypoint) {
        double dx = waypoint->x - p.x, dy = waypoint->y - p.y, dz = waypoint->z - p.z;
        double range = std::hypot(dx, dy);
        // BH08 waypoint sweeps put the level band about two metres
        // either side of the torso. TS10's mounted gun stays level
        // with Alpha three metres above the vehicle's base.
        double center = p.carrier ? (p.usingGun ? 1. : .86)
                        : p.posture == Posture::Prone ? .16
                        : p.posture == Posture::Crouching ? .48 : .86;
        int elevation = dz > center + 2 ? 1 : dz < center - 2 ? -1 : 0;
        int height = elevation > 0 ? 0 : elevation < 0 ? 1 : 2;
        uint32_t tint = elevation > 0 ? 0xffa000 : elevation < 0 ? 0x4080ff : 0x00e000;
        Frame radarFrame{f.pixels, f.w, f.h, f.scale * .625};
        radarFrame.sprite(indicator, x - 115 * f.scale, y - (9 + 7 * elevation) * f.scale, 255, tint,
                     {0, height * 32, 32, 32});
        if (range > .01) {
            double direction = std::atan2(dx, dy) - a;
            double reach = std::min(r * .93, range * meter);
            for (int i = 0; i <= reach; ++i)
                f.blend(x + int(std::round(i * std::sin(direction))),
                        y - int(std::round(i * std::cos(direction))), tint, 238);
            icon(7, int(reach * std::sin(direction)), int(-reach * std::cos(direction)),
                 direction, 17, tint);
        }
        auto distance = std::to_string(displayMetres(dx, dy));
        // Jungle Raid displays "to null" for the unnamed player path.
        auto label = waypoint->model.empty() ? " m to null" : " m to " + waypoint->model;
        double right = x + 78 * f.scale, top = y + 117 * f.scale;
        auto width = [&](const std::string &str) {
            double sum = 0;
            for (unsigned char c : str)
                sum += glyphs[c].w - 3;
            return sum * f.scale;
        };
        double end = right - width(label), begin = end - width(distance) - 5 * f.scale;
        int h = int(17 * f.scale);
        for (int j = 0; j <= h; j++)
            for (int i = int(begin); i <= int(end); i++) {
                bool edge = !j || j == h || i == int(begin) || i == int(end);
                f.blend(i, int(top) + j, edge ? green : 0, edge ? 175 : 100);
            }
        text(f, right + 1, top + 2, distance + label, true, 0);
        text(f, right, top + 1, distance + label, true);
    }
}
} // namespace bhd
