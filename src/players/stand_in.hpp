// stand_in.hpp: a body never drawn that stands in a player's scene slot while the game's own routines run on "the player" (fish_body.cpp: Max's town
// body for a hero with no fishing clips; chase.cpp: the hero's own floor body, which has the chase's clips). Jep, 2026-12-27.
#pragma once

#include <memory>
#include <string>

#include "coop/players/game_api.hpp"
#include "coop/players/roster.hpp"

namespace coop {

// A frame another body's pose is written into: what it held before, and what was written: a frame its own clip does not move is put back.
struct KeptFrame {
    bool          on = false;
    int           use_srt = 0;
    sceVu0FMATRIX was{};
    sceVu0FMATRIX wrote{};
};
void WriteFrame(mgCFrame *frame, const sceVu0FMATRIX local, KeptFrame &kept);
void PutFrameBack(mgCFrame *frame, KeptFrame &kept);

// Where one stands and how it moves, to the other.
void SamePlace(CCharacter2 &from, CCharacter2 &to);
// The slot's entry and the stand-in's, the one for the other; what is the slot's (its status, type, name, texture blocks) stays the slot's.
void ExchangeSlot(CSceneCharacter &slot, CSceneCharacter &seat);

// The model with its own arena and texture table, nothing of the place's; over whatever they held.
struct StandIn {
    mgCMemory                     memory;
    mgCTextureManager             pictures;
    std::shared_ptr<CActionChara> body;
    CSceneCharacter               seat; // the slot's entry while the stand-in stands in it
    std::string                   file;
};
bool        LoadStandIn(StandIn &in, const std::string &file); // (its arena made at the first)
bool        SeatStandIn(StandIn &in);                          // its own entry, to be exchanged with the slot's
std::string HeroModelFile(HeroId hero, bool town);

} // namespace coop
