#pragma once
#include "checkpoint.hpp"
#include "save_file.hpp"

namespace bhd::slots {
namespace fs = std::filesystem;
constexpr int count = 9, side = 128;
struct Slot {
    std::string code;
    int number = 0;
    unsigned seconds = 0;
    std::vector<uint32_t> image;
    std::string payload;
};

inline fs::path file(const fs::path &base, const std::string &code, int number) {
    if (code.size() != 4 || (code.substr(0, 2) != "BH" && code.substr(0, 2) != "TS") ||
        code.find_first_not_of("0123456789", 2) != std::string::npos || number < 1 || number > count)
        throw std::runtime_error("Invalid mission save slot");
    return base / (code + "-" + std::to_string(number) + ".bhd64");
}

inline Slot read(const fs::path &path) {
    auto bytes = readSave(path);
    Slot slot;
    if (bytes.compare(0, 4, "SLOT") != 0) {
        // The first x64 build stored a single input journal without a thumbnail.
        checkpoint::require(path.filename() == "quick.bhd64");
        slot.payload = std::move(bytes);
        slot.code = checkpoint::mission(slot.payload);
        slot.number = 1;
        return slot;
    }
    checkpoint::Reader r{std::string_view(bytes).substr(4)};
    slot.number = int(r.byte());
    auto seconds = r.integer();
    checkpoint::require(seconds <= 200001);
    slot.seconds = unsigned(seconds);
    slot.image.resize(side * side);
    for (auto &pixel : slot.image) {
        auto red = r.byte(), green = r.byte(), blue = r.byte();
        pixel = red << 16 | green << 8 | blue;
    }
    slot.code = checkpoint::mission(r.data);
    checkpoint::require(file(path.parent_path(), slot.code, slot.number) == path, "Save in wrong slot");
    slot.payload.assign(r.data);
    return slot;
}

// Keep metadata, preview and journal together so an interrupted write cannot
// pair a new timestamp with an old mission.
inline int write(const fs::path &base, const std::string &payload, int used, int limit,
                 const std::vector<uint32_t> &pixels, int width, int height) {
    auto code = checkpoint::mission(payload);
    checkpoint::require(used >= 0 && used < limit && limit <= count, "No saves remaining");
    checkpoint::require(width > 0 && height > 0 && pixels.size() == size_t(width) * height,
                        "No gameplay frame available");
    auto path = file(base, code, used + 1);
    if (fs::exists(path))
        read(path);
    checkpoint::Reader controls{std::string_view(payload).substr(20)};
    double elapsed = 0;
    while (!controls.data.empty())
        elapsed += controls.next().dt;
    std::string bytes = "SLOT";
    bytes.push_back(char(used + 1));
    checkpoint::append(bytes, uint64_t(elapsed + 1e-8));
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            auto pixel = pixels[size_t((2*y + 1)*height / (2*side))*width + (2*x + 1)*width / (2*side)];
            for (int shift : {16, 8, 0})
                bytes.push_back(char(pixel >> shift));
        }
    bytes += payload;
    writeSave(path, bytes);
    return used + 1;
}

inline fs::path latest(const fs::path &legacy, const std::vector<std::string> &codes) {
    auto best = legacy;
    auto time = fs::is_regular_file(best) ? fs::last_write_time(best) : fs::file_time_type::min();
    for (const auto &code : codes)
        for (int number = 1; number <= count; ++number) {
            auto path = file(legacy.parent_path(), code, number);
            if (!fs::is_regular_file(path))
                continue;
            auto stamp = fs::last_write_time(path);
            if (stamp > time) {
                best = path;
                time = stamp;
            }
        }
    return best;
}
} // namespace bhd::slots
