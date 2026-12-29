// map_numbers.hpp: the maps the game jumped to last, mapjump.cpp's own statics, for an anchor (s8-state-town; DC1's state header
// carries its MapNo and LocalMapNo, netplay_stateset.cpp TakeState). Jep, 2026-12-15. A jump writes the save's prev_map_no from
// them, so a copy that took an anchor and kept its own wrote another save. The other statics there (the house's name, the spot and
// camera outdoors, the song) are written as a house is entered, before anything reads them, and the jump into an area clears them.
#pragma once

namespace coop::state {

struct MapNumbers {
    int main = 0;         // NowMainMapNo (0: no town jumped to since the game began)
    int sub = 0;          // NowSubMapNo
    int interior = 0;     // NowInteriorMapNo
    int old_interior = 0; // OldInteriorMapNo
    friend bool operator==(const MapNumbers &, const MapNumbers &) = default;
};

MapNumbers ReadMapNumbers();
void       WriteMapNumbers(const MapNumbers &numbers);
// The map in slot 1 before the house its players are in, which their way out loads again (old_mapname; -1: none).
int  MapBeforeHouse();
void MapBeforeHouseAs(int map_no);

} // namespace coop::state
