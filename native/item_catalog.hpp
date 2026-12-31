#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

namespace bhd::items {
using Catalog = std::map<int, std::string>;
inline Catalog parse(const std::string &text) {
    Catalog entries;
    std::istringstream input(text);
    std::string line;
    unsigned n = 0;
    while (std::getline(input, line)) {
        ++n;
        line.resize(std::min(line.size(), line.find('#')));
        std::istringstream row(line);
        row >> std::ws;
        if (row.eof()) continue;
        int id = 0;
        std::string model, trailing;
        if (!(row >> id >> model) || row >> trailing || id < 1 || id > 65535 ||
            model.size() > 11 || model.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos ||
            !entries.emplace(id, model).second)
            throw std::runtime_error("Invalid or duplicate item on line " + std::to_string(n));
        if (entries.size() > 3000)
            throw std::runtime_error("OpenBHD items.def exceeds 3000 definitions");
    }
    return entries;
}

// Only read a separate, explicitly named OpenBHD override. Never treat a
// retail script or archive as a loose plaintext catalogue.
inline Catalog overrides(const std::filesystem::path &root) {
    auto path = root / "OpenBHD" / "items.def";
    if (!std::filesystem::exists(path)) return {};
    if (!std::filesystem::is_regular_file(path) || std::filesystem::is_symlink(path))
        throw std::runtime_error("Expected a regular OpenBHD items.def");
    auto length = std::filesystem::file_size(path);
    if (length > 512 * 1024) throw std::runtime_error("Oversized OpenBHD items.def");
    std::string text(static_cast<size_t>(length), '\0');
    std::ifstream file(path, std::ios::binary);
    if (!file.read(text.data(), static_cast<std::streamsize>(length)))
        throw std::runtime_error("Cannot read OpenBHD items.def");
    return parse(text);
}
} // namespace bhd::items
