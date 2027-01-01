#pragma once
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <string_view>

namespace bhd::audio {
inline constexpr const char *modeNames[] = {"Mono",       "Stereo",       "Spatial 3D",
                                            "Headphones", "Surround 5.1", "Surround 7.1"};
inline constexpr const char *modeKeys[] = {"mono", "stereo", "spatial", "headphones", "5.1", "7.1"};
struct Options {
    int mode = 1;
    int master = 80, effects = 100, voice = 100, ambience = 100, reverb = 0;
    bool night = false;
    int music = 45;
    int channels() const { return mode == 5 ? 8 : mode == 4 ? 6 : mode == 0 ? 1 : 2; }
};

inline std::string_view environment(const char *key) {
    const char *value = std::getenv(key);
    return value ? std::string_view(value) : std::string_view();
}
inline bool muted() { return environment("BHD_MUTE") == "1"; }

// Only the game thread reads settings. The device uses a snapshot.
inline Options &settings() {
    static Options config = [] {
        Options result;
        const auto mode = environment("BHD_AUDIO");
        for (int i = 0; i < 6; ++i)
            if (mode == modeKeys[i])
                result.mode = i;
        auto volume = [](const char *key, int &out) {
            auto value = environment(key);
            if (value.empty())
                return;
            int parsed = 0;
            auto end = value.data() + value.size();
            auto rc = std::from_chars(value.data(), end, parsed);
            if (rc.ec == std::errc{} && rc.ptr == end && parsed >= 0 && parsed <= 100)
                out = parsed;
        };
        volume("BHD_VOLUME", result.master);
        volume("BHD_EFFECTS", result.effects);
        volume("BHD_VOICE", result.voice);
        volume("BHD_AMBIENCE", result.ambience);
        volume("BHD_REVERB", result.reverb);
        volume("BHD_MUSIC", result.music);
        result.night = environment("BHD_NIGHT_AUDIO") == "1";
        return result;
    }();
    return config;
}
} // namespace bhd::audio
