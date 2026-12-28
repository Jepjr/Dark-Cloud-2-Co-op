// steam_door.hpp: a copy's way in through its Steam friends (s7-steam-join; DC1 coop_lobby_messages.ipp SteamGate, SteamInvitesNow,
// netplay_title.cpp's friends list and pick, NatSteamTick). Jep, 2026-12-26. Steam carries no play: it finds the friend and hands
// the two join codes over, and the join is then an ordinary join by code (DC1 coop-natonly). The host's code is its Steam lobby's
// "nat" key; the joiner, in that lobby, reads it there and sends its own code to the host every kCodeEveryMs, which the host
// punches towards (link outside_door.cpp). One object, asked once a frame with what this copy's player wants:
//   - the helper runs only while it is wanted: a host whose player turned Steam on, with a lobby screen open and a seat free
//     (DC1 DCO-323), or a player with the friends list open or a friend picked; and only where Steam is set up and running;
//   - it starts and ends on a thread of its own, so no frame waits for a process (its end may take SteamHelper::kQuitMs);
//   - a helper that could not start, or ended by itself, is not tried again until nothing wants it (DC1's steam_failed);
//   - an invite accepted in Steam's overlay is a pick of its own: the helper joins it, the door follows.
// The game's thread alone calls it. No lobby, no view, no session here: what it hands out is text and numbers.
#pragma once

#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/steam_now.hpp"
#include "coop/transport/steam.hpp"
#include "coop/transport/steam_check.hpp"

namespace coop::transport {

struct SteamDoorOptions {
    SteamOptions        helper;
    std::string         tag;     // the build's: a lobby with another is another build's
    std::optional<bool> running; // a test's word for whether Steam runs (none: Steam's own record)
};

class SteamDoor {
public:
    explicit SteamDoor(SteamDoorOptions options) : options_(std::move(options)) {
    }
    ~SteamDoor();
    SteamDoor(const SteamDoor &) = delete;
    SteamDoor &operator=(const SteamDoor &) = delete;

    // Once a frame, `now_ms` on any steady clock. A pick is followed until `pick` is 0 again (an invite's too: the asker takes its
    // lobby over as its own pick, and leaves it by 0).
    const SteamDoorNow      &Frame(const SteamWants &wants, long long now_ms);
    // The friends' codes that came since the last call.
    std::vector<std::string> TakeCodes();

    static constexpr long long kLookEveryMs = 2000;  // Steam's own record looked at again (steam_check.hpp)
    static constexpr long long kCodeEveryMs = 500;   // the joiner's code to the host (DC1's)
    static constexpr long long kNoCodeMs = 20000;    // no code in the friend's lobby (DC1 kNatLobbySearchMs)

private:
    void Look(long long now_ms);
    void Run(bool wanted);
    void End();
    void Host(const SteamWants &wants, bool on);
    void Pick(const SteamWants &wants, long long now_ms);
    void Drop();
    void Refuse(const std::string &why);

    SteamDoorOptions options_;
    SteamDoorNow     now_;
    long long        look_ms_ = 0; // the next look
    bool             looked_ = false;

    std::shared_ptr<SteamHelper>              helper_;
    std::future<std::shared_ptr<SteamHelper>> starting_;
    std::future<void>                         ending_;
    bool                                      failed_ = false; // not tried again until nothing wants it

    // What the helper running now was last told.
    bool          listening_ = false, listing_ = false;
    std::uint64_t told_pick_ = 0;
    std::string   told_code_;

    std::uint64_t asked_ = 0;   // the asker's pick, as last given
    std::uint64_t left_ = 0;    // the lobby left, while the helper's state still names it
    long long     pick_ms_ = 0; // since when the pick has no code
    long long     send_ms_ = 0; // the next send of this copy's code
};

} // namespace coop::transport
