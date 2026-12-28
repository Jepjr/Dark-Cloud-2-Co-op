// seat_saves.hpp: whose saves a seat past the first on this PC keeps, a split screen's pane or a Multiwindow player's own window (s10-own-save-rows; DC1's DCO-292, the owner's rule 2 of 11-20:
// NetplayOwnSlotsRoot). Jep, 2026-12-22. Its saves are its lobby profile's, in one place for every seat past the first:
// "local-p2/profiles/<profile>/saves" beside the first seat's save folder, whichever seat that person takes. Before a lobby names one, at the
// title after a restart too, the profile is the seat's last (DC1 OwnName: the kept profile of the copy's own id, the seat's), kept as one
// line in the seat's own folder (coop_seat.txt). With no profile known, and in the first seat, the saves
// folder is the copy's own as the game has it. A name too long for Windows' longest path has a short folder of its own; where the
// profile's folder cannot be made or used a save there fails, as the game says it, and never goes to a folder others save in.
#pragma once

#include <string>

namespace coop::lobby {

// This copy's start (link RecordsStart), before its first look at a save: a seat past the first takes its last profile.
void SeatSavesStart();
// The lobby's Start named this copy's seat (link NameRoomProfiles, before the session's link opens, so before the session's first read or
// write of a save): the profile's folder name ("": none, the seat's last stays). Its saves folder is made whole, and kept to the next Start,
// past the session's end too. In the first seat it does nothing.
void SeatSavesAre(const std::string &profile_folder);

} // namespace coop::lobby
