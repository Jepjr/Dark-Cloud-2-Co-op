// trade_gear.hpp: the gear of a hero given across places, settled with its old player's bag (s9-trade-gear). Jep, 2026-12-26.
// From the asked player's yes until the asker's group hears it, the asker plays on with the hero (its ask taken back) and may move gear between
// its bag and the hero. The hero comes as the asked one's group knew it; the bag is the asker's. The game shares one bag between its heroes, so
// it is settled in the one frame the yes and the hero's numbers go in, on every copy of the asker's group alike, and in no other group: what
// the bag is after that is told as any change of it.
#pragma once

namespace coop::gear {

void NoteAsks(); // each frame: a player whose ask across places waits for its answer has its bag as it is noted, once an ask (trade.hpp KeepBag)
void Hold();     // a yes was put in (trade.hpp Settling): what its hero wears, before the numbers it comes with
void Settle();   // ... and those are in
void Reset();

} // namespace coop::gear
