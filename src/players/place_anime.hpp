// place_anime.hpp: whose each going placing animation is (the game's PlaceAnime, editeff.cpp). Jep, 2026-12-28.
// While a part put down still settles, the game shows no part in hand, and a start, an end, an undo or a menu of the editor ends what
// goes. It has one list of them for its one editor; with a builder each, both are about that builder's own (DC1 gave each builder its own
// editor, coop_georama_own.cpp SaveEditor; it had no such wait). The list stays the town's: every copy shows every part settle.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"

namespace coop {

inline constexpr int kPlaceAnimes = 3; // (the game's EDIT_PLACE_ANIME_MAX: georama_own.cpp checks it)

// The player whose editor is in, for as long as this lives (a BuilderPass; a draw of another builder's hand).
class EditorIn {
public:
    explicit EditorIn(std::optional<PlayerNo> player);
    ~EditorIn();
    EditorIn(const EditorIn &) = delete;
    EditorIn &operator=(const EditorIn &) = delete;

private:
    std::optional<PlayerNo> was_;
};

// The record registry's line (start.cpp): a player who leaves has none going of its own.
void ResetPlaceAnimes(PlayerNo player);

} // namespace coop
