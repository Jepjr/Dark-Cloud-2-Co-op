// beside_save.hpp: what a module above players keeps beside a save, in co-op's own file ("<save>.coop-towns"; the game's save
// format is untouched). Jep, 2026-12-16. The bags' way (bags.hpp): taken as the game builds the save's image, written once the
// game's own write of that image is in place, through the game's own writer; nothing to keep removes the file. One user: the towns'
// buildings put down apart whose spot no one has asked yet (sync-items town.cpp). Read only with the save it was
// stamped with; another save's is not given, and is put aside before a save goes there (kept_file.hpp).
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "coop/players/game_api.hpp"
#include "coop/players/kept_file.hpp"

namespace coop::beside {

struct Part {
    std::vector<unsigned char> (*take)() = nullptr;                      // as the record is now; empty: nothing to keep
    bool                       (*give)(std::span<const unsigned char>) = nullptr; // a save was loaded (empty: nothing kept with it) or a new game begun; false: not all of it could be read
};
void Keep(const Part &part); // (the copy's start)

// bags.cpp's, with the bags:
void Image(const SaveDocument *document);
void Written(const std::filesystem::path &save, const SaveDocument *document, bool written, std::uint64_t counter, kept::Patience &patience);
void Loaded(const std::filesystem::path &save, std::uint64_t counter, kept::Patience &patience);
void New(); // a new game

} // namespace coop::beside
