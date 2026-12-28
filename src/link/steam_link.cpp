// steam_link.cpp: a copy's Steam friends, handed over once a frame (steam_link.hpp). Jep, 2026-12-26.
#include "coop/link/steam_link.hpp"

#include <memory>
#include <string>

#include "coop/core/build_id.hpp"
#include "coop/link/outside_door.hpp"
#include "coop/lobby/steam.hpp"
#include "coop/transport/socket.hpp"
#include "coop/view/view.hpp"

namespace coop::link {
namespace {

// LOCAL, lifetime: process. The door, made as a screen first asks, and a test's helper for it.
struct SteamLink {
    transport::SteamDoorOptions           options;
    std::unique_ptr<transport::SteamDoor> door;
};
SteamLink g_steam_link;

} // namespace

void SteamLinkFrame() {
    SteamLink       &s = g_steam_link;
    const SteamWants wants = lobby::SteamAsks(MultiplayerPageOpen());
    if (!s.door) {
        if (!wants.invites && !wants.list && !wants.look) {
            return; // (no screen has asked yet)
        }
        s.options.tag = std::string("dc2coop-") + kRelease + "-" + kBuildCommit; // (another disc is the Hello's to refuse, in its words)
        s.door = std::make_unique<transport::SteamDoor>(s.options);
    }
    lobby::SteamHeard(s.door->Frame(wants, transport::Endpoint::NowMs()));
    DoorSteamCodes(s.door->TakeCodes());
}

void SetSteamDoorChoice(const transport::SteamDoorOptions &options) {
    g_steam_link.options = options;
}

} // namespace coop::link
