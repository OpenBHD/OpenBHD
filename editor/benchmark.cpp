// Profile the native gameplay path without a window, audio or save files.
#include "../native/playtest.hpp"
#include "../native/session.hpp"
#include "../native/hud.hpp"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <map>

using namespace bhd;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {
int integer(const fs::path &arg, int low, int high) {
    auto s = arg.string();
    if (!s.empty() && s.size() <= 5 && s.find_first_not_of("0123456789") == std::string::npos) {
        int value = std::stoi(s);
        if (value >= low && value <= high) return value;
    }
    throw std::runtime_error("Invalid benchmark parameter");
}

double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

struct Sample {
    double simulation, render, hud;
    double x, y, z;
    int health;
    size_t events;
    DrawTimes draw;
};

// Geometry is a workload indicator, not attributed render time. Inspect
// the final pose outside the timed section, including repeated instances.
void geometry(const Scene &scene, const Player &p) {
    struct Group {
        int type = 0, example = 0;
        size_t count = 0, triangles = 0;
        double distance = 1e9;
    };
    std::map<int, Group> groups;
    const auto &world = *scene.world();
    size_t near = 0;
    for (const auto &obj : world.objects) {
        if (!obj.visible || !obj.mesh || obj.object < 0 ||
            size_t(obj.object) >= scene.positions().size()) continue;
        auto d = obj.position - Vertex{p.x, p.y, p.z};
        double distance = std::sqrt(dot(d, d));
        if (distance > 150.) continue;
        const auto &o = scene.positions()[obj.object];
        auto &g = groups[o.type];
        g.type = o.type;
        ++g.count;
        g.triangles += obj.mesh->size();
        near += obj.mesh->size();
        if (distance < g.distance) {
            g.distance = distance;
            g.example = o.id;
        }
    }
    std::vector<Group> top;
    for (const auto &entry : groups) top.push_back(entry.second);
    std::stable_sort(top.begin(), top.end(), [](const Group &a, const Group &b) {
        return a.triangles > b.triangles;
    });
    std::cout << ",\"geometry\":{\"instances\":" << world.objects.size()
              << ",\"triangles\":" << world.triangles << ",\"nearbyTriangles\":" << near
              << ",\"radius\":150,\"groups\":[";
    for (size_t i = 0; i < std::min<size_t>(5, top.size()); ++i) {
        const auto &g = top[i];
        if (i) std::cout << ',';
        std::cout << "{\"type\":" << g.type << ",\"ssn\":" << g.example
                  << ",\"metres\":" << g.distance << ",\"count\":" << g.count
                  << ",\"triangles\":" << g.triangles << '}';
    }
    std::cout << "]}";
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) try {
#else
int main(int argc, char **argv) try {
#endif
    if (argc != 11)
        throw std::runtime_error("Usage: benchmark GAME BMS BASE START WIDTH HEIGHT FRAMES WARMUP ENHANCED SKIP");
    const fs::path root(argv[1]);
    Playtest source;
    source.bms = argv[2];
    source.base = fs::path(argv[3]).string();
    source.start = integer(argv[4], 1, 4);
    int w = integer(argv[5], 320, 1280), h = integer(argv[6], 180, 720);
    int frames = integer(argv[7], 10, 300), warmup = integer(argv[8], 0, 30);
    bool enhanced = integer(argv[9], 0, 1) != 0;
    int skip = integer(argv[10], 0, 600);
    auto codes = catalog(root);
    if (std::find(codes.begin(), codes.end(), source.base) == codes.end())
        throw std::runtime_error("Missing base mission");
    std::vector<uint32_t> pixels(size_t(w) * h);
    std::vector<Sample> samples;
    samples.reserve(frames);
    auto start = Clock::now();
    auto map = source.load();
    auto read = Clock::now();
    auto terrain = loadTerrain(root, map);
    auto ground = Clock::now();
    Session s;
    s.begin(root, map, terrain, enhanced);
    auto ready = Clock::now();
    Hud hud(root / "localres.pff", s.rifle.profile);
    auto loaded = Clock::now();
    auto &p = s.player;
    const auto &events = s.scene.missionEvents();
    int skipped = 0, warmed = 0;
    auto step = [&] { s.apply(terrain, s.input(Action::Frame, .05)); };
    for (; skipped < skip && !s.ended(); ++skipped) step();
    for (int i = 0; i < warmup + frames && !s.ended(); ++i) {
        auto t0 = Clock::now();
        step();
        DrawTimes draw;
        auto t1 = Clock::now();
        double pitch = s.rifle.angle(s.pitch);
        s.scene.draw(terrain, p, pitch, s.rifle.zoom(), w, h, pixels.data(),
                     s.rifle.reload / Rifle::reloadTime, false, nullptr, &draw);
        auto t2 = Clock::now();
        hud.draw(pixels.data(), w, h, map, p, terrain, s.rifle, s.scene.status,
                 &s.scene.positions(), s.scene.waypoint(), s.scene.world(),
                 s.scene.gunPrompt(p, pitch), s.scene.friendlyInSight(terrain, p, pitch));
        auto t3 = Clock::now();
        if (i < warmup) ++warmed;
        else samples.push_back({ms(t0, t1), ms(t1, t2), ms(t2, t3), p.x, p.y, p.z, p.health, events.fired, draw});
    }
    std::cout << std::setprecision(12)
              << "{\"loadMs\":{\"mission\":" << ms(start, read) << ",\"terrain\":" << ms(read, ground)
              << ",\"scene\":" << ms(ground, ready) << ",\"hud\":" << ms(ready, loaded)
              << ",\"total\":" << ms(start, loaded) << "},\"skipped\":" << skipped
              << ",\"warmed\":" << warmed << ",\"landBytes\":" << map.terrainEdits.size()
              << ",\"waterMetres\":" << terrain.water << ",\"actors\":" << s.scene.actorCount()
              << ",\"health\":" << p.health << ",\"result\":" << int(events.result)
              << ",\"fired\":" << events.fired << ",\"unsupported\":" << events.unsupported
              << ",\"position\":[" << p.x << ',' << p.y << ',' << p.z << "],\"samples\":[";
    bool first = true;
    for (const auto &v : samples) {
        if (!first) std::cout << ',';
        first = false;
        std::cout << '[' << v.simulation << ',' << v.render << ',' << v.hud << ','
                  << v.x << ',' << v.y << ',' << v.z << ',' << v.health << ',' << v.events
                  << ',' << v.draw.setup << ',' << v.draw.ground << ',' << v.draw.geometry
                  << ',' << v.draw.occlusion << ',' << v.draw.water << ',' << v.draw.effects << ']';
    }
    std::cout << ']';
    geometry(s.scene, p);
    std::cout << "}\n";
    return std::cout ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
