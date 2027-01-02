#pragma once
#include "audio_score.hpp"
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

inline Music readMusic(std::istream &stream, std::string_view cue, bool sections,
                       const MusicPlan &plan = {}, size_t *loopFrame = nullptr,
                       std::vector<size_t> *boundaries = nullptr) {
    const auto &order = plan.order;
    constexpr size_t stride = 4104, maxBytes = 12 * 1024 * 1024;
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
    struct Range {
        size_t start, amount;
    };
    std::vector<Range> ranges;
    size_t bytes = 0;
    if (order.size() > 64)
        return {};
    char suffix = 'a';
    for (size_t i = 0; i < (order.empty() ? count : order.size()); ++i) {
        if (!order.empty()) {
            if (order[i] >= count)
                return {};
            stream.seekg(std::streamoff(24 + order[i] * 32));
        }
        if (!read(32))
            return {};
        std::string_view name(reinterpret_cast<char *>(block.data()), 16);
        name = name.substr(0, name.find('\0'));
        if (order.empty() && (sections ? (name.size() != cue.size() + 1 || name.back() != suffix ||
                                          name.substr(0, cue.size()) != cue)
                                       : name != cue)) {
            if (bytes)
                break;
            continue;
        }
        const size_t start = word(16), amount = word(20);
        if (word(24) != stride || !amount || amount % stride || amount > maxBytes - bytes ||
            start < 24 + 32 * count ||
            (order.empty() && bytes && start != ranges.front().start + bytes) ||
            start + amount > uint64_t(length))
            return {};
        ranges.push_back({start, amount});
        bytes += amount;
        if (!order.empty())
            continue;
        if (!sections || suffix == 'z')
            break;
        ++suffix;
    }
    if (!bytes)
        return {};
    auto frames = std::make_shared<MusicFrames>();
    frames->reserve(bytes / 2);
    for (size_t section = 0; section < ranges.size(); ++section) {
        const auto &range = ranges[section];
        if (boundaries)
            boundaries->push_back(frames->size());
        if (loopFrame && plan.loop == section)
            *loopFrame = frames->size();
        stream.seekg(std::streamoff(range.start));
        for (size_t i = 0; i < range.amount; i += stride) {
            if (!read(stride))
                return {};
            size_t n = word(0);
            if (!n || n % 2 || n > stride - 8 || block[4] > 7 || block[5] > 7)
                return {};
            for (size_t j = 8; j < n + 8; j += 2)
                frames->push_back({int16_t((int(block[j]) - 128) * (256 >> block[4])),
                                   int16_t((int(block[j + 1]) - 128) * (256 >> block[5]))});
        }
    }
    if (boundaries)
        boundaries->push_back(frames->size());
    return frames;
}

inline Music loadMusic(const std::filesystem::path &root, MusicRequest cue, size_t &loopFrame,
                       MusicPlan *current = nullptr, const MusicBranch *branch = nullptr) {
    loopFrame = 0;
    if (current)
        *current = {};
    if (cue.code == "MENU") {
        std::ifstream stream(root / "menumus.sbf", std::ios::binary);
        return readMusic(stream, "MENU101", true);
    }
    if (cue.code.empty())
        return {};
    const bool expansion = cue.code.substr(0, 2) == "TS";
    try {
        auto plan = musicPlan(member(root / (expansion ? "EXP1.PFF" : "localres.pff"),
                                     expansion ? "exp1.bin" : "gamemus.bin"),
                              cue, branch);
        if (plan.order.empty())
            return {};
        std::ifstream stream(root / (expansion ? "EXP1.sbf" : "gamemus.sbf"), std::ios::binary);
        auto track = readMusic(stream, {}, false, plan, &loopFrame, &plan.boundaries);
        if (track && !plan.loop)
            loopFrame = track->size();
        if (track && current)
            *current = std::move(plan);
        return track;
    } catch (const std::runtime_error &) {
        return {};
    }
}
} // namespace bhd::audio
