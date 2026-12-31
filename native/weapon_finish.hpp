#pragma once
#include "runtime.hpp"
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <string_view>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "../weapons/texture.hpp"

namespace bhd {
// Only for the local first-person model. Bake its converted LOD once and
// replace the unique DDS entries in the model's own texture cache. Shared
// world materials and the retail archives must never receive this bake.
class WeaponFinish {
    sights::lighting::Maps maps;

    static bool known(std::string_view name) {
        struct Entry {
            const char *archive, *asset, *digest;
        };
        static constexpr Entry entries[] = {
#include "../weapons/catalog.inc"
        };
        for (auto &entry : entries)
            if (name == entry.asset)
                return true;
        return false;
    }

  public:
    WeaponFinish(const std::string &file, const Bytes &converted, bool enabled = false) {
        if (!enabled || file.find("_1st.3di") == std::string::npos || !known(file) ||
            converted.size() < 236 || std::memcmp(converted.data(), "GPM\2", 4))
            return;
        try {
            sights::Finish::load();
            sights::lighting::Baker{}.bake(std::string(converted.begin(), converted.end()), maps);
        } catch (const std::wstring &) {
            // Unsupported data or missing optional material resource.
            maps.clear();
        }
    }

    bool ready() const { return !maps.empty(); }

    bool apply(std::string name, Bytes &dds) const {
        if (!ready() || dds.size() < 128 || dds.size() > 512 * 512 * 2)
            return false;
        for (auto &c : name)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        const auto chart = maps.find(name);
        if (chart == maps.end() || !known(name))
            return false;
        try {
            const std::string source(dds.begin(), dds.end());
            // These two atlases have fittings painted at measured pixel
            // positions. A resized replacement would invalidate the bounds.
            unsigned w = sights::u(source, 16), h = sights::u(source, 12);
            if ((name == "bm203.dds" && (w != 512 || h != 512)) ||
                (name == "nc15scpe.dds" && (w != 256 || h != 128)))
                return false;
            auto result = sights::texture(name, source, &chart->second);
            dds.assign(result.begin(), result.end());
            return true;
        } catch (const std::wstring &) {
            return false;
        }
    }
};
} // namespace bhd
