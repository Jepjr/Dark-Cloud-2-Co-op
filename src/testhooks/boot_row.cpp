// boot_row.cpp: the event table a USA copy's --jump event: reads. Jep, 2026-12-13.
#include <cstdint>
#include <limits>
#include <vector>

#include "coop/seam/coop_seam.hpp"

#include "coop/testhooks/game_api.hpp"

// The event table --jump event: resolves its target in (recipe 2130, test_hooks.cpp ReadEventTable), read as the game reads it,
// so a datapack's file serves it: a USA copy's view_pal.txt is in our overlay pack, not in its disc's archive. The port's
// --jump is a developer's switch, so this needs no switch of a row's (discs-lobby, 2026-12-21).
bool CoopSeamEventTable(std::vector<std::uint8_t> *bytes) {
    const auto file = DataReadFind("event/view_pal.txt");
    return file && vfs::Read(*file, *bytes, std::numeric_limits<int>::max()) && !bytes->empty();
}
