// read_queue.hpp: the game's one queue of background reads (dataread.cpp owned_bg_slots), and one of a player's own that changes places with it. Internal
// to players. Jep, 2026-12-29 (event_slot.cpp's, 12-23, moved here for the second who needs it: a fishing, fisher_slot.cpp).
// Each StartReadBG empties the whole queue, so with one queue for all a start dropped what another player had asked for and not taken yet. The game's read
// code runs unchanged on whichever queue is in.
#pragma once

#include <memory>
#include <vector>

namespace dc2::io {
struct FileReadState;
}

namespace coop::reads {

using Queue = std::vector<std::shared_ptr<dc2::io::FileReadState>>; // (as many as the game's slots once it was in; empty: none asked for)

// The game's slots, handed in at the copy's start and at each later index of its files (CoopSeamReadQueue): the same each time.
void HandedIn(std::shared_ptr<dc2::io::FileReadState> *slots, int count);
// The game's queue and this one change places: no read is copied or dropped.
void Exchange(Queue &its);
// The queue that is in ends, a read under way told so (the game's own InitReadBG), and the one that lay aside in `its` is back.
void EndAndBack(Queue &its);

} // namespace coop::reads
