#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string_view>
#include <vector>

namespace bhd::audio {
// Only local SBF0 banks. The title and Team Sabre cues are split into
// lettered sections. No filenames or offsets come from mission scripts.
using MusicFrames = std::vector<std::array<int16_t, 2>>;
using Music = std::shared_ptr<const MusicFrames>;

inline Music readMusic(std::istream &stream, std::string_view cue, bool sections) {
    constexpr size_t stride = 4104, maxBytes = 8 * 1024 * 1024;
    std::array<uint8_t, stride> block{};
    auto read = [&](size_t count) {
        return bool(stream.read(reinterpret_cast<char *>(block.data()), std::streamsize(count)));
    };
    auto word = [&](size_t i) {
        return uint32_t(block[i]) | (uint32_t(block[i + 1]) << 8) | (uint32_t(block[i + 2]) << 16) |
               (uint32_t(block[i + 3]) << 24);
    };
    stream.seekg(0, std::ios::end);
    const std::streamoff length = stream.tellg();
    stream.seekg(0);
    if (length < 24 || !read(24) || word(0) != 0x30464253 || word(4) != 256 || word(8) != 1 ||
        word(16) != 24 || word(20) > 4096)
        return {};
    const size_t count = word(20);
    size_t offset = 0, bytes = 0;
    char suffix = 'a';
    for (size_t i = 0; i < count; ++i) {
        if (!read(32))
            return {};
        std::string_view name(reinterpret_cast<char *>(block.data()), 16);
        name = name.substr(0, name.find('\0'));
        if (sections ? (name.size() != cue.size() + 1 || name.back() != suffix ||
                        name.substr(0, cue.size()) != cue)
                     : name != cue) {
            if (bytes)
                break;
            continue;
        }
        const size_t start = word(16), amount = word(20);
        if (word(24) != stride || !amount || amount % stride || amount > maxBytes - bytes ||
            start < 24 + 32 * count || (bytes && start != offset + bytes) ||
            start + amount > uint64_t(length))
            return {};
        if (!bytes)
            offset = start;
        bytes += amount;
        if (!sections || suffix == 'z')
            break;
        ++suffix;
    }
    if (!bytes)
        return {};
    stream.seekg(std::streamoff(offset));
    auto frames = std::make_shared<MusicFrames>();
    frames->reserve(bytes / 2);
    for (size_t i = 0; i < bytes; i += stride) {
        if (!read(stride))
            return {};
        size_t n = word(0);
        if (!n || n % 2 || n > stride - 8 || block[4] > 7 || block[5] > 7)
            return {};
        for (size_t j = 8; j < n + 8; j += 2)
            frames->push_back({int16_t((int(block[j]) - 128) * (256 >> block[4])),
                               int16_t((int(block[j + 1]) - 128) * (256 >> block[5]))});
    }
    return frames;
}

inline Music loadMusic(const std::filesystem::path &root, std::string_view code) {
    if (code == "FAIL_1" || code == "WIN_4" || code == "colofail" || code == "colosucc" ||
        code == "iranfail" || code == "iransucc") {
        std::ifstream stream(root / (code == "FAIL_1" || code == "WIN_4" ? "gamemus.sbf" : "EXP1.sbf"),
                             std::ios::binary);
        return readMusic(stream, code, false);
    }
    struct Entry {
        std::string_view mission, cue;
    };
    static constexpr Entry entries[] = {
        {"MENU", "MENU101"}, {"BH01", "MARKA001"},  {"BH02", "BANDIT01"}, {"BH03", "RIVER001"},
        {"BH04", "GASA001"}, {"BH06", "BE001"},     {"BH08", "RADIO01"},  {"BH10", "RUSS01"},
        {"BH11", "SHAT01"},  {"BH13", "DIPIM001"},  {"BH14", "SHORE01"},  {"BH15", "IRENE01"},
        {"BH16", "LOST01"},  {"BH17", "VALIANT01"}, {"BH18", "STAND01"},  {"BH19", "MOG01"},
        {"TS01", "m1a010"},  {"TS02", "m2a010"},    {"TS03", "m3a010"},   {"TS04", "m4a030"},
        {"TS05", "m5a010"},  {"TS06", "m6a020"},    {"TS07", "m7a010"},   {"TS08", "m8a010"},
        {"TS09", "m9a010"},  {"TS10", "m10a010"},   {"TS11", "m11a010"}};
    for (auto entry : entries) {
        if (entry.mission != code)
            continue;
        const bool expansion = code.front() == 'T';
        auto file = root / (expansion        ? "EXP1.sbf"
                            : code == "MENU" ? "menumus.sbf"
                                             : "gamemus.sbf");
        std::ifstream stream(file, std::ios::binary);
        return readMusic(stream, entry.cue, expansion || code == "MENU");
    }
    return {};
}
} // namespace bhd::audio
