// ship_battle.hpp: the ship battle's two decks (map d03b02), fought at the same time: Max's player guards Lin on hers while the others fight
// Gaspard on his, each as their own hero (Jep, 12-26: "let them fight their own fights"). Jep, 2026-12-26.
// The plain game has one player: event 510 makes them the other hero and puts them on the other deck, 2,298 units away, and the deck they left
// sleeps (luau/map/d/d03/b02/d03b02.luau:4508). With several here 510 does not run. A special case for one map, in this one place: no other
// script keeps two heroes in two spots, and nobody can walk from one to the other. debug\notes\ship-battle.md, "Apart". DC1: DCO-777, DCO-428.
#pragma once

#include "coop/core/player_types.hpp"

namespace coop::ship_battle {

// One step of the world, after scene_place's (passes.cpp): whoever is on the wrong deck is put on theirs, and Lin's flames are lit.
// Max's player belongs at Lin's while another player stands; everyone else at Gaspard's. With one left standing all belong at Gaspard's, who lies
// down too: so they can be revived, and the fight can be won by whoever is left (downs.cpp says who lies down; this only says where).
void Step();
// Whether event 510 leaves the hero of the player it runs for as it is: nobody becomes a second Max or Monica.
bool KeepsHero();
// Whether the hero changes its script shut are open here: it shuts out the hero the plain game's one player is not, and here somebody is that one
// (their Ridepod, their badge, and the way back from a broken one).
bool Opens();
// Whether a monster acts by its rank among those near the player it goes after (monster_near.cpp), so each deck has the game's five nearest of its
// own. This map only: on every floor it would wake more monsters than the game does.
bool RanksByDeck();

// The record registry's line (start.cpp), and the module's start.
void ResetAstray(PlayerNo player);
void Start();

} // namespace coop::ship_battle
