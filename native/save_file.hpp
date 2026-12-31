#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <memory>
#endif

namespace bhd {
inline std::filesystem::path quickSavePath() {
    std::filesystem::path root;
#ifdef _WIN32
    PWSTR local = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local);
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> folder(local, &CoTaskMemFree);
    if (SUCCEEDED(result) && folder)
        root = folder.get();
#else
    if (auto dir = std::getenv("XDG_STATE_HOME"))
        root = dir;
    if (!root.is_absolute())
        if (auto home = std::getenv("HOME"))
            root = std::filesystem::path(home) / ".local" / "state";
#endif
    if (!root.is_absolute())
        throw std::runtime_error("Cannot locate your local save folder");
    if (root == root.root_path())
        throw std::runtime_error("Invalid state directory");
    for (const auto &part : root)
        if (part == ".." || part == ".")
            throw std::runtime_error("Invalid state directory component");
    auto saves = std::filesystem::weakly_canonical(root);
    for (const char *component : {"BHD64", "Saves"}) {
        saves /= component;
        if (std::filesystem::is_symlink(std::filesystem::symlink_status(saves)))
            throw std::runtime_error("Refusing redirected save folder");
    }
    return saves / "quick.bhd64";
}

namespace save_file {
constexpr size_t limit = 64 * 1024 * 1024;
constexpr char magic[] = "BHD64SAV";
constexpr uint32_t version = 1;

inline uint32_t checksum(const std::string &data) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t n = 0; n < t.size(); ++n) {
            auto v = n;
            for (int j = 0; j < 8; ++j)
                v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0u);
            t[n] = v;
        }
        return t;
    }();
    uint32_t v = 0xffffffffu;
    for (unsigned char c : data)
        v = (v >> 8) ^ table[(v ^ c) & 255];
    return ~v;
}

inline uint32_t number(std::istream &in) {
    uint32_t value = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        int c = in.get();
        if (c < 0)
            throw std::runtime_error("Truncated save header");
        value |= uint32_t(c) << shift;
    }
    return value;
}

inline void store(std::ostream &out, uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
        out.put(char((value >> shift) & 255));
}
} // namespace save_file

inline std::string readSave(const std::filesystem::path &path) {
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path)))
        throw std::runtime_error("No regular save file found");
    std::ifstream in(path, std::ios::binary);
    std::string signature(sizeof(save_file::magic) - 1, '\0');
    if (!in.read(signature.data(), signature.size()) || signature != save_file::magic)
        throw std::runtime_error("Unrecognized save file");
    if (save_file::number(in) != save_file::version)
        throw std::runtime_error("Unsupported save version");
    auto length = save_file::number(in);
    auto expected = save_file::number(in);
    if (length > save_file::limit || std::filesystem::file_size(path) != length + 20u)
        throw std::runtime_error("Invalid save length");
    std::string data(length, '\0');
    if (!in.read(data.data(), length) || save_file::checksum(data) != expected)
        throw std::runtime_error("Damaged save data");
    return data;
}

inline void writeSave(const std::filesystem::path &path, const std::string &payload) {
    namespace fs = std::filesystem;
    if (path.extension() != ".bhd64" || payload.size() > save_file::limit)
        throw std::runtime_error("Invalid save name or size");
    if (path.has_parent_path())
        fs::create_directories(path.parent_path());

    // Reserve a private staging name on the destination volume. Never
    // truncate an existing temporary file or follow a link left by a crash.
    fs::path staging;
    for (int attempt = 0; ; ++attempt) {
        if (attempt == 64)
            throw std::runtime_error("Cannot reserve a temporary save directory");
        staging = path;
        staging += ".writing-" + std::to_string(attempt);
        if (fs::create_directory(staging))
            break;
    }
    auto temp = staging / "data";
    std::error_code ignored;
    try {
        std::ofstream out(temp, std::ios::binary);
        out.write(save_file::magic, sizeof(save_file::magic) - 1);
        save_file::store(out, save_file::version);
        save_file::store(out, uint32_t(payload.size()));
        save_file::store(out, save_file::checksum(payload));
        out.write(payload.data(), std::streamsize(payload.size()));
        out.close();
        if (!out)
            throw std::runtime_error("Cannot write save data");
        if (fs::exists(fs::symlink_status(path)))
            readSave(path); // Preserve foreign, damaged or newer saves.
#ifdef _WIN32
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace save file");
#else
        fs::rename(temp, path);
#endif
    } catch (...) {
        fs::remove(temp, ignored);
        fs::remove(staging, ignored);
        throw;
    }
    fs::remove(staging, ignored);
}
} // namespace bhd
