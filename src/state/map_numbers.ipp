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

int coop::state::MapBeforeHouse() {
    return old_mapname[0] != 0 ? SearchMapNo(old_mapname) : -1;
}

void coop::state::MapBeforeHouseAs(int map_no) {
    char *const name = map_no >= 0 ? GetMapName(map_no, nullptr) : nullptr;
    old_mapname[0] = 0;
    if (name != nullptr) {
        dc2::text::Copy(old_mapname, dc2::text::View(name));
    }
}
