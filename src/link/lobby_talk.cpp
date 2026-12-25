// lobby_talk.cpp: the lobby's messages before the link, and Start (s7-lobby; lobby\room.hpp, session\lobby_wire.hpp). Jep,
// 2026-12-09. The joiner, once its Hello is the host's, keeps the Endpoint it asked from (the host knows it by that address)
// and says its choice to the host (kLobbySay) when it changes and again every kSayEvery frames (UDP keeps no promise); it
// takes each room the host says (kLobbyRoom). The host, on its listening Endpoint, seats each new address that says a choice
// (lobby RoomSeat; a full room says seat 0), takes its say (RoomTake: one copy decides), and says the room to every seated
// joiner when it changes and every kSayEvery frames; a joiner not heard for kGoneFrames leaves its seat. Start: the host's
// room says start (kStartSays frames); each copy hands its lobby Endpoint to the session's link (link::Open on it, never closed between: its own
// player the seat's, every seated player in the session with its pick, the host's copy the star's centre), and the lobby begins
// (the title takes New Game: view). Each end is said (s7-lobby-leave; DC1 coop_lobby_seats.ipp Leave, coop_lobby_messages.ipp
// kTableClosed and kSilence): a joiner that leaves says its Bye (kEndSays times) and the host frees its seat at once; a host
// that leaves says its room closed (kEndSays times) to every seated joiner before its Endpoint closes; each side watches the
// other's link (session LinkWatch: probed when quiet, gone only by the system's word or kLobbyUnheardMs of nothing at all), so
// a joiner whose host's copy stopped is told "The host's connection was lost." on its title, and the host's window says a
// seat's "<Name> lost connection.". The room ends with its session too (LobbySessionEnded: link Close).
// A friend may come after Start too (s8-drop-in; DC1 FEATURES.md "Drop in, drop out"): the session's players are the room's
// seats, taken or open (SessionPlayers); the lockstep hands a friend's say to HostPlayHeard and HostPlayFrame seats it on the
// link's Endpoint while the host plays on; its Ready is its own start (lobby RoomFor), and it arrives by its offer.
// Start is a join at New Game (s8-join): the host's copy (seat 1, the lowest player: the
// leader) begins New Game alone; each joiner arrives by its offer, taking the host's anchor at its own New Game's mode change
// (link::TakeOffer), so its world is the host's (twin join-own-state: every seated player in at frame 0, each copy's New Game
// its own, the frame 40 desync of s7-lobby). Said in the game's log: "room: player <s> in from <address>", "room: player <s>
// left (its Bye)", "room: player <s> lost connection (<why>)", "room: this copy left the lobby: its Bye said", "room: the host
// closed the lobby", "room: the host's copy is gone (<why>; quiet <ms> ms, <n> probes)", "room: the host closed the lobby: said
// to <n> joiners"; on
// stderr "link: lobby refused seat <s>: <why>".
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/link/copies.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/lobby/room.hpp"
#include "coop/lobby/seat_saves.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/session/link_watch.hpp"
#include "coop/session/lobby_seats.hpp"
#include "coop/session/lobby_wire.hpp"
#include "coop/split/panes.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/writer.hpp"
#include "coop/core/log_line.hpp"

namespace coop::link {
namespace {

// Frames between a say or a room said again (DC1's 250 ms, kSendEvery, at the world's 30 frames a second): under the session's
// kQuietMs, so a live link is never quiet enough to be probed but by a loss.
constexpr long kSayEvery = 8;
// The lobby's "nothing at all heard" (DC1 coop_lobby_profiles.ipp kSilence, 10 s): a link whose probes went unanswered this
// long is gone (session LinkWatch; the system's word that no one is at its port comes first, at the next probe).
constexpr long long kLobbyUnheardMs = 10000;
constexpr long      kTownAgain = 15; // frames between two looks for a town to start in (a look runs that town's arrival script)
constexpr int       kEndSays = 3; // a Bye or a closed room said three times (DC1 coop_lobby_seats.ipp Leave: "in case one is lost")
// (Start is said kStartSays frames on the lobby's Endpoint before the link opens there, session lobby_seats.hpp: a joiner that begins
// first sends its first frames to the lobby Endpoint, which refuses them; the lockstep sends them again.)

// The joiner's Endpoint, its host and the watch on the host's link; the host's seated joiners by address, each its watch. The
// lobby's Endpoint holds the link row each watch probes by (HostLink, SeatLink), forgotten before Start hands it to the link.
struct Joined {
    std::unique_ptr<transport::Endpoint> endpoint;
    transport::Address                   host;
    session::LobbySay                    said;
    long                                 frames = 0;
    session::LinkWatch                   watch;
};
using Seated = session::HostSeat;
using session::kStartSays;
// A friend's say in a game under way, as the lockstep read it (HostPlayHeard), for the frame's talk (HostPlayFrame).
struct PlaySay {
    transport::Address from;
    session::LobbySay  say;
};
struct Talk {
    Joined                              joiner;
    session::HostSeats                  seats{};
    session::LobbyRoom                  said; // the room last said (a change is said at once)
    long                                frames = 0;
    long                                start_says = 0;
    bool                                begun = false;
    std::vector<PlaySay>                play_heard; // (the host's in a game under way: taken each frame)
    std::array<session::PlayedSeat, kMaxPlayers> played{};
};
// LOCAL, lifetime: process. The lobby's talk on this copy: the joiner's side (anew at its Hello's same verdict) and the host's
// (its seats forgotten as its lobby closes), all of it anew at the session's end (LobbySessionEnded).
Talk g_talk;

void Send(transport::Endpoint &endpoint, const transport::Address &to, wire::Kind kind, const wire::Writer &w) {
    if (!w.ok()) {
        return;
    }
    if (const std::optional<wire::Datagram> d = wire::Datagram::Build(kind, std::nullopt, wire::PlayerSet(), w.data(), w.size())) {
        endpoint.SendToAddress(to, *d);
    }
}

// The link row a watch probes by: the joiner's host at row 0, the host's seat s at row s - 1 (the host's own seat has none).
PeerIx HostLink() {
    return *PeerIx::FromIndex(0);
}
PeerIx SeatLink(int seat) {
    return *PeerIx::FromIndex(seat - 1);
}

bool EndsUnsaid() {
    return SwitchOn(TestSwitch::kLobbyEndsUnsaid);
}

void SendSay(Joined &j, const session::LobbySay &say) {
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    session::WriteLobbySay(w, say);
    Send(*j.endpoint, j.host, wire::Kind::kLobbySay, w);
}

// The host's lobby ended for this joiner (its closed word, its copy gone): the title's window says why, the room ends (the
// screen ends with it: view), the Endpoint closes.
void JoinerOver(Joined &j, const std::string &words) {
    lobby::JoinOver(words);
    lobby::RoomEnd();
    j = Joined{};
}

// A seat's joiner gone (its Bye; `lost`: its copy gone): the room's seat freed and noted, its watch's link row forgotten.
void SeatFreed(transport::Endpoint &endpoint, int seat, bool lost) {
    lobby::RoomLeave(seat, lost);
    endpoint.ForgetLink(SeatLink(seat));
    g_talk.seats[static_cast<std::size_t>(seat - 1)] = Seated{};
}

void SayRoom(transport::Endpoint &endpoint, int seat, const transport::Address &to) {
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    session::WriteLobbyRoom(w, lobby::RoomFor(seat));
    Send(endpoint, to, wire::Kind::kLobbyRoom, w);
}
void SayRoom(transport::Endpoint &endpoint, int seat) {
    SayRoom(endpoint, seat, *g_talk.seats[static_cast<std::size_t>(seat - 1)].at);
}

// The session's players: every seat the room gives (RoomSeats) and any seated past them: a seat open at Start is a player not in
// yet, whom a friend may take in the game under way (s8-drop-in; DC1 coop_lobby.hpp LinkSeats: the link's seats, not who sat at
// Start), as a seated one arrives by its offer. Alike on every copy (RoomSeats is the build's, the seats the host's room). `seated`:
// those seated alone (the twin join-own-state's start, every player in at frame 0, and drop-in-refused's: as before).
wire::PlayerSet SessionPlayers(const session::LobbyRoom &room, bool seated) {
    wire::PlayerSet set;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if ((!seated && s <= lobby::RoomSeats()) || room.seats[static_cast<std::size_t>(s - 1)].state != session::SeatState::kOpen) {
            set = set.With(wire::PlayerSet::Of(*PlayerNo::FromNumber(s)));
        }
    }
    return set;
}

// The session's link on the lobby's own Endpoint (handed over, never closed between: another copy on the PC could take its
// port then, s7-pt1-crash), this copy playing `seat`; the host's copy (`centre`) links to every seated joiner, a joiner to
// the host's copy alone, for every other player (the star, G2).
void Begin(std::unique_ptr<transport::Endpoint> endpoint, int seat, const session::LobbyRoom &room, bool loopback, bool centre) {
    const int port = endpoint->port();
    for (int i = 0; i < kMaxPlayers; ++i) { // (the lobby's watch rows: the link sets its own)
        endpoint->ForgetLink(*PeerIx::FromIndex(i));
    }
    Start start;
    start.own = wire::PlayerSet::Of(*PlayerNo::FromNumber(seat));
    start.all_in = SwitchOn(TestSwitch::kJoinOwnState);
    start.session = SessionPlayers(room, start.all_in || SwitchOn(TestSwitch::kDropInRefused));
    std::vector<Peer> seated;
    if (centre) {
        for (int s = 1; s <= kMaxPlayers; ++s) {
            if (const std::optional<transport::Address> &at = g_talk.seats[static_cast<std::size_t>(s - 1)].at; at && start.session.Has(*PlayerNo::FromNumber(s))) {
                seated.push_back(Peer{*at, wire::PlayerSet::Of(*PlayerNo::FromNumber(s))});
            }
        }
    }
    start.peers = StarPeers(centre, std::move(seated), g_talk.joiner.host, start);
    start.ports = transport::PortRange{port, 1};
    for (int s = 1; s <= kMaxPlayers; ++s) {
        start.heroes[s - 1] = Character::FromNumber(room.seats[static_cast<std::size_t>(s - 1)].hero); // (the lobby's picks, by number; -1 none)
    }
    NameRoomProfiles(room);
    start.loopback_only = loopback;
    std::string why;
    if (!Open(start, std::move(endpoint), &why)) {
        lobby::SessionLine("room: cannot begin: " + why);
        return;
    }
    g_talk.begun = true;
    // The friends who sat here at Start have had their start said, as one who came in later has: from here HostPlayFrame has one rule
    // for both (session lobby_seats.hpp).
    if (centre) {
        for (Seated &seated : g_talk.seats) {
            const auto peer = std::ranges::find_if(start.peers, [&](const Peer &p) { return seated.at == p.address; });
            if (seated.at && peer != start.peers.end()) {
                session::SatAtStart(seated, *PeerIx::FromIndex(static_cast<int>(peer - start.peers.begin()))); // (the link's row: its peer's place in the start)
            }
        }
    }
    lobby::RoomBegun(true);
    lobby::SessionLine("room begun: this copy is player " + std::to_string(seat) + ", players " + std::to_string(start.session.bits()));
}

// A player's seat of the game under way is free once its player is in the session no more, or its copy is gone while it was in another
// place: its new copy, or another friend, may take it.
void PlayedSeats(transport::Endpoint &endpoint) {
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const PlayerNo            player = *PlayerNo::FromNumber(s);
        session::PlayedSeat      &played = g_talk.played[static_cast<std::size_t>(s - 1)];
        const session::LobbySeat &seat = lobby::Room().room.seats[static_cast<std::size_t>(s - 1)];
        if (s == lobby::Room().room.yours || g_talk.seats[static_cast<std::size_t>(s - 1)].at) {
            continue; // (the host's own, or a friend's in the lobby now)
        }
        const bool in = roster::In(player), here = InGroup(player);
        // (one in another place: the group's gone rule watches its own members alone)
        const std::optional<PeerIx> link = in && !here && seat.state != session::SeatState::kOpen ? endpoint.RouteOf(player) : std::nullopt;
        const std::string           gone = link ? played.watch.Frame(endpoint, *link, kLobbyUnheardMs) : "";
        const session::PlayedFrame  is = session::PlayedSeatFrame(played, seat, in, here, !gone.empty());
        if (is == session::PlayedFrame::kBack) {
            lobby::RoomBack(s, *played.was);
        } else if (is == session::PlayedFrame::kFree) {
            lobby::SessionLine("room: player " + std::to_string(s) + "'s seat is free again (" + (in ? gone : "its player is in the session no more") + ")");
            lobby::RoomLeave(s, true);
        }
        if (!link || is == session::PlayedFrame::kFree) {
            played.watch = session::LinkWatch{};
        }
    }
}

} // namespace

void NameRoomProfiles(const session::LobbyRoom &room) {
    static_assert(session::kLobbyNameBytes == PlayerUserData::kProfileBytes, "a lobby's profile name fits the bag's");
    std::array<ProfileChoice, kMaxPlayers> named{};
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const session::LobbySeat &seat = room.seats[static_cast<std::size_t>(s - 1)];
        if (seat.state != session::SeatState::kOpen) {
            const bool listed = std::any_of(room.profiles.begin(), room.profiles.end(), [&](const std::string &p) { return lobby::SameProfile(p, seat.name); });
            named[static_cast<std::size_t>(s - 1)] = {seat.name, !listed}; // (a name is one profile whatever its case: DC1 SameName)
        }
    }
    NameProfiles(named);
    if (room.yours >= 1 && room.yours <= kMaxPlayers) { // (a split screen's pane past the first saves as its profile: DCO-292)
        lobby::SeatSavesAre(split::ThisPane().view > 0 ? split::ProfileFolder(room.seats[static_cast<std::size_t>(room.yours - 1)].name) : "");
    }
}

void JoinerTalkTake(std::unique_ptr<transport::Endpoint> endpoint, const transport::Address &host) {
    g_talk = Talk{};
    endpoint->SetLink(HostLink(), host); // (the watch's row: the host's reader thread answers its probes, it answers the host's)
    g_talk.joiner.endpoint = std::move(endpoint);
    g_talk.joiner.host = host;
    lobby::RoomOpenJoiner();
}

void JoinerTalkFrame() {
    Joined &j = g_talk.joiner;
    if (!j.endpoint) {
        return;
    }
    if (lobby::Room().role != lobby::RoomRole::kJoiner) { // this copy left the lobby (its Circle): its Bye, then its Endpoint closes
        if (!EndsUnsaid()) {
            session::LobbySay bye = j.said;
            bye.ready = false;
            bye.bye = true;
            for (int i = 0; i < kEndSays; ++i) {
                SendSay(j, bye);
            }
            lobby::SessionLine("room: this copy left the lobby: its Bye said");
        }
        j = Joined{};
        return;
    }
    const session::LobbySay &mine = lobby::Room().mine;
    if (j.frames++ % kSayEvery == 0 || !(mine == j.said)) {
        SendSay(j, mine);
        j.said = mine;
    }
    while (std::optional<transport::Received> received = j.endpoint->Receive()) {
        if (received->datagram.header().kind != wire::Kind::kLobbyRoom || !(received->from == j.host)) {
            continue;
        }
        wire::Reader                           reader = received->datagram.payload("lobby room");
        const std::optional<session::LobbyRoom> room = session::ReadLobbyRoom(reader);
        if (!room) {
            continue;
        }
        if (room->closed) { // the host left its lobby (DC1 kTableClosed); under the twin no host says it
            if (!EndsUnsaid()) {
                lobby::SessionLine("room: the host closed the lobby");
                JoinerOver(j, "The host closed the lobby.");
                return;
            }
            continue;
        }
        lobby::RoomHeard(*room);
        if (room->start && room->yours != 0) {
            const transport::Address host = j.host;
            std::unique_ptr<transport::Endpoint> endpoint = std::move(j.endpoint);
            j = Joined{};
            j.host = host;
            Begin(std::move(endpoint), room->yours, *room, (host.ip >> 24) == 127, false);
            return;
        }
    }
    if (!EndsUnsaid()) { // the host's link: quiet, probed; gone by the system's word or kLobbyUnheardMs of nothing (DC1 kSilence)
        if (const std::string gone = j.watch.Frame(*j.endpoint, HostLink(), kLobbyUnheardMs); !gone.empty()) {
            lobby::SessionLine("room: the host's copy is gone (" + gone + "; quiet " + std::to_string(j.watch.quiet_ms()) + " ms, " +
                               std::to_string(j.watch.probes()) + " probes)");
            JoinerOver(j, "The host's connection was lost.");
        }
    }
}

std::optional<transport::Address> JoinedHost() {
    const Joined &j = g_talk.joiner;
    const bool    seated = j.endpoint && lobby::Room().role == lobby::RoomRole::kJoiner && lobby::Room().room.yours != 0;
    return seated ? std::optional<transport::Address>(j.host) : std::nullopt;
}

std::unique_ptr<transport::Endpoint> HostTalkFrame(std::unique_ptr<transport::Endpoint> endpoint) {
    const long now = ++g_talk.frames;
    if (lobby::Room().role != lobby::RoomRole::kHost) {
        g_talk.seats = {};
        return endpoint;
    }
    while (std::optional<transport::Received> received = endpoint->Receive()) {
        if (received->datagram.header().kind != wire::Kind::kLobbySay) {
            continue;
        }
        wire::Reader                          reader = received->datagram.payload("lobby say");
        const std::optional<session::LobbySay> say = session::ReadLobbySay(reader);
        if (!say) {
            continue;
        }
        int seat = 0;
        for (int s = 1; s <= kMaxPlayers; ++s) { // (the host's own seat has no address: skipped by `at`)
            seat = g_talk.seats[static_cast<std::size_t>(s - 1)].at == received->from ? s : seat;
        }
        if (say->bye) { // its leave (DC1 kBye): its seat freed at once; a Bye from no seat (its others, after) frees nothing
            if (seat != 0) {
                lobby::SessionLine("room: player " + std::to_string(seat) + " left (its Bye)");
                SeatFreed(*endpoint, seat, false);
            }
            continue;
        }
        if (seat == 0) {
            const std::optional<int> open = lobby::RoomSeat();
            if (!open) {
                unsigned char buffer[wire::kMaxPayload];
                wire::Writer  w(buffer);
                session::WriteLobbyRoom(w, lobby::RoomFor(0));
                Send(*endpoint, received->from, wire::Kind::kLobbyRoom, w);
                continue;
            }
            seat = *open;
            g_talk.seats[static_cast<std::size_t>(seat - 1)].at = received->from;
            endpoint->SetLink(SeatLink(seat), received->from); // (the watch's row: its reader thread answers the joiner's probes)
            lobby::SessionLine("room: player " + std::to_string(seat) + " in from " + received->from.LogText());
        }
        std::string why;
        if (!lobby::RoomTake(seat, *say, &why)) {
            coop::LogLine("link: lobby refused seat %d: %s\n", seat, why.c_str());
        }
    }
    for (int s = 1; s <= kMaxPlayers; ++s) { // each seat's link: quiet, probed; gone by the system's word or kLobbyUnheardMs (DC1 kSilence)
        Seated &seated = g_talk.seats[static_cast<std::size_t>(s - 1)];
        if (!seated.at) { // (the host's own seat has no address)
            continue;
        }
        if (const std::string gone = seated.watch.Frame(*endpoint, SeatLink(s), kLobbyUnheardMs); !gone.empty()) {
            lobby::SessionLine("room: player " + std::to_string(s) + " lost connection (" + gone + ")");
            SeatFreed(*endpoint, s, true);
        }
    }
    const session::LobbyRoom &room = lobby::Room().room;
    const bool changed = !(room == g_talk.said);
    for (int s = 1; s <= kMaxPlayers; ++s) { // (the host's own seat has no address: skipped by `at`)
        if (g_talk.seats[static_cast<std::size_t>(s - 1)].at && (changed || room.start || now % kSayEvery == 0)) {
            SayRoom(*endpoint, s);
        }
    }
    g_talk.said = room;
    if (room.start && ++g_talk.start_says >= kStartSays) {
        Begin(std::move(endpoint), room.yours, room, lobby::HostLoopback(), true);
        return nullptr;
    }
    return endpoint;
}

void HostTalkClose(transport::Endpoint &endpoint) {
    int told = 0;
    if (!EndsUnsaid() && !g_talk.begun) {
        session::LobbyRoom closed;
        closed.closed = true;
        unsigned char buffer[wire::kMaxPayload];
        wire::Writer  w(buffer);
        session::WriteLobbyRoom(w, closed);
        for (const Seated &seated : g_talk.seats) {
            if (seated.at) {
                for (int i = 0; i < kEndSays; ++i) {
                    Send(endpoint, *seated.at, wire::Kind::kLobbyRoom, w);
                }
                ++told;
            }
        }
        lobby::SessionLine("room: the host closed the lobby: said to " + std::to_string(told) + " joiners");
    }
    g_talk.seats = {};
}

void HostPlayHeard(const transport::Received &received) {
    if (SwitchOn(TestSwitch::kDropInRefused) || lobby::Room().role != lobby::RoomRole::kHost || !lobby::RoomBegun()) {
        return; // (the twin: a friend's say in a game under way is read and dropped, as before: its join ends unanswered)
    }
    wire::Reader                           reader = received.datagram.payload("lobby say");
    const std::optional<session::LobbySay> say = session::ReadLobbySay(reader);
    if (say && g_talk.play_heard.size() < static_cast<std::size_t>(kMaxPlayers) * kSayEvery) { // (a frame's worth for every seat at most)
        g_talk.play_heard.push_back(PlaySay{received.from, *say});
    }
}

void HostPlayFrame(transport::Endpoint &endpoint) {
    if (lobby::Room().role != lobby::RoomRole::kHost || !lobby::RoomBegun()) {
        g_talk.play_heard.clear();
        return;
    }
    const long now = ++g_talk.frames;
    PlayedSeats(endpoint);
    const auto freed = [&](int seat, bool lost) { // (its Bye, or its copy gone, before it is the session's)
        Seated &seated = g_talk.seats[static_cast<std::size_t>(seat - 1)];
        if (session::SeatFreed(seated, g_talk.played[static_cast<std::size_t>(seat - 1)], lobby::Room().room.seats[static_cast<std::size_t>(seat - 1)])) {
            ArriverGone(*PlayerNo::FromNumber(seat));
        }
        lobby::RoomLeave(seat, lost);
        if (!SessionLink(*seated.row)) {
            endpoint.ForgetLink(*seated.row);
        }
        lobby::RoomWaits(seat, false);
        seated = Seated{};
    };
    const auto no_seat = [&](const transport::Address &to) {
        unsigned char buffer[wire::kMaxPayload];
        wire::Writer  w(buffer);
        session::WriteLobbyRoom(w, lobby::RoomFor(0));
        Send(endpoint, to, wire::Kind::kLobbyRoom, w);
    };
    std::vector<PlaySay> heard;
    heard.swap(g_talk.play_heard);
    for (const PlaySay &each : heard) {
        int seat = session::SeatAt(g_talk.seats, each.from);
        if (seat == 0 && each.say.bye) {
            continue;
        }
        if (seat != 0) {
            const PlayerNo         player = *PlayerNo::FromNumber(seat);
            const std::string      who = "room: player " + std::to_string(seat);
            const session::SeatSay is = session::SeatHeard(g_talk.seats[static_cast<std::size_t>(seat - 1)], each.say, ArriverIn(player),
                                                          lobby::Room().room.seats[static_cast<std::size_t>(seat - 1)]);
            if (is == session::SeatSay::kLeaves) {
                lobby::SessionLine(who + " left (its Bye), in the game under way");
                freed(seat, false);
            } else if (is == session::SeatSay::kStartAgain) {
                lobby::SessionLine(who + " says ready, its start said and not in the game: its start said again");
            } else if (is == session::SeatSay::kBack) {
                lobby::SessionLine(who + " chooses in the lobby, its start said and not in the game: its seat the lobby's again");
                ArriverGone(player);
            }
            if (is != session::SeatSay::kTake && is != session::SeatSay::kBack) {
                continue;
            }
        }
        if (seat == 0) {
            const std::optional<transport::Address> say_from = each.from;
            // (the link table's free rows from its top: the session's own are taken from its foot; or the row that has this address already,
            // its seat's earlier copy's: one row an address)
            std::optional<PeerIx> row;
            for (int i = 0; i < 2 * kMaxPlayers && !row; ++i) {
                const PeerIx link = *PeerIx::FromIndex(kMaxPlayers - 1 - i % kMaxPlayers);
                const auto   has = endpoint.LinkAddress(link);
                row = (i < kMaxPlayers ? has == say_from : !has.has_value()) ? std::optional<PeerIx>(link) : std::nullopt;
            }
            const std::optional<int> open = row ? lobby::RoomSeat() : std::nullopt;
            if (!open) {
                no_seat(each.from);
                continue;
            }
            seat = *open;
            Seated &seated = g_talk.seats[static_cast<std::size_t>(seat - 1)];
            seated = Seated{};
            seated.at = each.from;
            seated.row = row;
            if (!endpoint.LinkAddress(*row)) {
                endpoint.SetLink(*row, each.from); // (the watch's row: this reader thread answers the friend's probes)
            }
            lobby::SessionLine("room: player " + std::to_string(seat) + " in from " + each.from.LogText() + ", in the game under way");
        }
        std::string why;
        if (!lobby::RoomTake(seat, each.say, &why)) {
            coop::LogLine("link: lobby refused seat %d: %s\n", seat, why.c_str());
        }
    }
    for (int s = 1; s <= kMaxPlayers; ++s) {
        Seated &seated = g_talk.seats[static_cast<std::size_t>(s - 1)];
        if (!seated.row || !seated.at) {
            continue;
        }
        const PlayerNo           player = *PlayerNo::FromNumber(s);
        const transport::Address at = *seated.at;
        const session::LobbySeat taken = lobby::Room().room.seats[static_cast<std::size_t>(s - 1)];
        const bool               started = seated.start_says >= 0;
        session::SeatFacts       facts{.in = ArriverIn(player), .plays = PlaysOrOffered(player), .ready = taken.state == session::SeatState::kReady};
        const std::string        gone = started && (facts.in || seated.start_says < kStartSays) ? "" : seated.watch.Frame(endpoint, *seated.row, kLobbyUnheardMs);
        // Where it starts: a town the game names, never a guess. None now (the host is in a scene): its start waits, said to it.
        const int town = !started && facts.ready && (!seated.waits || now % kTownAgain == 0) ? JoinTown() : -1;
        facts.gone = !gone.empty();
        facts.town = town >= 0;
        switch (session::SeatPlayFrame(seated, g_talk.played[static_cast<std::size_t>(s - 1)], facts)) { // (the one decision: lobby_seats.hpp)
        case session::SeatFrame::kNothing:
            break;
        case session::SeatFrame::kSayRoom:
            SayRoom(endpoint, s, at);
            break;
        case session::SeatFrame::kLost:
            lobby::SessionLine("room: player " + std::to_string(s) + " lost connection (" + gone + ")" +
                               (started ? " after its start, never in the game" : ", in the game under way"));
            freed(s, true);
            break;
        case session::SeatFrame::kAfterAll:
            lobby::SessionLine("room: player " + std::to_string(s) + " is in the game after all: its seat as at its start");
            if (!SessionLink(*seated.row)) {
                endpoint.ForgetLink(*seated.row);
            }
            lobby::RoomWaits(s, false);
            lobby::RoomBack(s, *seated.handed_back);
            g_talk.played[static_cast<std::size_t>(s - 1)].was.reset(); // (on its way in, as from its start: PlayedSeats)
            seated = Seated{};
            break;
        case session::SeatFrame::kWaits:
            lobby::RoomWaits(s, true);
            if (!std::exchange(seated.waits, true)) {
                lobby::SessionLine("room: player " + std::to_string(s) + " is ready and waits: no town to start in now (an event or a scene here)");
                SayRoom(endpoint, s);
            } else if (now % kSayEvery == 0) {
                SayRoom(endpoint, s);
            }
            break;
        case session::SeatFrame::kComes: { // ready: the session's player now, by its offer (the one way in)
            lobby::RoomWaits(s, false);
            if (!SessionLink(*seated.row)) {
                endpoint.ForgetLink(*seated.row); // (its watch's row: the link's own row is the session's next, one row an address)
            }
            std::string why;
            if (!TakeArriver(player, at, Character::FromNumber(taken.hero), town, &why)) {
                lobby::SessionLine("room: player " + std::to_string(s) + " cannot come into the game under way: " + why);
                no_seat(at);
                freed(s, false);
                break;
            }
            g_talk.played[static_cast<std::size_t>(s - 1)] = {};
            NameRoomProfiles(lobby::Room().room); // (its profile for its player's join, as Start names every seat's)
            lobby::SessionLine("room: player " + std::to_string(s) + " ready in the game under way: start said, it arrives by its offer");
            session::SeatComes(seated, endpoint.RouteOf(player)); // (the session's own link row: its watch goes on there)
            SayRoom(endpoint, s);
            break;
        }
        case session::SeatFrame::kChooses:
            if (now % kSayEvery == 0 || !heard.empty()) {
                SayRoom(endpoint, s);
            }
            break;
        }
    }
}

void LobbySessionEnded(const char *why) {
    lobby::RoomSessionEnded(why);
    if (lobby::Join().stage == lobby::JoinStage::kSame && !SwitchOn(TestSwitch::kJoinKeptOver)) {
        lobby::EndJoin(); // (the join that began it is over with it: a split screen's pane is free to follow the first pane again)
    }
    if (!SwitchOn(TestSwitch::kLobbyRoomKept)) { // (the twin: the start's names and the talk kept too, as before)
        ForgetProfiles(); // (the start's names for the bags: DC1 ProfileBagsSeatsClear)
        g_talk = Talk{};
    }
}

bool LobbyBegun() {
    return g_talk.begun;
}

void LobbyTalkEnd() {
    g_talk = Talk{};
    lobby::RoomEnd();
}

} // namespace coop::link
