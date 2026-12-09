// profiles.hpp: the host's profiles, kept in its save folder (DCO2-NEW-coop-s7-lobby-pick-profiles; DC1 src\coop\
// coop_lobby_profiles.ipp: "kept by the host in its save folder, netplay-profiles.json"). Jep, 2026-12-14. LOCAL, the host's
// own: the file coop_profiles.json beside the port's config.json in this copy's --save folder (as coop_settings.json), one
// line a profile, {"profiles": [{"name": <its name>, "last": <the hero it last played, -1 none>}]}. Read at each Host (Host
// New Game and Host Continue alike: the room's Profile row lists them); written when the host's room takes a name it does not
// list (a new profile, the host's or a joiner's) and at Start (each profile's hero). A profile's name is the one name of a
// player in the layer: the seat's name, players' NameProfiles and the bags' key are this spelling.
// DC2 differs from DC1: heroes for members; no identity yet (DC1's "ids": a returning player matched by its own copy), so a
// returning player picks its profile on the Profile row; the hand starting on the hero last played is not yet (Left).
#pragma once

#include <array>
#include <string>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/session/lobby_wire.hpp"

namespace coop::lobby {

// The profiles the save folder keeps, read now (none when the file is missing or not ours; twin lobby-profiles-unread: none),
// at most session::kLobbyProfilesMost (the room's list), in the order made.
std::vector<std::string> ProfilesRead();
// Names are one profile whatever their letters' case (DC1 SameName: JEP is Jep's profile, never a second one).
bool SameProfile(const std::string &a, const std::string &b);
// The name as the host keeps it: a kept profile's own spelling, else the name as given.
std::string ProfileSpelling(const std::string &name);
// The host's room took the name: kept (and the file written) when it is new.
void ProfileMade(const std::string &name);
// The host's Start: each seated profile's hero, written.
void ProfilesPlayed(const std::array<session::LobbySeat, kMaxPlayers> &seats);

} // namespace coop::lobby
