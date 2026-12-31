#pragma once
#include "runtime.hpp"
#include "terrain_edits.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace bhd {
// The base selects the installed mission's asset names and script conventions.
// Geometry, events, spawns and any script content always come from loose files.
struct Playtest {
    std::filesystem::path bms, wac;
    std::string base;
    int start = 1;
    bool validate = false, enhanced = false;

    static Playtest options(const std::vector<std::filesystem::path> &args) {
        const char *usage = "Usage: BHD64 --playtest GAME MAP.bms [MAP.wac] --base BH01 "
                            "[--start 1..4] [--enhanced] [--validate]";
        if (args.empty())
            throw std::runtime_error(usage);
        Playtest t;
        t.bms = args.front();
        bool haveStart = false;
        for (size_t i = 1; i < args.size(); ++i) {
            if (args[i] == "--validate")
                t.validate = true;
            else if (args[i] == "--enhanced")
                t.enhanced = true;
            else if (args[i] == "--base" && i + 1 < args.size() && t.base.empty())
                t.base = args[++i].string();
            else if (args[i] == "--start" && i + 1 < args.size() && !haveStart) {
                auto value = args[++i].string();
                if (value.size() != 1 || value[0] < '1' || value[0] > '4')
                    throw std::runtime_error(usage);
                t.start = value[0] - '0';
                haveStart = true;
            } else if (i == 1 && args[i].native().find(std::filesystem::path("--").native()) != 0)
                t.wac = args[i];
            else
                throw std::runtime_error(usage);
        }
        if (t.base.empty())
            throw std::runtime_error(usage);
        return t;
    }

    Mission load(uint32_t *fingerprint = nullptr) const {
        namespace fs = std::filesystem;
        auto read = [](const fs::path &file) {
            if (!fs::is_regular_file(file))
                throw std::runtime_error("Missing playtest file: " + file.filename().u8string());
            auto size = fs::file_size(file);
            if (size > 128 * 1024 * 1024)
                throw std::runtime_error("Oversize playtest file");
            Bytes data(size);
            std::ifstream input(file, std::ios::binary);
            if (!input || (size && !input.read(reinterpret_cast<char *>(data.data()), size)))
                throw std::runtime_error("Cannot read playtest file: " + file.filename().u8string());
            return data;
        };
        auto bytes = read(bms);
        if (fingerprint)
            for (auto b : bytes)
                *fingerprint = (*fingerprint ^ b) * 16777619u;
        Mission map = parse(bytes, base, MapMode::Playtest);
        auto patch = bms;
        patch.replace_extension(".land");
        if (fs::exists(patch)) {
            if (fs::is_symlink(patch) || fs::file_size(patch) > TerrainEdits::maxSize)
                throw std::runtime_error("Invalid landscape sidecar");
            map.terrainEdits = read(patch);
            if (map.terrainEdits.empty()) throw std::runtime_error("Empty landscape sidecar");
            if (fingerprint)
                for (auto b : map.terrainEdits)
                    *fingerprint = (*fingerprint ^ b) * 16777619u;
        }
        patch.replace_extension(".models");
        if (fs::is_symlink(patch))
            throw std::runtime_error("Invalid model sidecar link");
        if (fs::exists(patch)) {
            if (!fs::is_regular_file(patch) || fs::file_size(patch) > 64 * 1024 * 1024)
                throw std::runtime_error("Invalid model sidecar");
            map.modelEdits = read(patch);
            if (fingerprint)
                for (auto b : map.modelEdits)
                    *fingerprint = (*fingerprint ^ b) * 16777619u;
        }
        int count = 0;
        for (const auto &o : map.objects)
            if (o.type == 6001 && ++count == start)
                map.start = o;
        if (start > count)
            throw std::runtime_error("Requested start " + std::to_string(start) +
                                     " but this map has " + std::to_string(count));
        auto script = wac;
        if (script.empty()) {
            script = bms;
            script.replace_extension(".wac");
            auto host = script.parent_path() / "HostScripts" / script.filename();
            if (fs::exists(host)) {
                if (fs::exists(script))
                    throw std::runtime_error("Two matching WAC files. Select one explicitly.");
                script = host;
            }
            if (!fs::exists(script))
                return map;
        }
        auto data = read(script);
        map.script.assign(data.begin(), data.end());
        return map;
    }
};
} // namespace bhd
