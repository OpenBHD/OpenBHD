#pragma once
#include "runtime.hpp"
#include <cmath>

namespace bhd {
struct Actor {
    size_t object;
    int ssn, team, carrier;
    std::string tag, model;
};

// The mission editor displays a PCX for each People item. Use the matching
// GPP only when its stem exists in the retail archives.
inline std::string actorModel(int type) {
    static constexpr struct {
        int type;
        const char *stem;
    } models[] = {
        {1550, "croc"},     {1654, "paksldr2"}, {1655, "etier1a"},  {1656, "aidid"},
        {1658, "csomal01"}, {1659, "csomal02"}, {1660, "csomalf1"}, {1661, "csomalf2"},
        {1667, "ranger01"}, {1696, "esomal01"}, {1697, "esomal02"}, {1698, "esomal03"},
        {1699, "esomal04"}, {1700, "esomal05"}, {1701, "esomal06"}, {1702, "esomal07"},
        {1703, "esomal08"}, {1704, "esomal09"}, {1706, "esomalp2"}, {1707, "esomalp3"},
        {1708, "esomalp4"}, {1709, "informnt"}, {1711, "csomal01"}, {1712, "csomal02"},
        {1716, "esomal09"}, {1744, "delta02"},  {1745, "delta03"},  {1747, "delta04"},
        {1752, "tenthmt2"}, {1753, "delta02"},  {1754, "ranger02"}, {1755, "esomal04"},
        {1756, "esomal05"}, {1757, "esomal06"}, {1758, "etier1a"},  {1759, "etier1b"},
        {1761, "csomalf3"}, {1762, "csomalf4"}, {1763, "delta2a"},  {1764, "delta3a"},
        {1765, "csomal05"}, {1766, "csomal06"}, {1767, "csomalt1"}, {1768, "csomalt2"},
        {1769, "esomal05"}, {1770, "esomal06"}, {1772, "tenthmt3"}, {1773, "etier1a"},
        {1774, "etier1b"},  {1778, "esomal03"}, {1785, "etier1d"},  {1789, "etier1e"},
        {1790, "etier1f"},  {3800, "paksldr3"}, {4511, "etier1c"},  {4514, "tenthmtn"},
        {4516, "c4srgt"},   {4517, "c4recrut"}, {4518, "c4mechnc"}, {4519, "c4ground"},
        {4520, "medic01"},  {4521, "c4mechnb"}, {4523, "csomal03"}, {4524, "csomal04"},
        {5304, "etier1b"},  {5307, "ranger01"}, {6186, "chosf1"},   {6199, "chosm1"},
        {6200, "cdlt01"},   {6201, "cdlt02"},   {6202, "cdlt03"},   {6203, "irwrk1"},
        {6204, "irwrk2"},   {6212, "cdrug"},    {6217, "cdlt04"},   {6218, "cdlt05"},
        {6232, "idlth"},    {6237, "smgl1"},    {6238, "smgl2"},    {6239, "smgl3"},
        {6240, "smgl4"},    {6241, "guer1"},    {6242, "guer2"},    {6243, "guer3"},
        {6246, "guer4"},    {6247, "bgrd1"},    {6248, "bgrd2"},    {6249, "bgrd3"},
        {6258, "icivw"},    {6261, "irst1"},    {6262, "irst2"},    {6266, "irldr"},
        {6267, "irrr1"},    {6268, "irrr2"},    {6269, "irrr3"},    {6270, "irst3"},
        {6271, "irrr4"},    {6277, "sas1"},     {6278, "sas2"},     {6279, "irac"},
        {6281, "irff"},     {6305, "irst3"},    {6310, "opsplt"},   {6353, "irac02"},
        {6354, "irac03"},   {6356, "guer5"},    {6357, "chosm1"},   {6368, "cplt"},
    };
    for (auto &model : models)
        if (model.type == type)
            return model.stem;
    return {};
}

inline bool ropeAircraft(int type) {
    return type == 1243 || type == 1289; // fblkhawf.3di
}

// MED Single AI action 31 names both the soldier and the aircraft.
// It can be issued long after spawn (TS09). Only bind a unique actor
// who already occupies that aircraft's cabin in the authored layout.
inline int ropeCarrier(const Mission &m, const Object &actor) {
    if (actor.id <= 0 || actor.type == 1550 || actorModel(actor.type).empty())
        return -1;
    int target = -1;
    for (const auto &e : m.events)
        for (const auto &a : e.actions)
            if (a[0] == 0 && a[1] == 21 && a[2] == 31 && a[3] == actor.id && a[4] > 0 &&
                a[5] == -1 && a[6] == -1 && a[7] == 0) {
                if (target > 0 && target != a[4])
                    return -1;
                target = a[4];
            }
    if (target < 0 || target == actor.id)
        return -1;
    const Object *aircraft = nullptr;
    bool found = false;
    for (size_t i = 0; i < m.objects.size(); ++i) {
        const auto &o = m.objects[i];
        if (o.id == actor.id) {
            if (found || i < m.actorStart || o.type != actor.type || o.x != actor.x ||
                o.y != actor.y || o.z != actor.z)
                return -1;
            found = true;
        }
        if (o.id == target) {
            if (aircraft || i >= m.actorStart || !ropeAircraft(o.type))
                return -1;
            aircraft = &o;
        }
    }
    // The retail offsets range from 0.19 to 2.04 m horizontally and
    // 2.44 to 2.68 m below the Black Hawk's origin.
    if (found && aircraft && std::hypot(actor.x - aircraft->x, actor.y - aircraft->y) < 3. &&
        std::abs(actor.z - aircraft->z + 2.5) < .25)
        return target;
    return -1;
}

// The BMS does not contain a general passenger pointer. These are authored
// placements on helicopter cabin floors, skid seats and boats at mission
// start. Match the two SSNs and the original relative transform, not nearby
// troops. BH03's WAC also checks these three passengers via ssnridessn.
inline int initialCarrier(const Mission &m, const Object &actor) {
    if (actor.type == 6357 && m.profile != SimulationProfile::Current)
        return -1;
    static constexpr struct {
        const char *mission;
        int vehicle, vehicleType, ssn, type;
        int dx, dy, dz; // BMS offset in centimetres
    } placements[] = {
        {"BH01", 245, 1272, 2491, 1752, 32, 198, -242},
        {"BH01", 245, 1272, 4558, 1752, -32, 194, -242},
        {"BH02", 746, 1256, 747, 1752, 623, 378, 289},
        {"BH02", 746, 1256, 775, 4514, 745, 254, 295},
        {"BH02", 746, 1256, 748, 1659, 342, 162, 120},
        {"BH02", 678, 1256, 1169, 1752, -144, 151, 142},
        {"BH02", 886, 1269, 792, 4514, 240, -38, -150},
        {"BH03", 87, 1272, 71, 4514, -47, 104, -170},
        {"BH03", 87, 1272, 75, 1752, 91, 79, -168},
        {"BH03", 87, 1272, 76, 1772, 3, 48, -170},
        {"BH03", 86, 1269, 3600, 1772, -249, 206, -243},
        {"BH03", 86, 1269, 3601, 1752, -157, 292, -243},
        {"BH03", 160, 1256, 94, 1696, -135, 63, 158},
        {"BH03", 160, 1256, 139, 1702, 173, 322, 109},
        {"BH03", 160, 1256, 108, 1756, -257, -178, 205},
        {"BH08", 1271, 1269, 1272, 1667, -211, 133, -253},
        {"BH08", 1271, 1269, 1273, 1667, -242, -69, -251},
        {"BH10", 50, 1269, 1, 1744, 206, 101, -191},
        {"BH10", 50, 1269, 2, 1745, 63, 201, -193},
        {"BH10", 50, 1269, 3, 1747, 180, 215, -190},
        {"BH10", 3051, 1269, 3060, 1744, 111, 178, -260},
        {"BH10", 3051, 1269, 3061, 1747, 24, 254, -258},
        {"BH10", 3051, 1269, 3062, 1744, -32, 217, -242},
        {"BH10", 3051, 1269, 3063, 1747, 17, -28, -246},
        {"BH10", 3490, 1269, 3491, 1744, 69, 167, -191},
        {"BH10", 3490, 1269, 3492, 1745, -53, 162, -193},
        {"BH10", 3490, 1269, 3493, 1745, 20, 284, -190},
        {"BH10", 3490, 1269, 3495, 1745, -23, 42, -190},
        {"BH11", 157, 1236, 56, 1744, -98, 93, -150},
        {"BH11", 157, 1236, 58, 1745, 125, -55, -150},
        {"BH11", 157, 1236, 61, 1747, 50, -156, -150},
        {"BH13", 761, 1236, 788, 1745, 45, 126, -86},
        {"BH13", 761, 1236, 789, 1744, -112, -92, -86},
        {"BH13", 761, 1236, 790, 1744, -15, -116, -86},
        {"BH13", 2337, 1236, 2334, 1744, -3, -117, -96},
        {"BH13", 2337, 1236, 2335, 1753, -83, 147, -87},
        {"BH13", 2337, 1236, 2336, 1745, 32, 130, -96},
        {"BH13", 2337, 1236, 2344, 1745, -120, -99, -85},
        {"BH14", 91, 1256, 140, 1712, 385, 1, 219},
        {"BH15", 82, 1236, 59, 1744, 4, 136, -98},
        {"BH15", 82, 1236, 66, 1745, -91, -122, -98},
        {"BH15", 82, 1236, 70, 1747, 33, -104, -99},
        {"BH15", 79, 1236, 60, 1745, -128, 110, -96},
        {"BH15", 79, 1236, 62, 1745, 29, -115, -96},
        {"BH15", 79, 1236, 67, 1747, -96, -134, -97},
        {"BH15", 79, 1236, 73, 1753, 0, 125, -96},
        {"BH15", 200, 1256, 90, 1659, -152, 243, 253},
        {"BH15", 201, 1256, 161, 1711, 3, 309, 220},
        {"BH20", 2874, 1288, 2875, 1709, 179, -18, 107},
        {"TS01", 67, 6252, 38, 6357, -3, 417, 139},
        {"TS01", 69, 1287, 32, 6200, -77, 159, -236},
        {"TS01", 69, 1287, 33, 6218, -64, -24, -251},
        {"TS01", 69, 1287, 34, 6217, 71, 158, -246},
        {"TS02", 1310, 1272, 1304, 1754, 85, 48, -213},
        {"TS02", 1310, 1272, 1305, 1754, -91, -25, -230},
        {"TS02", 1310, 1272, 1306, 1667, 78, -52, -233},
        {"TS02", 1912, 1272, 1913, 1754, -14, 21, -245},
        {"TS02", 1912, 1272, 1914, 1667, -115, 15, -203},
        {"TS02", 1912, 1272, 1915, 1667, -36, -65, -204},
        {"TS03", 258, 6214, 248, 6218, 112, -211, 0},
        {"TS03", 258, 6214, 255, 6217, 201, -126, -7},
        {"TS03", 258, 6214, 265, 6200, 112, -20, 1},
        {"TS03", 258, 6214, 266, 6202, 21, -107, 6},
        {"TS03", 1341, 6284, 1594, 6200, -70, 86, 285},
        {"TS03", 1341, 6284, 1595, 6200, 61, 86, 308},
        {"TS04", 58, 1272, 1033, 6217, 163, -24, -46},
        {"TS04", 58, 1272, 1034, 6218, 86, -138, -46},
        {"TS04", 1126, 1272, 1453, 6202, 70, -4, -200},
        {"TS04", 1126, 1272, 1454, 6217, -103, -3, -200},
        {"TS04", 1449, 1272, 1559, 6217, -73, -99, -84},
        {"TS04", 1449, 1272, 1560, 6217, -149, -23, -151},
        {"TS05", 2, 6284, 4, 6200, -47, 167, 187},
        {"TS05", 2, 6284, 5, 6201, 69, 72, 187},
        {"TS05", 2, 6284, 6, 6202, -168, 27, 187},
        {"TS05", 1381, 6284, 1378, 6200, -136, 108, 187},
        {"TS05", 1381, 6284, 1379, 6202, -151, -77, 187},
        {"TS05", 1381, 6284, 1380, 6201, 13, 99, 187},
        {"TS05", 1381, 6284, 1382, 6201, 14, -92, 187},
        {"TS05", 1381, 6284, 1383, 6201, 201, -102, 187},
        {"TS05", 1428, 6214, 1437, 6217, 7, 290, 100},
        {"TS05", 1429, 6214, 1438, 6217, 12, 297, 100},
        {"TS06", 1700, 6284, 264, 6277, -105, -17, 243},
        {"TS06", 1700, 6284, 265, 6278, -28, 169, 243},
        {"TS06", 1700, 6284, 267, 6278, -155, 35, 241},
        {"TS06", 1700, 6284, 2253, 6310, 81, -201, 143},
        {"TS06", 778, 1269, 779, 1667, 12, -239, -239},
        {"TS06", 778, 1269, 780, 1754, -107, -212, -243},
        {"TS06", 781, 1269, 782, 1667, 12, -239, -239},
        {"TS06", 781, 1269, 783, 1754, -107, -212, -243},
        {"TS08", 2438, 6214, 2455, 1763, 100, 0, 1902},
        {"TS08", 2437, 6214, 2453, 1763, -200, 0, 1902},
        {"TS08", 2437, 6214, 2652, 1764, 155, 2, 1905},
        {"TS08", 2437, 6214, 2454, 1764, 318, 0, 1905},
        {"TS08", 2436, 6214, 2439, 1763, -245, 3, 1902},
        {"TS09", 60, 1272, 2, 1744, 290, 47, -255},
        {"TS09", 60, 1272, 3, 1745, -106, -76, -254},
        {"TS09", 60, 1272, 4, 1747, -110, 76, -255},
        {"TS09", 59, 1269, 65, 1745, 256, -48, -249},
        {"TS09", 59, 1269, 66, 1745, 279, 54, -249},
        {"TS10", 1484, 1272, 1486, 6281, 118, 53, -242},
        {"TS10", 1484, 1272, 1487, 6281, 118, -46, -243},
        {"TS11", 263, 1272, 98, 1752, -111, -166, -235},
        {"TS11", 263, 1272, 100, 1772, 86, -33, -245},
        {"TS11", 263, 1272, 102, 4514, 16, 91, -248},
        {"TS11", 264, 1272, 103, 4514, -263, -67, -160},
        {"TS11", 267, 1287, 101, 4514, 75, -276, -250},
        {"TS11", 268, 1287, 99, 1772, 244, -52, -249},
    };
    for (auto &p : placements) {
        if (actor.id != p.ssn || actor.type != p.type || m.code != p.mission)
            continue;
        for (size_t j = 0; j < m.actorStart; ++j) {
            auto &v = m.objects[j];
            if (v.id == p.vehicle && v.type == p.vehicleType &&
                std::abs(100 * (actor.x - v.x) - p.dx) <= .5 &&
                std::abs(100 * (actor.y - v.y) - p.dy) <= .5 &&
                std::abs(100 * (actor.z - v.z) - p.dz) <= .5)
                return p.vehicle;
        }
    }
    return ropeCarrier(m, actor);
}

inline std::vector<Actor> actors(const Mission &m) {
    std::vector<Actor> result;
    for (size_t i = m.actorStart; i < m.objects.size(); ++i) {
        auto &o = m.objects[i];
        result.push_back({i, o.id, o.team, initialCarrier(m, o), o.model, actorModel(o.type)});
    }
    return result;
}
} // namespace bhd
