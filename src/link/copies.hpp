// copies.hpp: which players one copy of the session plays, as the link asks it, and who goes through a way out (s14-link-copy-of). Jep,
// 2026-12-23. Game-free: session-selftest.cpp, case three-door.
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/core/switches.hpp"
#include "coop/link/link.hpp"
#include "coop/session/ctl.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::link {

// The lobby's star (design-principles G2): the host's copy links to each seated joiner's; a joiner to the host's alone, for every other player.
inline std::vector<Peer> StarPeers(bool centre, std::vector<Peer> seated, const transport::Address &host, const Start &start) {
    return centre ? std::move(seated) : std::vector<Peer>{Peer{host, start.session.Without(start.own)}};
}

// The link rows and routes of a start, on its Endpoint: a row is its peer's place in the start.
inline void SetLinks(transport::Endpoint &endpoint, const Start &start) {
    for (std::size_t i = 0; i < start.peers.size(); ++i) {
        const PeerIx link = *PeerIx::FromIndex(static_cast<int>(i));
        endpoint.SetLink(link, start.peers[i].address);
        for (PlayerNo player : AllPlayers()) {
            if (start.peers[i].reaches.Has(player)) {
                endpoint.SetRoute(player, link);
            }
        }
    }
}

// What a start says of who plays together, given to the one that answers it (session Ctl::CopyOf): it holds until a copy's own words say another.
inline void KnowCopies(session::Ctl &ctl, const Start &start) {
    ctl.Plays(start.own);
    for (const wire::PlayerSet &copy : start.copies) {
        ctl.Plays(copy);
    }
}

// The players of the copy that plays one, for as long as the link is open, whoever leaves the Roster and comes back meanwhile (twin peer-forgotten:
// every player is taken for one of this copy's, what a player's leave left of it before, when each player's record held it and was cleared).
// The session's answer, never the link's: a joiner reaches every other copy by the host's (twin link-for-copy, session ctl.cpp).
inline wire::PlayerSet CopyOf(const session::Ctl &ctl, PlayerNo of) {
    return SwitchOn(TestSwitch::kPeerForgotten) ? wire::PlayerSet::All() : ctl.CopyOf(of);
}

// Who goes as `goes` take a way out (a copy goes whole: one link, one place), and who stays, of the players `present`. here: on a copy that goes, its
// own alone; the others that go do so on their own copies.
inline std::pair<wire::PlayerSet, wire::PlayerSet> SidesOf(const session::Ctl &ctl, wire::PlayerSet own, wire::PlayerSet goes, wire::PlayerSet present, bool here) {
    wire::PlayerSet go, stay;
    for (PlayerNo player : AllPlayers()) {
        if (!present.Has(player)) {
            continue;
        }
        const bool with = !goes.Only(CopyOf(ctl, player)).empty() && (!here || own.Has(player));
        (with ? go : stay) = (with ? go : stay).With(wire::PlayerSet::Of(player));
    }
    return {go, stay};
}

} // namespace coop::link
