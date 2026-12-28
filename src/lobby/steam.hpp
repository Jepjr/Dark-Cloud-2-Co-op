// steam.hpp: this copy's Steam, as its screens read and set it (s7-steam-join; DC1 coop_lobby_messages.ipp SteamSelect, SteamGate,
// title_mpmenu.cpp FriendsLook). Jep, 2026-12-26. Each copy's own (LOCAL). The host's Connection panel turns its Steam on (kept
// from the lobby into play, a new lobby starts with it off: DC1 steam_wanted); the title's Join > Steam lists the friends hosting
// and picks one, and an invite accepted in Steam's overlay while it is open is a pick of its own. The friend's lobby gives the
// host's code, and the join goes on as any join by a code (join.hpp JoinSteam, JoinSteamCode). Link hands all of it to
// transport's door and back once a frame (steam_link.cpp), so lobby and view never reach Steam.
#pragma once

#include <cstdint>
#include <string>

#include "coop/core/steam_now.hpp"

namespace coop::lobby {

// What came of it, as link said last.
const SteamDoorNow &Steam();

// The host's Steam row: on or off.
bool SteamInvitesWanted();
void WantSteamInvites(bool wanted);

// Said each frame a screen shows it, so it ends by itself with the screen, however that ends: Join > Steam is open (its join's
// window too); something shows whether Steam is set up.
void SteamListSeen();
void SteamLookSeen();

// The friend picked on the list: their lobby and their name.
void PickSteamFriend(std::uint64_t lobby, const std::string &name);

// Whether a player with no way in is told of Steam: only where it is set up here (else the port's own advice stands).
bool SteamOffered();

// Link's side, once a frame. `page`: the Multiplayer page is open in play; before the game the lobby is the screen.
SteamWants SteamAsks(bool page);
void       SteamHeard(const SteamDoorNow &now);
// A new lobby (host.cpp HostStart): Steam is off until its player turns it on.
void SteamHostStarts();

} // namespace coop::lobby
