// scene_cast.hpp: whether the scene that runs has its heroes in it by itself, so that no other player's body belongs in its picture (taker.hpp
// AsideInScene). Jep, 2026-12-29; DCO2-NEW-coop-beside-the-cast.
// A story scene puts a hero's own motions on "the player" (scene slot 0), whichever of the two that is, and loads the other hero if it shows that one.
// It says so by that load itself, whenever and however it began: in a place's load, before any player is in it (a scene after the Georama
// mode or a map jump), in a script another went on in, or with no save flag of its own.
// Game-free: built into debug\build\selftest\scene-cast-selftest.cpp.
#pragma once

#include <optional>
#include <string_view>

#include "coop/core/player_types.hpp"

namespace coop {

constexpr std::string_view FileStem(std::string_view path) {
    path = path.substr(0, path.find('#'));
    path = path.substr(path.find_last_of('/') + 1);
    return path.substr(0, path.find_last_of('.'));
}

// Whose a motion is by its file's name, as the game's scripts have it (e201_mints, e708_monica): every scene's own that they put on the
// player says it. A hero's model may hold the other's too, where the bones are alike (e201_mints is in both): the scene is no less that one's.
constexpr std::optional<HeroId> NamedFor(std::string_view motion) {
    if (motion.find("mints") != motion.npos) {
        return HeroId(HeroId::Kind::Max);
    }
    return motion.find("monica") != motion.npos ? std::optional<HeroId>(HeroId::Kind::Monica) : std::nullopt;
}

// A story's motions name their hero (event/e700/e732/e732_mints, or e110_mints alone). The rest is anybody's: a gesture, a shot at Spheda, a time gate, and
// what lies in dungeon/, the ways in on a floor (dungeon/chara/mints_01in).
constexpr bool OfStory(std::string_view pack) {
    return !pack.starts_with("dungeon/") && NamedFor(FileStem(pack)).has_value();
}

// Who is the hero of a story scene that shows one: the player who plays it, here; the game's own, put into the body of whom the scene runs as; or the scene
// waits, asked for by a player (a talk, a spot), for whoever plays it elsewhere.
enum class SceneHero : unsigned char { kPlayers, kGames, kWaits };
constexpr SceneHero SceneHeroFor(bool played, bool here, bool can_wait) {
    return played && here ? SceneHero::kPlayers : played && can_wait ? SceneHero::kWaits : SceneHero::kGames;
}

struct SceneCast {
    bool on = false;

    constexpr void Begins() { on = false; }                                      // an event begins (one that goes on in another script does not)
    constexpr void Asked(bool scene) { on = on || scene; }                       // it was asked ahead whose scene it is
    constexpr void Loads(int slot, std::string_view pack) { on = on || (slot == 0 && OfStory(pack)); } // its script puts motions on a character
};

} // namespace coop
