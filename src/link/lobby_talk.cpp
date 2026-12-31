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
// (link::TakeOffer), so its world is the host's.
// Said in the game's log: "room: player <s> in from <address>", "room: player <s>
// left (its Bye)", "room: player <s> lost connection (<why>)", "room: this copy left the lobby: its Bye said", "room: the host
// closed the lobby", "room: the host's copy is gone (<why>; quiet <ms> ms, <n> probes)", "room: the host closed the lobby: said
// to <n> joiners"; on
// stderr "link: lobby refused seat <s>: <why>".
// Whose Hello is not the host's gets no seat, in the lobby and in a game under way (s8-seat-asks-hello; DC1 DCO-793): each say carries
// its copy's (session HelloFit), judged before anything of it is taken, and a seat's again each frame. Told so (UnfitRoom), a joiner
// asks the host's Hello again and judges it: it differs, and the join ends with the reason; it does not, and its says go on.
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "coop/link/copies.hpp"
#include "coop/link/hello_ask.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/link/outside_door.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/lobby/room.hpp"
#include "coop/lobby/seat_saves.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/session/hello.hpp"
#include "coop/session/link_watch.hpp"
#include "coop/session/lobby_seats.hpp"
#include "coop/session/lobby_wire.hpp"
#include "coop/split/panes.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/writer.hpp"
#include "coop/core/join_wait.hpp"
#include "coop/core/log_line.hpp"

namespace coop::link {
namespace {

// Frames between a say or a room said again (DC1's 250 ms, kSendEvery, at the world's 30 frames a second): under the session's
// kQuietMs, so a live link is never quiet enough to be probed but by a loss.
constexpr long kSayEvery = 8;
// The lobby's "nothing at all heard" (DC1 coop_lobby_profiles.ipp kSilence, 10 s): a link whose probes went unanswered this
// long is gone (session LinkWatch; the system's word that no one is at its port counts once five questions went unanswered, 10 s too).
constexpr long long kLobbyUnheardMs = 10000;
constexpr long      kRoomSlow = 30;  // frames without the host's first room after which the title's window says it is busy (a live one says it in a frame or two)
constexpr long      kTownAgain = 15; // frames between two looks for a town to start in (a look runs that town's arrival script)
constexpr long      kModsAgain = 30; // frames between two looks at this copy's mods, as the host's (host_listen.cpp HelloFrame)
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
    std::uint64_t                        fit = 0; // this copy's Hello as its says carry it (session HelloFit)
    std::optional<session::Greeting>     again;   // the host says it does not fit: its Hello asked once more
    long                                 again_frames = 0;
    std::uint64_t                        who = 0; // this copy's player (session LobbySay::who)
};
using Seated = session::HostSeat;
using session::kStartSays;
using session::PlaySay; // (HostPlayHeard to HostPlayFrame)
struct Talk {
    Joined                              joiner;
    session::HostSeats                  seats{};
    session::LobbyRoom                  said; // the room last said (a change is said at once)
    long                                frames = 0;
    long                                start_says = 0;
    bool                                begun = false;
    std::vector<PlaySay>                play_heard; // (the host's in a game under way: taken each frame)
    long long                           unfit = 0;  // says from no seat whose copy's Hello is not the host's
    session::PlayedSeats                played{};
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

void SendSay(transport::Endpoint &endpoint, const transport::Address &host, const session::LobbySay &say) {
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    session::WriteLobbySay(w, say);
    Send(endpoint, host, wire::Kind::kLobbySay, w);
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

void SayRoom(transport::Endpoint &endpoint, const session::LobbyRoom &room, const transport::Address &to) {
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    session::WriteLobbyRoom(w, room);
    Send(endpoint, to, wire::Kind::kLobbyRoom, w);
}
// Every seat the player in this one asked for, for others at their PC, is ready: in a game under way they come in together.
bool AskedReady(int seat) {
    return seat < 1 || session::AskedReady(g_talk.seats, lobby::Room().room, g_talk.seats[static_cast<std::size_t>(seat - 1)].who);
}
void SayRoom(transport::Endpoint &endpoint, int seat, const transport::Address &to) {
    session::LobbyRoom room = lobby::RoomFor(seat);
    room.asked = session::Asked(g_talk.seats);
    room.start = room.start && AskedReady(seat);
    SayRoom(endpoint, room, to);
}
// A say from no seat whose copy's Hello is not the host's: told so, nothing of it kept (the log says one in a hundred: anyone may send them).
void SayUnfit(transport::Endpoint &endpoint, const transport::Address &to) {
    if (g_talk.unfit++ % 100 == 0) {
        lobby::SessionLine("room: no seat for " + to.LogText() + ": its Hello is not this game's (" + std::to_string(g_talk.unfit) + " such so far)");
    }
    SayRoom(endpoint, session::UnfitRoom(), to);
}
void SayRoom(transport::Endpoint &endpoint, int seat) {
    SayRoom(endpoint, seat, *g_talk.seats[static_cast<std::size_t>(seat - 1)].at);
}

// The free seats somebody dropped from: a new friend's last.
std::array<bool, kMaxPlayers> KeptSeats() {
    std::array<bool, kMaxPlayers> kept{};
    for (std::size_t s = 0; s < kept.size(); ++s) {
        kept[s] = g_talk.played[s].who != 0 && g_talk.played[s].was.has_value();
    }
    return kept;
}

// A say for a player beside the copy it comes from, a second controller at a joining PC (session AskHeard): its seat, taken, kept or given back, or
// the way to its own copy, for this router. `freed`: how a seat with a copy of its own is let go here.
template <typename Freed>
void AskFor(transport::Endpoint &endpoint, const transport::Address &from, const session::LobbySay &say, Freed freed) {
    int                  seat = 0;
    const session::AskIs is = session::AskHeard(g_talk.seats, g_talk.played, from, say, seat);
    const std::string    who = " for a player beside " + from.LogText();
    if (is == session::AskIs::kNobody) {
        return;
    }
    if (is == session::AskIs::kDoor) { // (at the asker's own address, whatever it says: nobody points this PC at another)
        DoorFor(transport::Address{.ip = from.ip, .port = say.door}, "another player's game at a joining PC asks its way in");
        return;
    }
    if (is == session::AskIs::kGives) {
        lobby::SessionLine("room: seat " + std::to_string(seat) + " given back" + who);
        freed(seat);
        return;
    }
    if (is == session::AskIs::kTakes) {
        int                      had = 0; // (its own seat first, as when its copy asks itself)
        const bool               free = session::SeatHad(g_talk.seats, g_talk.played, lobby::Room().room, say.who, had) == session::HadIs::kFree;
        const std::optional<int> open = !session::FitsHost(HelloFitSaid(), say.fit) ? std::nullopt : free ? std::optional<int>(had) : lobby::RoomSeat(KeptSeats());
        if (!open) {
            return; // (the room it hears has no open seat: it says so there)
        }
        seat = *open;
        g_talk.seats[static_cast<std::size_t>(seat - 1)] = Seated{.fit = say.fit, .who = say.who, .asker = say.asker};
        lobby::SessionLine("room: seat " + std::to_string(seat) + " kept" + who);
        SayRoom(endpoint, session::SeatThere(g_talk.seats, g_talk.played, say.asker), from);
    }
    std::string why;
    if (!lobby::RoomTake(seat, say, &why)) {
        coop::LogLine("link: lobby refused seat %d: %s\n", seat, why.c_str());
    }
}

// Seats kept for players whose asker's copy is gone.
void AskedSeats() {
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (session::AskedSeatOver(g_talk.seats, g_talk.played, s)) {
            lobby::SessionLine("room: seat " + std::to_string(s) + " is free again: nobody asks for it any more");
            lobby::RoomLeave(s, true);
            g_talk.seats[static_cast<std::size_t>(s - 1)] = Seated{};
        }
    }
}

// The session's players: every seat the room gives (RoomSeats) and any seated past them: a seat open at Start is a player not in
// yet, whom a friend may take in the game under way (s8-drop-in; DC1 coop_lobby.hpp LinkSeats: the link's seats, not who sat at
// Start), as a seated one arrives by its offer. Alike on every copy (RoomSeats is the build's, the seats the host's room).
wire::PlayerSet SessionPlayers(const session::LobbyRoom &room) {
    wire::PlayerSet set;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (s <= lobby::RoomSeats() || room.seats[static_cast<std::size_t>(s - 1)].state != session::SeatState::kOpen) {
            set = set.With(wire::PlayerSet::Of(*PlayerNo::FromNumber(s)));
        }
    }
    return set;
}

// The session's link on the lobby's own Endpoint (handed over, never closed between: another copy on the PC could take its
// port then, s7-pt1-crash), this copy playing `seat`; the host's copy (`centre`) links to every seated joiner, a joiner to
// the host's copy alone, for every other player (the star, G2).
// A seat asked for a player beside another's copy is taken and its own copy comes later, as a friend's does: open to the session (`room.asked`).
void Begin(std::unique_ptr<transport::Endpoint> endpoint, int seat, const session::LobbyRoom &room, bool loopback, bool centre) {
    const int port = endpoint->port();
    for (int i = 0; i < kMaxPlayers; ++i) { // (the lobby's watch rows: the link sets its own)
        endpoint->ForgetLink(*PeerIx::FromIndex(i));
    }
    Start start;
    start.own = wire::PlayerSet::Of(*PlayerNo::FromNumber(seat));
    start.session = SessionPlayers(room);
    start.open = wire::PlayerSet();
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const bool taken = room.seats[static_cast<std::size_t>(s - 1)].state != session::SeatState::kOpen && room.asked[static_cast<std::size_t>(s - 1)] == 0;
        start.open = taken ? *start.open : start.open->With(wire::PlayerSet::Of(*PlayerNo::FromNumber(s)));
    }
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
        if (const std::optional<Character> plays = roster::CharacterAnywhere(player); plays && !g_talk.seats[static_cast<std::size_t>(s - 1)].at) {
            lobby::RoomPlays(s, plays->number()); // (they trade in play: the seat is what its player is)
        }
        const session::LobbySeat &seat = lobby::Room().room.seats[static_cast<std::size_t>(s - 1)];
        if (s == lobby::Room().room.yours || g_talk.seats[static_cast<std::size_t>(s - 1)].at ||
            session::SeatHeldFor(g_talk.seats, g_talk.seats[static_cast<std::size_t>(s - 1)].who) == s || lobby::LocalSeatWaits(s)) {
            continue; // (the host's own, a friend's in the lobby now, or a new player's here whose game has not come yet)
        }
        const bool in = roster::In(player), here = InGroup(player);
        // (one in another place: the group's gone rule watches its own members alone)
        const std::optional<PeerIx> route = endpoint.RouteOf(player), link = in && !here && seat.state != session::SeatState::kOpen ? route : std::nullopt;
        const std::string           gone = in && !here && played.again ? "its player's new copy is at the lobby" : link ? played.watch.Frame(endpoint, *link, kLobbyUnheardMs) : "";
        const session::PlayedFrame  is = session::PlayedSeatFrame(played, seat, in, here, !gone.empty(), route ? endpoint.LinkAddress(*route) : std::nullopt);
        if (is == session::PlayedFrame::kBack) {
            lobby::RoomBack(s, *played.was);
        } else if (is == session::PlayedFrame::kFree) {
            lobby::SessionLine("room: player " + std::to_string(s) + "'s seat is free again (" + (in ? gone : "its player is in the session no more") + ")");
            const roster::Entry row = roster::Of(player);
            const bool          quit = row.state == roster::Member::kGone && row.said_quit;
            lobby::RoomLeave(s, session::FreedAsLost(in, quit));
            if (quit) {
                played.who = 0; // (it quit: its seat is nobody's, and it comes by the lobby. DC1 netplay_hold.cpp:130)
            }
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
    if (room.yours >= 1 && room.yours <= kMaxPlayers) { // (a seat past the first on this PC saves as its profile: DCO-292)
        lobby::SeatSavesAre(split::ProfileFolder(room.seats[static_cast<std::size_t>(room.yours - 1)].name));
    }
}

void JoinerTalkTake(std::unique_ptr<transport::Endpoint> endpoint, const transport::Address &host) {
    g_talk = Talk{};
    endpoint->SetLink(HostLink(), host); // (the watch's row: the host's reader thread answers its probes, it answers the host's)
    g_talk.joiner.endpoint = std::move(endpoint);
    g_talk.joiner.host = host;
    if (const std::optional<session::Hello> own = lobby::OwnHello()) { // (whole: its verdict was given by it)
        g_talk.joiner.fit = session::HelloFit(*own);
    }
    g_talk.joiner.who = lobby::OwnWho();
    lobby::RoomOpenJoiner();
    lobby::AskerPortIs(g_talk.joiner.endpoint->port());
}

namespace {

// What this copy says to its host for the players beside it (lobby LocalAsks), in the lobby and in play.
void SayAsks(transport::Endpoint &endpoint, const Joined &j, bool again) {
    for (session::LobbySay &each : lobby::LocalAsks(again)) {
        each.fit = j.fit;
        each.asker = j.who;
        for (int i = each.bye ? kEndSays : 1; i > 0; --i) {
            SendSay(endpoint, j.host, each);
        }
    }
}

// The door of a game this copy started for a player here, from that game, on this PC: on to the host as this copy's word (DC1 DCO-4231).
void DoorHeard(transport::Endpoint &endpoint, const Joined &j, const transport::Received &received) {
    wire::Reader                           reader = received.datagram.payload("lobby say");
    const std::optional<session::LobbySay> say = (received.from.ip >> 24) == 127 ? session::ReadLobbySay(reader) : std::nullopt;
    if (say && say->door != 0 && say->asker == 0) {
        SendSay(endpoint, j.host, {.fit = j.fit, .who = say->who, .asker = j.who, .door = say->door});
    }
}

// The host's Hello, asked again as it says this copy's does not fit, judged anew: true when it differs, and the lobby is over for this copy.
bool JudgedAgain(Joined &j, const transport::Received &received) {
    const std::optional<session::Hello>   mine = j.again ? lobby::OwnHello() : std::nullopt;
    const std::optional<session::Verdict> verdict = mine ? j.again->Judge(received, *mine) : std::nullopt;
    if (!verdict) {
        return false;
    }
    lobby::SessionLine("room: the host's Hello asked again: " + session::VerdictText(*verdict));
    j.again.reset();
    j.fit = session::HelloFit(*mine);
    if (verdict->same()) {
        return false; // (its says go on by this one)
    }
    lobby::HelloRefused(*verdict);
    JoinerOver(j, session::RefusalWords(*verdict));
    return true;
}

} // namespace

void JoinerTalkFrame() {
    Joined &j = g_talk.joiner;
    if (!j.endpoint) {
        return;
    }
    if (lobby::Room().role != lobby::RoomRole::kJoiner) { // this copy left the lobby (its Circle): its Bye, then its Endpoint closes
        session::LobbySay bye = j.said;
        bye.ready = false;
        bye.who = j.who;
        bye.bye = true;
        for (int i = 0; i < kEndSays; ++i) {
            SendSay(*j.endpoint, j.host, bye);
        }
        lobby::SessionLine("room: this copy left the lobby: its Bye said");
        j = Joined{};
        return;
    }
    if (j.frames % kModsAgain == 0 && lobby::GameModsChanged()) {
        if (const std::optional<session::Hello> own = lobby::OwnHello()) {
            j.fit = session::HelloFit(*own);
        }
    }
    if (j.again && j.again_frames++ % HelloAsk::kAskEvery == 0) {
        j.again->Ask(*j.endpoint);
    }
    session::LobbySay mine = lobby::Room().mine;
    mine.fit = j.fit;
    mine.who = j.who;
    const bool again = j.frames++ % kSayEvery == 0;
    if (again || !(mine == j.said)) {
        SendSay(*j.endpoint, j.host, mine);
        j.said = mine;
    }
    SayAsks(*j.endpoint, j, again); // (the players beside this copy's whose own are not there yet)
    while (std::optional<transport::Received> received = j.endpoint->Receive()) {
        if (received->datagram.header().kind == wire::Kind::kHelloAnswer) {
            if (JudgedAgain(j, *received)) {
                return;
            }
            continue;
        }
        if (received->datagram.header().kind == wire::Kind::kLobbySay) {
            DoorHeard(*j.endpoint, j, *received);
            continue;
        }
        if (received->datagram.header().kind != wire::Kind::kLobbyRoom || !(received->from == j.host)) {
            continue;
        }
        wire::Reader                           reader = received->datagram.payload("lobby room");
        const std::optional<session::LobbyRoom> room = session::ReadLobbyRoom(reader);
        if (!room) {
            continue;
        }
        if (room->closed) { // the host left its lobby (DC1 kTableClosed)
            lobby::SessionLine("room: the host closed the lobby");
            JoinerOver(j, "The host closed the lobby.");
            return;
        }
        if (room->unfit) { // (said again to each say until the Hello's answer is judged: one ask at a time)
            if (!j.again) {
                j.again.emplace(j.host, transport::NewSession()); // (a random number, never 0: its nonce)
                j.again_frames = 0;
            }
            continue;
        }
        lobby::RoomHeard(*room);
        if (room->start && room->yours != 0) {
            std::unique_ptr<transport::Endpoint> endpoint = std::move(j.endpoint);
            j = Joined{.host = j.host, .fit = j.fit, .who = j.who};
            Begin(std::move(endpoint), room->yours, *room, (j.host.ip >> 24) == 127, false);
            if (lobby::RoomBegun()) { // (the host started: the games of the others here start now, and come into it: DC1 HandOffGuestLocals)
                lobby::LocalStart();
            }
            return;
        }
    }
    if (lobby::Room().heard == 0 && !j.again && j.frames == kRoomSlow) { // (its reader thread answers, its game gives no seat yet: a movie, a load)
        lobby::SessionLine("room: no seat from the host yet: it is busy");
        lobby::JoinWaits();
    }
    // the host's link: quiet, probed; gone by the system's word or kLobbyUnheardMs of nothing (DC1 kSilence)
    if (const std::string gone = j.watch.Frame(*j.endpoint, HostLink(), kLobbyUnheardMs); !gone.empty()) {
        lobby::SessionLine("room: the host's copy is gone (" + gone + "; quiet " + std::to_string(j.watch.quiet_ms()) + " ms, " +
                           std::to_string(j.watch.probes()) + " probes)");
        JoinerOver(j, "The host's connection was lost.");
    }
}

std::optional<transport::Address> JoinedHost() {
    const Joined &j = g_talk.joiner;
    const bool    seated = j.endpoint && lobby::Room().role == lobby::RoomRole::kJoiner && lobby::Room().room.yours != 0;
    return seated ? std::optional<transport::Address>(j.host) : std::nullopt;
}

std::unique_ptr<transport::Endpoint> HostTalkFrame(std::unique_ptr<transport::Endpoint> endpoint) {
    const long now = ++g_talk.frames;
    endpoint->TakesFriends(lobby::Room().role == lobby::RoomRole::kHost);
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
        if (say->asker != 0) {
            AskFor(*endpoint, received->from, *say, [&](int seat) { SeatFreed(*endpoint, seat, false); });
            continue;
        }
        int seat = 0;
        for (int s = 1; s <= kMaxPlayers; ++s) { // (the host's own seat has no address: skipped by `at`)
            seat = g_talk.seats[static_cast<std::size_t>(s - 1)].at == received->from ? s : seat;
        }
        const session::SayIs is = session::SayHeard(g_talk.seats, seat, *say, HelloFitSaid());
        if (is == session::SayIs::kNobody) {
            continue; // (a Bye's others, after its seat was freed)
        }
        if (is == session::SayIs::kUnfit) {
            SayUnfit(*endpoint, received->from);
            continue;
        }
        if (say->bye) { // its leave (DC1 kBye): its seat freed at once
            lobby::SessionLine("room: player " + std::to_string(seat) + " left (its Bye)");
            SeatFreed(*endpoint, seat, false);
            continue;
        }
        if (is == session::SayIs::kSeats && !session::FitsHost(HelloFitSaid(), say->fit)) {
            continue; // (its seat is freed below)
        }
        if (is == session::SayIs::kAsks) {
            // (a player who sat down here, or at a joining PC: the seat waits for its game)
            const std::optional<int> held = lobby::LocalSeatFor(say->who);
            const int                asked = session::SeatHeldFor(g_talk.seats, say->who);
            const std::optional<int> open = held ? held : asked != 0 ? std::optional<int>(asked) : lobby::RoomSeat();
            if (!open) {
                SayRoom(*endpoint, 0, received->from);
                continue;
            }
            seat = *open;
            Seated &seated = g_talk.seats[static_cast<std::size_t>(seat - 1)];
            seated.at = received->from;
            seated.fit = say->fit;
            seated.who = say->who;
            endpoint->SetLink(SeatLink(seat), received->from); // (the watch's row: its reader thread answers the joiner's probes)
            lobby::SessionLine("room: player " + std::to_string(seat) + " in from " + received->from.LogText());
            if (held) {
                lobby::LocalSeatCame(seat);
            }
        }
        std::string why;
        if (!lobby::RoomTake(seat, *say, &why)) {
            coop::LogLine("link: lobby refused seat %d: %s\n", seat, why.c_str());
        }
    }
    AskedSeats();
    for (int s = 1; s <= kMaxPlayers; ++s) { // each seat's link: quiet, probed; gone by the system's word or kLobbyUnheardMs (DC1 kSilence)
        Seated &seated = g_talk.seats[static_cast<std::size_t>(s - 1)];
        if (!seated.at) { // (the host's own seat has no address)
            continue;
        }
        if (!session::FitsHost(HelloFitSaid(), seated.fit)) { // (either copy's mods changed since it sat down: DC1 SeatRefused)
            lobby::SessionLine("room: player " + std::to_string(s) + "'s Hello is this game's no more: its seat freed");
            SayRoom(*endpoint, session::UnfitRoom(), *seated.at);
            SeatFreed(*endpoint, s, false);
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
        session::LobbyRoom begun = room;
        begun.asked = session::Asked(g_talk.seats);
        Begin(std::move(endpoint), room.yours, begun, lobby::HostLoopback(), true);
        return nullptr;
    }
    return endpoint;
}

void HostTalkClose(transport::Endpoint &endpoint) {
    int told = 0;
    if (!g_talk.begun) {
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
    if (lobby::Room().role != lobby::RoomRole::kHost || !lobby::RoomBegun()) {
        return;
    }
    wire::Reader                           reader = received.datagram.payload("lobby say");
    const std::optional<session::LobbySay> say = session::ReadLobbySay(reader);
    if (say) {
        session::KeepSay(g_talk.play_heard, received.from, *say, HelloFitSaid());
    }
}

void JoinerPlayHeard(transport::Endpoint &endpoint, const transport::Received &received) {
    const Joined &j = g_talk.joiner;
    if (lobby::Room().role != lobby::RoomRole::kJoiner || !lobby::RoomBegun()) {
        return;
    }
    if (received.datagram.header().kind == wire::Kind::kLobbySay) {
        DoorHeard(endpoint, j, received);
        return;
    }
    wire::Reader                     reader = received.datagram.payload("lobby room");
    std::optional<session::LobbyRoom> room = received.from == j.host ? session::ReadLobbyRoom(reader) : std::nullopt;
    if (room && room->yours == lobby::Room().room.yours) { // (its own seat's: never a word that is about no seat)
        room->start = true; // (it began: a seat's own start is the lobby's word)
        room->waits = JoinWait::kNone;
        lobby::RoomHeard(*room);
    }
}

void JoinerPlayFrame(transport::Endpoint &endpoint) {
    Joined &j = g_talk.joiner;
    if (lobby::Room().role != lobby::RoomRole::kJoiner || !lobby::RoomBegun()) {
        return;
    }
    j.fit = HelloFitSaid() != 0 ? HelloFitSaid() : j.fit; // (its mods and settings as they are now)
    SayAsks(endpoint, j, j.frames++ % kSayEvery == 0);
}

void HostPlayFrame(transport::Endpoint &endpoint) {
    // (another player's copy takes nobody in: a friend who asked it by mistake hears nothing from it, and is told so in kLobbyUnheardMs)
    endpoint.TakesFriends(lobby::Room().role == lobby::RoomRole::kHost && lobby::RoomBegun());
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
        lobby::RoomWaits(seat, JoinWait::kNone);
        seated = Seated{};
    };
    std::vector<PlaySay> heard;
    heard.swap(g_talk.play_heard);
    for (const PlaySay &each : heard) {
        if (each.say.asker != 0) {
            AskFor(endpoint, each.from, each.say, [&](int asked) {
                if (g_talk.seats[static_cast<std::size_t>(asked - 1)].row) {
                    freed(asked, false);
                    return;
                }
                lobby::RoomLeave(asked, false);
                g_talk.seats[static_cast<std::size_t>(asked - 1)] = Seated{};
            });
            const int asker = session::SeatThere(g_talk.seats, g_talk.played, each.say.asker);
            if (each.say.door == 0 && session::SpeaksFrom(g_talk.seats, g_talk.played, asker, each.from)) {
                SayRoom(endpoint, asker, each.from); // (a player's in the session hears the room by its asks alone)
            }
            continue;
        }
        int seat = session::SeatAt(g_talk.seats, each.from);
        const session::SayIs asks = session::SayHeard(g_talk.seats, seat, each.say, HelloFitSaid());
        if (asks == session::SayIs::kNobody) {
            continue;
        }
        if (asks == session::SayIs::kUnfit) {
            SayUnfit(endpoint, each.from);
            continue;
        }
        if (seat != 0) {
            if (!each.say.bye && !session::FitsHost(HelloFitSaid(), each.say.fit)) {
                continue; // (its seat is freed below, unless its player is in the session)
            }
            const PlayerNo         player = *PlayerNo::FromNumber(seat);
            const std::string      who = "room: player " + std::to_string(seat);
            const session::LobbySay said = session::GivenBack(g_talk.seats[static_cast<std::size_t>(seat - 1)], each.say);
            const session::SeatSay is = session::SeatHeard(g_talk.seats[static_cast<std::size_t>(seat - 1)], said, ArriverIn(player),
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
            const std::optional<int> held = row ? lobby::LocalSeatFor(each.say.who) : std::nullopt; // (as before Start)
            const int                asked = row ? session::SeatHeldFor(g_talk.seats, each.say.who) : 0;
            int                      had = 0;
            const session::HadIs     back = row && !held && asked == 0 ? session::SeatHad(g_talk.seats, g_talk.played, lobby::Room().room, each.say.who, had) : session::HadIs::kNone;
            const bool twin = had != 0 && session::AnotherPc(g_talk.played[static_cast<std::size_t>(had - 1)], each.from, HeardLately(*PlayerNo::FromNumber(had))); // (a save folder copied to a second PC, both here: another friend. DC1 coop_lobby_step.ipp:458)
            if (back == session::HadIs::kHeld && !twin) { // (its game closed a moment ago: its seat is free in a frame or two)
                if (!std::exchange(g_talk.played[static_cast<std::size_t>(had - 1)].again, true)) {
                    lobby::SessionLine("room: player " + std::to_string(had) + "'s player asks for a seat with a new copy: the one that played is over");
                }
                ArriverAgain(*PlayerNo::FromNumber(had));
                continue;
            }
            const std::optional<int> open = held ? held : asked != 0 ? std::optional<int>(asked) : back == session::HadIs::kFree ? std::optional<int>(had)
                                            : row ? lobby::RoomSeat(KeptSeats()) : std::nullopt;
            if (!open) {
                SayRoom(endpoint, 0, each.from);
                continue;
            }
            seat = *open;
            Seated &seated = g_talk.seats[static_cast<std::size_t>(seat - 1)];
            seated = Seated{.asker = seated.asker};
            seated.at = each.from;
            seated.fit = each.say.fit;
            seated.who = each.say.who;
            seated.row = row;
            if (!endpoint.LinkAddress(*row)) {
                endpoint.SetLink(*row, each.from); // (the watch's row: this reader thread answers the friend's probes)
            }
            lobby::SessionLine("room: player " + std::to_string(seat) + " in from " + each.from.LogText() + ", in the game under way");
            if (held) {
                lobby::LocalSeatCame(seat);
            }
            if (back == session::HadIs::kFree) { // (its seat as it was: ready, unless its hero is another's by now)
                const session::LobbySeat was = *g_talk.played[static_cast<std::size_t>(seat - 1)].was;
                seated.given = was;
                seated.back = true;
                lobby::RoomBack(seat, session::LobbySeat{session::SeatState::kChoosing, was.name, -1, was.hero});
            }
        }
        const session::LobbySay say = session::GivenBack(g_talk.seats[static_cast<std::size_t>(seat - 1)], each.say);
        std::string             why;
        if (!lobby::RoomTake(seat, say, &why)) {
            g_talk.seats[static_cast<std::size_t>(seat - 1)].given.reset(); // (it chooses, as any friend)
            coop::LogLine("link: lobby refused seat %d: %s\n", seat, why.c_str());
        }
    }
    AskedSeats();
    for (int s = 1; s <= kMaxPlayers; ++s) {
        Seated &seated = g_talk.seats[static_cast<std::size_t>(s - 1)];
        if (!seated.row || !seated.at) {
            continue;
        }
        const PlayerNo           player = *PlayerNo::FromNumber(s);
        const transport::Address at = *seated.at;
        if (!ArriverIn(player) && !session::FitsHost(HelloFitSaid(), seated.fit)) { // (as in the lobby; in the session it is a seat of the room no more)
            lobby::SessionLine("room: player " + std::to_string(s) + "'s Hello is this game's no more: its seat freed, in the game under way");
            SayRoom(endpoint, session::UnfitRoom(), at);
            freed(s, false);
            continue;
        }
        const session::LobbySeat taken = lobby::Room().room.seats[static_cast<std::size_t>(s - 1)];
        const bool               started = seated.start_says >= 0;
        session::SeatFacts       facts{.in = ArriverIn(player), .plays = PlaysOrOffered(player), .ready = taken.state == session::SeatState::kReady && AskedReady(s)};
        const std::string        gone = started && (facts.in || seated.start_says < kStartSays) ? "" : seated.watch.Frame(endpoint, *seated.row, kLobbyUnheardMs);
        // Where it starts: a town the game names, never a guess. None now: its start waits, and why is said to it.
        const bool       looks = !started && facts.ready && (seated.waits == JoinWait::kNone || now % kTownAgain == 0);
        const TownToJoin town = looks ? JoinTown() : TownToJoin{.waits = seated.waits};
        facts.gone = !gone.empty();
        facts.town = town.map >= 0 || (looks && town.waits == JoinWait::kScene && SceneTakesFriends()); // (or into the scene that runs, where it is)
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
            lobby::RoomWaits(s, JoinWait::kNone);
            lobby::RoomBack(s, *seated.handed_back);
            g_talk.played[static_cast<std::size_t>(s - 1)].was.reset(); // (on its way in, as from its start: PlayedSeats)
            session::SeatPlays(seated, g_talk.played[static_cast<std::size_t>(s - 1)]);
            break;
        case session::SeatFrame::kWaits:
            lobby::RoomWaits(s, town.waits);
            if (std::exchange(seated.waits, town.waits) != town.waits) {
                lobby::SessionLine("room: player " + std::to_string(s) + " is ready and waits: " + std::string(JoinWaitLineOf(town.waits).log));
                SayRoom(endpoint, s);
            } else if (now % kSayEvery == 0) {
                SayRoom(endpoint, s);
            }
            break;
        case session::SeatFrame::kComes: { // ready: the session's player now, by its offer (the one way in)
            lobby::RoomWaits(s, JoinWait::kNone);
            if (!SessionLink(*seated.row)) {
                endpoint.ForgetLink(*seated.row); // (its watch's row: the link's own row is the session's next, one row an address)
            }
            std::string why;
            if (!TakeArriver(player, at, Character::FromNumber(taken.hero), taken.name, town.map, seated.back, &why)) {
                lobby::SessionLine("room: player " + std::to_string(s) + " cannot come into the game under way: " + why);
                SayRoom(endpoint, 0, at);
                freed(s, false);
                break;
            }
            g_talk.played[static_cast<std::size_t>(s - 1)] = {};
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
    if (lobby::Join().stage == lobby::JoinStage::kSame) {
        lobby::EndJoin(); // (the join that began it is over with it: a split screen's pane is free to follow the first pane again)
    }
    ForgetProfiles(); // (the start's names for the bags: DC1 ProfileBagsSeatsClear)
    g_talk = Talk{};
}

bool LobbyBegun() {
    return g_talk.begun;
}

void LobbyTalkEnd() {
    g_talk = Talk{};
    lobby::RoomEnd();
}

} // namespace coop::link
