#pragma once
#include "terrain.hpp"
#include "wac.hpp"
#include <memory>

namespace bhd {
struct Rifle;
struct MeshSink;
struct Sky;
class Shadows;
struct World;
// Optional wall-clock measurements in milliseconds, including worker joins.
struct DrawTimes {
    double setup = 0, ground = 0, geometry = 0, occlusion = 0, water = 0, effects = 0;
};
class Scene {
    struct Data;
    std::shared_ptr<Data> data;

  public:
    std::string status;
    bool nightVision = false;
    static constexpr double entryPitch = 0.;
    enum class Slot { Primary, Charge, Detonator };
    bool select(const Player &, Slot);
    Slot slot() const;
    int charges() const;
    bool useEquipment(const Terrain &, const Player &, double pitch);
    bool friendlyInSight(const Terrain &, const Player &, double pitch) const;
    GunPrompt gunPrompt(const Player &, double pitch) const;
    const std::vector<WacRuntime::AudioRequest> &voices() const;
    const EventRuntime &missionEvents() const;
    size_t actorCount() const;
    int health(int ssn) const;
    const Object *waypoint() const;
    const World *world() const;
    const std::vector<Object> &shots() const;
    std::string equipped() const;
    void load(const std::filesystem::path &root, const Mission &mission, const Terrain &terrain,
              bool enhanced = false);
    bool toggleBowGun(Player &);
    bool changePosture(Player &, Posture);
    bool jump(const Player &, const Terrain &);
    bool reboard(const Player &player, const Terrain &terrain);
    bool dismount(Player &player, const Terrain &terrain);
    const std::vector<Object> &positions() const;
    void move(Player &player, const Terrain &terrain, double dt, double forward, double right,
              double turn, double pitch = 0, int lean = 0, Rifle *rifle = nullptr);
    void versus(bool teams);
    void respawn(size_t slot);
    void team(const std::vector<Player *> &players, size_t local, bool revive = false);
    bool clearFormation(const Player &leader, const Player &candidate) const;
    bool canRevive(size_t helper, size_t fallen, const Terrain &terrain) const;
    void participant(size_t slot);
    void leader(size_t slot);
    void draw(const Terrain &terrain, const Player &player, double pitch, double zoom, int width,
              int height, uint32_t *pixels, double reload = 0, bool observer = false,
              std::vector<uint8_t> *skyMask = nullptr, DrawTimes *profile = nullptr,
              bool magnifyNight = true, MeshSink *meshes = nullptr, bool clearPreview = false,
              double deathAge = -1);
    bool fire(const Terrain &terrain, const Player &player, double pitch);
};
void groundFrame(const Terrain &, const Player &, int, int, uint32_t *, double, double, float *,
                 const WacRuntime::Weather &weather = {}, const Sky *skyMap = nullptr,
                 double elapsed = 0, float *surface = nullptr, bool reflection = false,
                 const Shadows *shadows = nullptr, bool enhanced = false, MeshSink *meshes = nullptr);
} // namespace bhd
