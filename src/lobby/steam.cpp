// steam.cpp: this copy's Steam, as its screens read and set it (steam.hpp). Jep, 2026-12-26.
#include "coop/lobby/steam.hpp"

#include <algorithm>

#include "coop/lobby/host.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/room.hpp"

namespace coop::lobby {
namespace {

// CONST. The frames a screen's word stands: its next comes a frame later; a fade or a load between two is no end of it.
constexpr int kSeenFrames = 30;

// LOCAL, lifetime: process. What this copy's player wants of Steam, and what link said last.
struct SteamHeld {
    SteamDoorNow  now;
    bool          invites = false;
    int           list_frames = 0, look_frames = 0;
    std::uint64_t pick = 0;
};
SteamHeld g_steam;

// A join through Steam still under way: its pick stands until the host answered, or its player left.
bool JoinGoesOn() {
    const JoinNow &join = Join();
    return join.steam && (join.stage == JoinStage::kFinding || join.stage == JoinStage::kAsking);
}

bool SeatFree() {
    const auto &seats = Room().room.seats;
    return std::any_of(seats.begin(), seats.begin() + RoomSeats(), [](const session::LobbySeat &seat) { return seat.state == session::SeatState::kOpen; });
}

} // namespace

const SteamDoorNow &Steam() {
    return g_steam.now;
}

bool SteamInvitesWanted() {
    return g_steam.invites;
}

void WantSteamInvites(bool wanted) {
    g_steam.invites = wanted;
}

void SteamListSeen() {
    g_steam.list_frames = kSeenFrames;
}

void SteamLookSeen() {
    g_steam.look_frames = kSeenFrames;
}

void PickSteamFriend(std::uint64_t lobby, const std::string &name) {
    g_steam.pick = lobby;
    JoinSteam(name);
}

bool SteamOffered() {
    return g_steam.now.set_up;
}

SteamWants SteamAsks(bool page) {
    if (!JoinGoesOn()) {
        g_steam.pick = 0;
    }
    SteamWants wants;
    const bool host = Room().role == RoomRole::kHost;
    wants.invites = host && g_steam.invites;
    wants.screen = host && (HostWanted() || page);
    wants.seat_free = host && SeatFree();
    wants.code = host ? Internet().own_code : std::string();
    wants.list = g_steam.list_frames > 0;
    wants.look = g_steam.look_frames > 0 || (host && wants.screen);
    wants.pick = g_steam.pick;
    wants.own_code = host ? std::string() : Internet().own_code;
    g_steam.list_frames = std::max(g_steam.list_frames - 1, 0);
    g_steam.look_frames = std::max(g_steam.look_frames - 1, 0);
    return wants;
}

void SteamHeard(const SteamDoorNow &now) {
    g_steam.now = now;
    if (now.pick != 0 && now.pick != g_steam.pick) { // an invite accepted in Steam: joined as if picked
        PickSteamFriend(now.pick, now.name);
    }
    if (g_steam.pick == 0 || !JoinGoesOn()) {
        return;
    }
    if (now.stage == SteamPick::kRefused) {
        JoinSteamRefused(now.refused);
        g_steam.pick = 0;
    } else if (now.stage == SteamPick::kCode && Join().stage == JoinStage::kFinding) {
        JoinSteamCode(now.code);
    }
}

void SteamHostStarts() {
    g_steam.invites = false;
}

} // namespace coop::lobby
