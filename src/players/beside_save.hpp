// beside_save.hpp: what a module above players keeps beside a save, in co-op's own file ("<save>.coop-towns"; the game's save
// format is untouched). Jep, 2026-12-16. The bags' way (bags.hpp): taken as the game builds the save's image, in with the
// save or not at all (kept_file.hpp Together); nothing to keep removes the file. One user: the towns'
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
    std::vector<unsigned char> (*take)(std::uint64_t image) = nullptr;   // as the record is now, for that image (Add); empty: nothing to keep
    bool                       (*give)(std::span<const unsigned char>) = nullptr; // a save was loaded (empty: nothing kept with it) or a new game begun; false: not all of it could be read
    bool                       (*owes)(std::uint64_t image) = nullptr;   // whether something still comes for that image (Add)
};
void Keep(const Part &part); // (the copy's start)
inline constexpr std::size_t kImages = 4; // so many images have a place (two are under way at most, others written and still owed something); one's number modulo this is free for it as it is built
// What was on its way as that image was built is all here now: it goes with the image's bytes, before them (front) or after, and into the
// save's file at once where the save is written already. False: that image is no more (its save written over, another game loaded).
bool Add(std::uint64_t image, std::span<const unsigned char> bytes, bool front);

// bags.cpp's, with the bags:
void Image(const SaveDocument *document);
bool Stage(kept::Together &files, const std::filesystem::path &save, const SaveDocument *document, std::uint64_t counter, kept::Patience &patience);
// The save is made, every file in: what still comes for that image goes into its file (Add). Never of a save that failed: the older one there keeps its own.
void Made(const std::filesystem::path &save, const SaveDocument *document, std::uint64_t counter);
void Loaded(const std::filesystem::path &save, std::uint64_t counter, kept::Patience &patience);
void New(); // a new game

} // namespace coop::beside
