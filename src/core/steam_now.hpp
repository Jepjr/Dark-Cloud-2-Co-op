// steam_now.hpp: what a copy's player wants of Steam, and what came of it (s7-steam-join). Jep, 2026-12-26. Text and numbers alone:
// transport's steam_door.hpp takes the one and gives the other, lobby\steam.hpp keeps both for the screens (neither reaches the
// other: link\steam_link.cpp hands them over once a frame). Each copy's own: nothing here is the step's.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace coop {

// What this copy's player wants of Steam, this frame.
struct SteamWants {
    bool          invites = false;   // the host's Steam row is on
    bool          screen = false;    // a lobby screen of the host's is open
    bool          seat_free = false; // a friend could sit down
    std::string   code;              // the host's own code ("" not known yet)
    bool          list = false;      // Join > Steam is open
    bool          look = false;      // a screen shows whether Steam is set up
    std::uint64_t pick = 0;          // the friend's lobby picked (0 none)
    std::string   own_code;          // the joiner's own code, for the host ("" not known yet)
};

// The host's Steam row (DC1 Invites; Paused was the relay's, which is gone).
enum class SteamInvites { kOff, kOpening, kSetup, kOpenSteam, kWaiting, kOn, kFull };
enum class SteamPick {
    kNone,
    kJoining, // on the way into the friend's lobby, or in it with no code there yet
    kCode,    // the host's code is here
    kRefused, // refused says why
};
struct SteamFriend {
    std::uint64_t lobby = 0;
    std::string   name;
    bool          invited = false;
    bool          build_differs = false;
    friend bool   operator==(const SteamFriend &, const SteamFriend &) = default;
};
struct SteamDoorNow {
    bool                     set_up = false;  // the helper and Steam's library are there
    bool                     running = false; // Steam runs
    SteamInvites             invites = SteamInvites::kOff;
    bool                     listed = false;  // a list stands (empty or not); false: the first look is still out
    std::vector<SteamFriend> friends;
    std::uint64_t            pick = 0; // the lobby picked, by the player or by an invite accepted in Steam
    SteamPick                stage = SteamPick::kNone;
    std::string              name;    // that friend's name, once Steam said it
    std::string              code;    // (kCode)
    std::string              refused; // (kRefused)
    bool                     failed = false; // the helper would not start, or ended by itself
};

} // namespace coop
