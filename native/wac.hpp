#pragma once
#include "events.hpp"
#include <memory>

namespace bhd {
// The script interpreter only updates mission state and produces data.
// Optional voice samples are resolved from local archives at construction.
class WacRuntime {
  public:
    using Color = std::array<double, 3>;
    struct Weather {
        Color sun{-1, -1, -1}, sky{-1, -1, -1}, ground{-1, -1, -1}, cloud{-1, -1, -1},
            fog{-1, -1, -1}, skyFog{-1, -1, -1}, ceiling{-1, -1, -1};
        int fogType = -1, skyHeight = -1, sunIntensity = -1, sunFadeSeconds = 0;
        double fogDistance = -1;
        double skySpeed = 0;
        Color water{68, 102, 118}, terrain{255, 255, 255}, vertex{128, 128, 128};
    } weather;
    explicit WacRuntime(const Mission &mission, const std::filesystem::path &root = {});
    static bool validatedEffects(const Mission &mission, const EventRuntime &initial);
    ~WacRuntime();
    WacRuntime(WacRuntime &&) noexcept;
    WacRuntime &operator=(WacRuntime &&) noexcept;
    void step(double dt, const Player &player, EventRuntime &events,
              const std::vector<Object> *positions = nullptr);

    struct Diagnostic {
        size_t line, block;
        std::string reason, operation;
    };
    static std::vector<Diagnostic> diagnose(const Mission &mission);
    size_t blockCount() const;
    void passengerExit(int ssn);
    void reserveVoice(double until);
    size_t fired = 0, unsupported = 0;
    std::string last, message;
    int seatbelt = -1;
    double quakeSeconds = 0;
    // One-step outputs, applied by Scene after the script commits.
    bool killPlayer = false;
    std::vector<EventRuntime::Command> movementOrders;
    // Pairs of mission object index and the new hit points or heading.
    std::vector<std::pair<size_t, int>> healthOrders, turnOrders, idleOrders;
    struct Strike {
        enum Kind { Mortar, LargeMine, Flashbang, Smoke } kind;
        int target;
        double time, x, y, z;
    };
    std::vector<Strike> strikes;
    std::vector<int> releaseOrders; // SSNs leaving emplaced weapons
    struct AudioRequest {
        std::string command, sound;
        int target = 0, distance = 0;       // Wave or SSNwave maximum distance, 0 for radio
        double time = 0, duration = 0;      // mission time and playback length in seconds
        std::shared_ptr<const Bytes> bytes; // original retail RIFF, empty for sound sets
    };
    // Consumer may inspect requests for this step. No automatic playback.
    std::vector<AudioRequest> audio;

  private:
    struct Program;
    std::unique_ptr<Program> code;
};
} // namespace bhd
