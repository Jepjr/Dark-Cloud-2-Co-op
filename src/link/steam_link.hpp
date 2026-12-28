// steam_link.hpp: a copy's Steam friends, between its screens (lobby steam.hpp) and transport's door to them (steam_door.hpp).
// Jep, 2026-12-26 (s7-steam-join). Once a frame, before the ask and the host's Endpoint (link_seams.ipp): what the player wants goes
// to the door, what came of it to the lobby, and the codes friends sent this host to the punch (outside_door.hpp DoorSteamCodes).
#pragma once

#include "coop/transport/steam_door.hpp"

namespace coop::link {

void SteamLinkFrame();
// A test's helper in place of Steam's, before the first frame (testhooks steam_row.cpp); its tag stays this build's.
void SetSteamDoorChoice(const transport::SteamDoorOptions &options);

} // namespace coop::link
