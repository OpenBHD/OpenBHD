#pragma once
#include "runtime.hpp"

namespace bhd {
// MED areas use signed 16.16 world coordinates. Flag 1 marks the
// mission boundary. Only a volume (flag 2) constrains elevation.
inline bool validArea(const Record &a) {
    return a[0] > 0 && a[1] < a[2] && a[3] < a[4] &&
           (a[7] == 0 || a[7] == 1 || (a[7] == 2 && a[5] < a[6]));
}
template <class Position> bool contains(const Record &a, const Position &p) {
    const double x = p.x * 65536, y = p.y * 65536, z = p.z * 65536;
    return validArea(a) && a[1] <= x && x <= a[2] && a[3] <= y && y <= a[4] &&
           (a[7] != 2 || (a[5] <= z && z <= a[6]));
}
} // namespace bhd
