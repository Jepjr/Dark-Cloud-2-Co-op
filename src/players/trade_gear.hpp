// trade_gear.hpp: the gear of a hero given across places, settled with its old player's bag (s9-trade-gear). Jep, 2026-12-26.
// The asked player's group has made the trade when the asker's hears the yes, and nothing can make the two one step: each plays on while the word
// is on its way. So the gear stands still instead: from the ask until its answer is heard, also once the ask is taken back, what the hero wears
// stays on it (trade.hpp GearStays), and there is nothing to put right. One case is left: the asked is named gone with no answer (its link
// dropped), the asker is free to move gear, and the yes is heard as the asked comes back. The hero went as it was at the ask, so what the asker
// moved is seen against that (not against the hero as told, whose new player has moved gear of its own by then), and its bag is put right in the
// one frame the yes goes in, on every copy of the asker's group alike and in no other: what the bag is after that is told as any change of it.
#pragma once

namespace coop::gear {

void NoteAsks(); // each frame: a player whose ask across places waits for its answer has its bag and what its hero wears noted, once an ask (trade.hpp KeepBag)
void Hold();     // a yes was put in (trade.hpp Settling): what its hero wears, before the numbers it comes with
void Settle();   // ... and those are in
void Reset();

} // namespace coop::gear
