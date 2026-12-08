// map_numbers.ipp: mapjump.cpp's map numbers read and written (map_numbers.hpp), the last line of the port's mapjump.cpp (recipe
// 1600): they are that file's own statics. Jep, 2026-12-15. It decides nothing (anchor.cpp).
#include "coop/state/map_numbers.hpp"

coop::state::MapNumbers coop::state::ReadMapNumbers() {
    return {NowMainMapNo, NowSubMapNo, NowInteriorMapNo, OldInteriorMapNo};
}

void coop::state::WriteMapNumbers(const MapNumbers &numbers) {
    NowMainMapNo = numbers.main;
    NowSubMapNo = numbers.sub;
    NowInteriorMapNo = numbers.interior;
    OldInteriorMapNo = numbers.old_interior;
}
