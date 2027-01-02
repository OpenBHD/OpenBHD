#include "runtime.hpp"
#include "archive_batch.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <unordered_map>

static_assert(sizeof(void *) == 8, "Requires a 64-bit target");
namespace bhd {
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
uint16_t word(const Bytes &d, size_t p) { return d.at(p) | (d.at(p + 1) << 8); }
uint32_t u32(const Bytes &d, size_t p) { return word(d, p) | (uint32_t(word(d, p + 2)) << 16); }
std::string field(const Bytes &d, size_t p, size_t n) {
    std::string s;
    while (n-- && d.at(p))
        s += char(d.at(p++));
    return s;
}
std::string lower(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return s;
}
Bytes read(std::ifstream &in, size_t offset, size_t length) {
    require(length <= 128 * 1024 * 1024, "Oversize PFF member");
    Bytes b(length);
    in.seekg(offset);
    if (length)
        in.read(reinterpret_cast<char *>(b.data()), length);
    require(bool(in), "Short PFF read");
    return b;
}
struct Entry {
    std::string name;
    size_t offset, length;
};
std::vector<Entry> indexPff(std::ifstream &in) {
    require(bool(in), "Could not open game archive");
    auto h = read(in, 0, 20);
    size_t count = u32(h, 8), offset = u32(h, 16);
    in.seekg(0, std::ios::end);
    require(u32(h, 0) == 20 && field(h, 4, 4) == "PFF3" && u32(h, 12) == 36 && offset >= 20 &&
                count <= 262144 && in.tellg() >= std::streamoff(offset + 36 * count),
            "Invalid PFF3 directory");
    auto rows = read(in, offset, count * 36);
    std::vector<Entry> entries;
    for (size_t p = 0; p < rows.size(); p += 36) {
        if (u32(rows, p))
            continue;
        size_t start = u32(rows, p + 4), length = u32(rows, p + 8);
        require(start + length <= offset, "Invalid PFF entry");
        entries.push_back({lower(field(rows, p + 16, 16)), start, length});
    }
    return entries;
}
bool digits(const std::string &s) {
    return s.size() == 2 && s.find_first_not_of("0123456789") == std::string::npos;
}
} // namespace
struct ArchiveDirectory {
    fs::file_time_type modified;
    uintmax_t length;
    std::unordered_map<std::string, Entry> names;
};
static std::shared_ptr<const ArchiveDirectory> directoryFor(const fs::path &path) {
    static thread_local std::unordered_map<fs::path, std::shared_ptr<const ArchiveDirectory>> cache;
    auto modified = fs::last_write_time(path);
    auto length = fs::file_size(path);
    auto &cached = cache[path];
    if (!cached || cached->modified != modified || cached->length != length) {
        std::ifstream in(path, std::ios::binary);
        auto entries = indexPff(in);
        auto dir = std::make_shared<ArchiveDirectory>();
        dir->modified = modified;
        dir->length = length;
        dir->names.reserve(entries.size());
        for (const auto &e : entries)
            dir->names.emplace(e.name, e);
        cached = std::move(dir);
    }
    return cached;
}
ArchiveBatch::ArchiveBatch(const fs::path &root) {
    size_t slot = 0;
    for (auto name : {"EXP1.PFF", "localres.pff", "resource.pff"}) {
        auto &source = sources[slot++];
        auto path = root / name;
        source.stream.open(path, std::ios::binary);
        if (!source.stream) continue;
        try {
            source.directory = directoryFor(path);
        } catch (const std::runtime_error &) {
            source.stream.close();
        }
    }
}
Bytes ArchiveBatch::asset(const std::string &name) {
    auto key = lower(name);
    for (auto &source : sources) {
        if (!source.directory) continue;
        auto it = source.directory->names.find(key);
        if (it == source.directory->names.end()) continue;
        try {
            return read(source.stream, it->second.offset, it->second.length);
        } catch (const std::runtime_error &) {
            source.stream.clear();
        }
    }
    return {};
}
Bytes member(const fs::path &path, const std::string &name) {
    auto key = lower(name);
    auto directory = directoryFor(path);
    auto entry = directory->names.find(key);
    if (entry != directory->names.end()) {
        std::ifstream in(path, std::ios::binary);
        return read(in, entry->second.offset, entry->second.length);
    }
    throw std::runtime_error("Missing archive member " + key);
}
std::vector<std::string> catalog(const fs::path &root) {
    std::vector<std::string> codes;
    for (bool ts : {false, true}) {
        auto path = root / (ts ? "EXP1.PFF" : "localres.pff");
        if (ts && !fs::exists(path))
            continue;
        std::ifstream in(path, std::ios::binary);
        for (auto &e : indexPff(in)) {
            const auto &s = e.name;
            if (s.size() == 12 && s.substr(0, 6) == (ts ? "tsbhd_" : "spbhd_") &&
                digits(s.substr(6, 2)) && s.substr(8) == ".bms")
                codes.push_back((ts ? "TS" : "BH") + s.substr(6, 2));
        }
    }
    std::sort(codes.begin(), codes.end());
    require(!codes.empty(), "No BHD missions found");
    return codes;
}
Mission parse(const Bytes &d, const std::string &code, MapMode mode) {
    require(d.size() >= 616 && field(d, 0, 4) == "BMS\x11", "Expected BMS v17");
    std::array<int, 4> starts{};
    size_t countStarts = 0;
    if (mode == MapMode::Coop)
        require(d[139] == 1, "Expected cooperative BMS");
    Mission m;
    m.code = code;
    m.title = field(d, 4, 32);
    m.batchedStartup = true;
    m.saveLimit = std::min(9, int(d[555]));
    m.terrain = field(d, 68, 16);
    // BMS v17. Toggling this bit alone moves the compass north marker
    // half a turn without rotating vehicles, terrain or the player's view.
    m.reverseNorth = (d[136] & 0x20) != 0;
    uint32_t bits = u32(d, 572);
    float zoom;
    static_assert(sizeof(zoom) == sizeof(bits));
    std::memcpy(&zoom, &bits, sizeof(zoom));
    if (zoom >= 0 && zoom < 1)
        m.mapZoom = zoom;
    m.waterLevel = int32_t(u32(d, 152));
    // MED fog_level. Changing only this word in Besieged changes
    // both the visible streets and the distance to the cloud layer.
    m.fogDistance = word(d, 158);
    m.environment = lower(field(d, 220, 16));
    m.tileAtlas = lower(field(d, 280, 16));
    const size_t loadoutEnd = 616 + word(d, 578);
    size_t first = loadoutEnd + word(d, 582), end = first;
    for (size_t p = 164; p < 180; p += 4)
        end += size_t(u32(d, p)) * 176;
    require(end <= d.size(), "Truncated object list");
    m.objects.reserve((end - first) / 176);
    m.actorStart = (end - first) / 176 - u32(d, 176);
    // Only the first NUL-separated list is issued at spawn. The second
    // lists selectable equipment, including satchels on maps such as BH11.
    bool charge = false, detonator = false;
    for (size_t p = 616; p < loadoutEnd && d[p];) {
        auto item = field(d, p, loadoutEnd - p);
        if (p == 616)
            m.primary = item;
        p += item.size();
        if (p == loadoutEnd)
            break;
        charge |= item == "WPN_SATCHEL_CHARGE";
        detonator |= item == "WPN_SATCHEL_DETONATOR";
        ++p;
    }
    m.satchels = charge && detonator;
    for (size_t p = first; p < end; p += 176) {
        auto coord = [&](size_t off) { return int32_t(u32(d, p + off)) / 65536.0; };
        Object o{word(d, p),          word(d, p + 8), coord(16),
                 coord(20),           coord(24),      double(int16_t(word(d, p + 52))),
                 field(d, p + 109, 8)};
        if (o.type == 6001)
            o.stance = d[p + 67];
        else
            o.team = d[p + 67];
        o.attributes = u32(d, p + 12);
        o.fov = word(d, p + 56);
        o.alert = d[p + 66];
        o.removeIfMore = d[p + 68];
        o.removeIfLess = d[p + 69];
        o.attackDistance = word(d, p + 156);
        o.advancement = int16_t(word(d, p + 152));
        o.waypointName = int32_t(u32(d, p + 88));
        o.waypointDistance = word(d, p + 28);
        o.group = d[p + 72];
        o.route = d[p + 73];
        o.waypoint = d[p + 74];
        if (o.type == 6088)
            o.effectName = field(d, p + 117, 32);
        if (mode == MapMode::Arena) {
            if (!m.start.type && (o.type == 6002 || o.type == 6003))
                m.start = o;
        } else if (o.type == 6001) {
            require(countStarts < (mode == MapMode::Campaign ? 1 : starts.size()), "Too many player starts");
            for (size_t i = 0; i < countStarts; ++i)
                require(starts[i] != o.id, "Duplicate player start ID");
            if (!countStarts)
                m.start = o;
            starts[countStarts++] = o.id;
        }
        m.objects.push_back(o);
    }
    require(m.start.type, "Missing player start");
    if (mode == MapMode::Coop)
        // TS02 shares the helicopter start to avoid ejecting passengers on departure.
        require(countStarts == (code == "TS02" ? 1 : starts.size()), "Unexpected Campaign Co-op start count");
    // Each MED list stores flags, a count and up to 32 indices relative
    // to the marker partition. Bit 0 is WAYPOINT_NOLOOP. Do not infer a
    // return leg from a missing number, duplicate or incomplete table.
    if (d.size() - end >= 128 * 136) {
        size_t count = u32(d, 172), base = m.actorStart - count;
        // Campaign Co-op inserts three starts without renumbering the
        // lists. Accept an offset only if every referenced marker agrees
        // with its list and the unshifted table fails that same check.
        auto validTable = [&](size_t shift) {
            for (size_t route = 1; route < 125; ++route) {
                size_t row = end + route * 136, n = u32(d, row + 4);
                if (n > 32)
                    return false;
                for (size_t j = 0; j < n; ++j) {
                    size_t index = shift + u32(d, row + 8 + j * 4);
                    if (index >= count || m.objects[base + index].type != 6005 ||
                        m.objects[base + index].route != int(route))
                        return false;
                }
            }
            return true;
        };
        size_t shift = countStarts == 4 && !validTable(0) && validTable(3) ? 3 : 0;
        // The co-op map can have a different marker partition from the
        // campaign archive. Resolve the table before releasing its bytes.
        for (size_t route = 1; route < 125; ++route) {
            size_t row = end + route * 136, n = u32(d, row + 4);
            if (!(u32(d, row) & 2) || !n)
                continue;
            auto &path = m.playerPaths.emplace_back();
            if (n <= 32) {
                for (size_t j = 0; j < n; ++j) {
                    size_t index = shift + u32(d, row + 8 + j * 4);
                    if (index >= count)
                        break;
                    path.push_back(base + index);
                }
            }
            if (path.size() != n || m.objects[path.front()].route != int(route)) {
                m.playerPaths.clear();
                break;
            }
        }
        std::array<size_t, 125> totals{};
        for (const auto &o : m.objects)
            if (o.type == 6005 && o.route > 0 && o.route < 125)
                ++totals[o.route];
        for (int route = 1; route < 125; ++route) {
            size_t row = end + route * 136, n = u32(d, row + 4);
            // TS03 list 57 is explicitly one-way but contains no destinations.
            // A missing directory, orphan markers or stale indices are different.
            if (!n && !totals[route] && u32(d, row) == 1 &&
                std::all_of(d.begin() + row + 8, d.begin() + row + 136,
                            [](uint8_t byte) { return byte == 0; }))
                m.emptyOneWay[route] = true;
            if (n < 2 || n > 32 || n != totals[route])
                continue;
            std::array<Object *, 32> list{};
            // TS03 uses one-way lists with every marker numbered zero.
            // Verify a complete permutation before assigning vehicle positions.
            // Keep the raw numbers for foot orders and waypoint conditions.
            if (n >= 3 && u32(d, row) == 1) {
                size_t k = 0;
                for (; k < n; ++k) {
                    size_t index = shift + u32(d, row + 8 + 4 * k);
                    if (index >= count)
                        break;
                    auto &o = m.objects[base + index];
                    if (o.type != 6005 || o.route != route || o.waypoint != 0 ||
                        std::any_of(list.begin(), list.begin() + k,
                                    [&](const Object *prior) { return prior->id == o.id; }))
                        break;
                    list[k] = &o;
                }
                if (k == n) {
                    for (k = 0; k < n; ++k)
                        list[k]->vehiclePoint = static_cast<int8_t>(k);
                    continue;
                }
            }
            size_t j = 0;
            for (; j < n; ++j) {
                size_t index = shift + u32(d, row + 8 + 4 * j);
                if (index >= count)
                    break;
                auto &o = m.objects[base + index];
                if (o.type != 6005 || o.route != route)
                    break;
                if (j && o.waypoint <= list[j - 1]->waypoint) {
                    // Bandit's Crossing list 67 has two distinct final sevens.
                    // Only a complete, non-looping 0..k,k list resolves their
                    // order. Leave the authored numbers intact for triggers.
                    if (j + 1 != n || n < 3 || u32(d, row) != 1 ||
                        list[0]->waypoint != 0 || o.waypoint != int(j - 1) ||
                        list[j - 1]->waypoint != o.waypoint || &o == list[j - 1] ||
                        o.id == list[j - 1]->id)
                        break;
                    o.repeatedTail = true;
                }
                list[j] = &o;
            }
            if (j != n)
                continue;
            for (j = 1; j < n; ++j)
                if (!list[j]->repeatedTail)
                    list[j - 1]->nextMarker = list[j]->waypoint;
            if (u32(d, row) == 0)
                list[n - 1]->nextMarker = list[0]->waypoint;
        }
    }
    // An area's ID and bounds can also form a plausible event header.
    // The v17 area count at byte 576 locates the actual event index.
    {
        const size_t p = end + 20096 + 32 * word(d, 576);
        require(p + 12 <= d.size(), "Truncated BMS area table");
        size_t n = u32(d, p), nt = u32(d, p + 4), na = u32(d, p + 8);
        size_t base = p + 12 + 24 * n, tail = base + (nt + na) * 32;
        require(n == u32(d, 180) && tail + 4 <= d.size() && d.size() - tail == 4 + 36ull * u32(d, tail),
                "Invalid BMS event index");
        // The trailing BMS location records store min XYZ then max XYZ.
        // Type 6 is a music volume. Keep these separate from event areas,
        // whose IDs can overlap and whose axis order differs.
        for (size_t row = tail + 4; row + 36 <= d.size(); row += 36) {
            if (u32(d, row + 24) != 6 || u32(d, row + 28) > 255)
                continue;
            auto coord = [&](size_t off) { return int32_t(u32(d, row + off)); };
            m.musicZones.push_back({coord(28), coord(0), coord(12), coord(4), coord(16),
                                    coord(8), coord(20), 2});
        }
        for (size_t j = end + 20096; j + 32 <= p; j += 32) {
            Record area{};
            for (size_t k = 0; k < 8; k++)
                area[k] = int32_t(u32(d, j + 4 * k));
            m.areas.push_back(area);
        }
        size_t t = 0, a = 0;
        auto records = [&](std::vector<Record> &out, size_t start, size_t count) {
            out.resize(count);
            for (auto &row : out)
                for (auto &value : row) {
                    value = int32_t(u32(d, start));
                    start += 4;
                }
        };
        for (size_t i = 0; i < n; ++i) {
            size_t r = p + 12 + i * 24, tc = d[r + 21], ac = d[r + 22];
            require(u32(d, r + 4) == t && u32(d, r + 8) == a && t + tc <= nt && a + ac <= na,
                    "Invalid event span");
            Event &ev = m.events.emplace_back();
            ev.flags = u32(d, r);
            ev.interval = u32(d, r + 12);
            ev.delay = u32(d, r + 16);
            records(ev.triggers, base + 32 * t, tc);
            records(ev.actions, base + 32 * (nt + a), ac);
            t += tc;
            a += ac;
        }
        require(t == nt && a == na, "Orphan event records");
    }
    return m;
}
Mission load(const fs::path &root, const std::string &code) {
    bool ts = code.substr(0, 2) == "TS";
    require(code.size() == 4 && (ts || code.substr(0, 2) == "BH") && digits(code.substr(2)),
            "Invalid mission code");
    auto path = root / (ts ? "EXP1.PFF" : "localres.pff");
    auto stem = (ts ? "tsbhd_" : "spbhd_") + code.substr(2);
    auto m = parse(member(path, stem + ".bms"), code);
    auto script = member(path, stem + ".wac");
    m.script.assign(script.begin(), script.end());
    return m;
}
Mission loadCoop(const fs::path &folder, const std::string &code) {
    require(code.size() == 4 && (code.substr(0, 2) == "BH" || code.substr(0, 2) == "TS") &&
                digits(code.substr(2)), "Invalid mission code");
    auto loose = [](const fs::path &path) {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            throw std::runtime_error("Cannot open " + path.filename().string());
        return read(in, 0, fs::file_size(path));
    };
    auto stem = "cc" + lower(code);
    auto m = parse(loose(folder / (stem + ".bms")), code, MapMode::Coop);
    require(m.title.substr(0, 4) == code, "Co-op mission title does not match filename");
    auto script = folder / (stem + ".wac");
    auto host = folder / "HostScripts" / script.filename();
    require(!fs::exists(host) || !fs::exists(script), "Ambiguous co-op script location");
    auto bytes = loose(fs::exists(host) ? host : script);
    m.script.assign(bytes.begin(), bytes.end());
    return m;
}
Player::Player(const Object &o)
    : x(o.x), y(o.y), z(o.z), heading(std::fmod(std::fmod(o.heading, 360.) + 360., 360.)) {}
void Player::setPosture(Posture pose) {
    if (posture == pose)
        return;
    previous = posture;
    posture = pose;
    stanceAge = 0;
}
void Player::step(double dt, double forward, double right, double turn) {
    constexpr double tick = 1.0 / 120;
    remainder += std::clamp(dt, 0.0, 0.25);
    // Radio Aidid, seven seconds toward Alpha on level ground.
    double speed = posture == Posture::Prone ? 1. : posture == Posture::Crouching ? 2.5 : 5.;
    if (forward < 0 && posture != Posture::Prone)
        speed *= .7;
    double distance = speed * tick / std::max(1.0, std::hypot(forward, right));
    while (remainder + 1e-12 >= tick) {
        remainder -= tick;
        stanceAge = std::min(2., stanceAge + tick);
        eyes += std::clamp(height(posture) - eyes, -4.5 * tick, 4.5 * tick);
        heading = std::fmod(heading + turn * 100 * tick + 360, 360);
        double angle = heading * 0.017453292519943295;
        x += distance * (forward * std::sin(angle) + right * std::cos(angle));
        y += distance * (forward * std::cos(angle) - right * std::sin(angle));
    }
}
} // namespace bhd
