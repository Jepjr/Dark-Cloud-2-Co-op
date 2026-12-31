// lobby_seats.hpp: the host's lobby seats once its game is under way (s14-start-seat; design-principles B3, C5). Jep, 2026-12-22.
// Which seat an address holds, what a joiner's say is answered with, and when a seat is let go to the session. One rule for a
// friend who sat in the room at Start and one who came in later (s8-drop-in): its Start is said kStartSays times; the seat is the
// lobby's until its player is in the session. Till then a Ready heard after them has its Start said again (it was lost, or the Ready
// is an old one: a friend who has begun passes the Start over); one who chooses again (its game started anew) has the seat as before its
// Start; and one who leaves the lobby, or whose copy is gone, has it freed. DC1's answer: coop_lobby_step.ipp SeatFreed (a seat is
// freed however its friend came).
// Who gets a seat at all is here too (SayHeard; s8-seat-asks-hello): a copy whose Hello is the host's, in the lobby and in a game under way.
// Game-free: the link's lobby talk (src\link\lobby_talk.cpp) drives it. Selftest case seats.
#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

#include "coop/core/join_wait.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/link_watch.hpp"
#include "coop/session/lobby_wire.hpp"
#include "coop/transport/socket.hpp"

namespace coop::session {

// Frames Start is said before the host opens its link, and to one friend in the game under way: a lost room is said again.
inline constexpr long kStartSays = 10;

struct HostSeat {
    std::optional<transport::Address> at;
    LinkWatch                         watch;
    std::uint64_t                     fit = 0; // its last say's (HelloFit): judged again each frame, as the host's own may change
    std::uint64_t                     who = 0;    // its player (LobbySay::who)
    std::uint64_t                     asker = 0;  // the player whose copy asked for the seat (0: its own did)
    long                              unsaid = 0; // frames since that copy asked for it last, its own copy not there yet
    // In a game under way: the link row its watch probes by (the table's free rows from its top: the session's own rows are taken
    // from its foot, link TakeArriver), and the times Start was said to it once it is the session's (-1: it is not;
    // kStartSays: all said, its player not in yet).
    std::optional<PeerIx> row;
    long                  start_says = -1;
    JoinWait              waits = JoinWait::kNone; // ready, and no town to start in yet: why
    // Its choice as it was at its Start, on a seat handed back to the lobby after it (SeatSay::kBack) and on no other: the one reason to let
    // the seat go as its player plays after all. What the session holds of the player is none: an offer outlives a friend whose game died.
    std::optional<LobbySeat> handed_back;
    // The choice it had in this game, given back as its player came again (GivenBack): its own till that player's copy says Ready itself.
    std::optional<LobbySeat> given;
    bool                     back = false; // ... and that it is that player: its earlier copy was gone (SeatHad)
};
using HostSeats = std::array<HostSeat, kMaxPlayers>;

// A taken seat in a game under way: its choice once its player is in the session, kept should its copy come back by itself after the seat was
// freed, and the watch on the link of one in another place (the group's gone rule watches its own members alone).
struct PlayedSeat {
    std::optional<LobbySeat> was;
    LinkWatch                watch;
    // Its player and their copy's address as its link has it now (PlayedSeatFrame): that copy may ask for a player beside it in play too.
    std::uint64_t                     who = 0;
    std::optional<transport::Address> at;
    bool                              again = false; // that player asks the lobby for a seat: the copy that played is over, whatever its link says
};
using PlayedSeats = std::array<PlayedSeat, kMaxPlayers>;

// The seat an address holds in the game under way (its link row set), 0 for none.
inline int SeatAt(const HostSeats &seats, const transport::Address &from) {
    int seat = 0;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const HostSeat &one = seats[static_cast<std::size_t>(s - 1)];
        seat = one.row && one.at == from ? s : seat;
    }
    return seat;
}

// The seat asked for a player whose own copy is not there yet, 0 for none: that copy takes it whatever its address, which the seat has from then on
// (DC1 DCO-4225: never the asker's address).
inline int SeatHeldFor(const HostSeats &seats, std::uint64_t who) {
    int seat = 0;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const HostSeat &one = seats[static_cast<std::size_t>(s - 1)];
        seat = who != 0 && one.who == who && !one.at ? s : seat;
    }
    return seat;
}

// The seat a player had in this game, by its number: free since its copy was gone (kFree), or its earlier copy's still, not found gone yet
// (kHeld); 0 for none. DC1 coop_lobby_messages.ipp HostReceive (g_gone_seats, by the player's id: its seat as it was, no card).
enum class HadIs { kNone, kFree, kHeld };
inline HadIs SeatHad(const HostSeats &seats, const PlayedSeats &played, const LobbyRoom &room, std::uint64_t who, int &seat) {
    HadIs is = HadIs::kNone;
    for (int s = 1; s <= kMaxPlayers && who != 0 && is != HadIs::kFree; ++s) {
        const auto        i = static_cast<std::size_t>(s - 1);
        const PlayedSeat &one = played[i];
        if (one.who != who || !one.was || seats[i].at || seats[i].asker != 0) {
            continue; // (another's by now, or never played in)
        }
        seat = s;
        is = room.seats[i].state == SeatState::kOpen ? HadIs::kFree : HadIs::kHeld;
    }
    return is;
}

// Whether a say with the number of a player whose copy plays is another PC's, the save folder copied to it: that copy is still heard (`heard`), and the say
// does not come from it. The number alone is proof for everyone else (DC1 coop_lobby_messages.ipp JoinSeat, SeatOf): a game started again speaks from
// another port, by another way through its router or from another network, and its first copy is heard no more.
inline bool AnotherPc(const PlayedSeat &played, const transport::Address &from, bool heard) {
    return heard && played.at != from;
}

// What the host takes of a say: the choice given back stands for that player's own, which its new copy has not heard of yet, till it says Ready.
inline LobbySay GivenBack(HostSeat &seat, LobbySay say) {
    if (!seat.given || say.bye) {
        return say;
    }
    if (say.ready) {
        seat.given.reset();
        return say;
    }
    say.profile = seat.given->name;
    say.new_profile = false;
    say.hero = seat.given->hero;
    say.ready = true;
    return say;
}

// The seat of a player whose own copy is there, in the lobby or in the session, 0 for none; and whether that copy is at `from`.
inline int SeatThere(const HostSeats &seats, const PlayedSeats &played, std::uint64_t who) {
    int seat = 0;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        const HostSeat   &one = seats[static_cast<std::size_t>(s - 1)];
        const PlayedSeat &plays = played[static_cast<std::size_t>(s - 1)];
        seat = who != 0 && ((one.who == who && one.at) || (plays.who == who && plays.at)) ? s : seat;
    }
    return seat;
}
inline bool SpeaksFrom(const HostSeats &seats, const PlayedSeats &played, int seat, const transport::Address &from) {
    const auto s = static_cast<std::size_t>(seat - 1);
    return seat != 0 && (seats[s].at == from || played[s].at == from);
}

// A say of one copy for another player beside it (LobbySay::asker).
enum class AskIs {
    kNobody, // not from a seated copy, or for one who has a seat of its own by now: nothing of it is taken
    kTakes,  // it wants a seat
    kSeats,  // the seat it asked for: kept for it, its choice taken
    kGives,  // it gives that seat back
    kDoor,   // the way to that player's own copy: punched towards (punch_list.hpp), no seat asked for
};
inline AskIs AskHeard(HostSeats &seats, const PlayedSeats &played, const transport::Address &from, const LobbySay &say, int &seat) {
    const int asker = SeatThere(seats, played, say.asker), there = SeatThere(seats, played, say.who);
    seat = there != 0 ? there : SeatHeldFor(seats, say.who);
    if (!SpeaksFrom(seats, played, asker, from)) {
        return AskIs::kNobody;
    }
    if (say.door != 0) {
        return AskIs::kDoor;
    }
    if (say.who == 0 || (seat != 0 && seats[static_cast<std::size_t>(seat - 1)].asker != say.asker)) {
        return AskIs::kNobody;
    }
    if (say.bye) {
        return seat != 0 ? AskIs::kGives : AskIs::kNobody;
    }
    if (seat != 0 && there == 0) {
        seats[static_cast<std::size_t>(seat - 1)].unsaid = 0;
    }
    return there != 0 ? AskIs::kNobody : seat != 0 ? AskIs::kSeats : AskIs::kTakes;
}

// A frame of a seat asked for whose player's own copy is not there: true as it is free again, the asker's copy gone or silent about it for thirty
// seconds (DC1's 3 kSilence for a seat that awaits its copy: the asker says nothing while it loads). Said again and again it is nobody else's
// meanwhile (DC1 DCO-4227).
inline constexpr long kAskUnsaid = 900;
inline bool AskedSeatOver(HostSeats &seats, const PlayedSeats &played, int seat) {
    HostSeat &one = seats[static_cast<std::size_t>(seat - 1)];
    return one.who != 0 && one.asker != 0 && !one.at && (SeatThere(seats, played, one.asker) == 0 || ++one.unsaid > kAskUnsaid);
}

// The seats asked for whose players' own copies are not there yet, as each seated reader's room says them: who asked knows its own by their numbers,
// and at Start every copy knows by them who comes later (link Begin).
inline std::array<std::uint64_t, kMaxPlayers> Asked(const HostSeats &seats) {
    std::array<std::uint64_t, kMaxPlayers> asked{};
    for (std::size_t s = 0; s < seats.size(); ++s) {
        asked[s] = seats[s].asker != 0 && !seats[s].at ? seats[s].who : 0;
    }
    return asked;
}

// Whether every player `who` asked a seat for is ready, their own copies not there yet.
inline bool AskedReady(const HostSeats &seats, const LobbyRoom &room, std::uint64_t who) {
    bool ready = true;
    for (std::size_t s = 0; s < seats.size(); ++s) {
        ready = ready && (who == 0 || seats[s].asker != who || seats[s].at || room.seats[s].state == SeatState::kReady);
    }
    return ready;
}

// Whether a copy's Hello fits the host's own, each as its HelloFit.
inline bool FitsHost(std::uint64_t host, std::uint64_t fit) {
    return host != 0 && host == fit;
}

enum class SayIs {
    kSeats,  // from a seat's address: that seat's
    kAsks,   // from no seat, its copy's Hello the host's: it asks for one
    kUnfit,  // from no seat, its copy's Hello another or none: no seat and no profile, told so (UnfitRoom)
    kNobody, // a Bye from no seat
};

// A say as the host hears it, before anything of it is taken. `seat`: the seat its address holds, 0 none (its fit is kept there).
inline SayIs SayHeard(HostSeats &seats, int seat, const LobbySay &say, std::uint64_t host) {
    if (seat != 0) {
        seats[static_cast<std::size_t>(seat - 1)].fit = say.fit;
        return SayIs::kSeats;
    }
    return say.bye ? SayIs::kNobody : FitsHost(host, say.fit) ? SayIs::kAsks : SayIs::kUnfit;
}

// A friend's say in a game under way, as the lockstep read it, till the frame's talk takes it.
struct PlaySay {
    transport::Address from;
    LobbySay           say;
};

// A say heard, kept for the frame's talk. The host's game thread may stand in a movie or a load meanwhile, so the newest of an address stands
// for the one before it when both choose, both are ready or both leave: a friend who knocked all through and left has its Bye here. At most
// kSaysMost of those whose Hello is the host's, and beside them one for each player of the others: they crowd out no friend.
inline constexpr std::size_t kSaysMost = 8u * kMaxPlayers;
inline void KeepSay(std::vector<PlaySay> &heard, const transport::Address &from, const LobbySay &say, std::uint64_t host) {
    const auto fits = [host](const LobbySay &one) { return FitsHost(host, one.fit); };
    const auto last = std::find_if(heard.rbegin(), heard.rend(), [&](const PlaySay &one) { return one.from == from && one.say.who == say.who; });
    if (last != heard.rend() && last->say.bye == say.bye && last->say.ready == say.ready && last->say.door == say.door && fits(last->say) == fits(say)) {
        last->say = say;
        return;
    }
    const auto alike = std::ranges::count_if(heard, [&](const PlaySay &one) { return fits(one.say) == fits(say); });
    if (static_cast<std::size_t>(alike) < (fits(say) ? kSaysMost : static_cast<std::size_t>(kMaxPlayers))) {
        heard.push_back(PlaySay{from, say});
    }
}

// The answer to one whose Hello is not the host's: it asks the Hello again and tells its player why (link JoinerTalkFrame).
inline LobbyRoom UnfitRoom() {
    LobbyRoom room;
    room.unfit = true;
    return room;
}

// At the host's Start: a friend who sat here has had its Start said, as one who came in later has; `row`: its link row in the
// session.
inline void SatAtStart(HostSeat &seat, PeerIx row) {
    seat.row = row;
    seat.start_says = kStartSays;
    seat.watch = LinkWatch{}; // (another link row's from here)
}

enum class SeatSay {
    kTake,   // the lobby's own: its choice is taken
    kPassed, // one of its last from before its Start, or its player is in
    kStartAgain, // Ready, every Start said: its Start is said anew. A late Ready is no proof that it is in the lobby yet, and none is needed
    kBack,   // choosing, every Start said: its game was started anew. The seat is the lobby's again: the session lets go of who was to come
             // (link ArriverGone), its choice is taken, and it comes in by the one way (an old say, its player in after all: PlaysAfterAll)
    kLeaves, // its Bye: the seat is freed, and the session lets go of who was to come
};

// A say from the address that holds the seat, `taken` its choice so far. `in`: its player is in the session, or its coming in is said already.
inline SeatSay SeatHeard(HostSeat &seat, const LobbySay &say, bool in, const LobbySeat &taken) {
    if (seat.start_says >= 0 && in) {
        return SeatSay::kPassed;
    }
    if (say.bye) {
        return SeatSay::kLeaves;
    }
    if (seat.start_says < 0) {
        return SeatSay::kTake;
    }
    if (seat.start_says < kStartSays) {
        return SeatSay::kPassed;
    }
    if (say.ready) {
        seat.start_says = 0;
        return SeatSay::kStartAgain;
    }
    seat.start_says = -1;
    seat.waits = JoinWait::kNone;
    seat.handed_back = taken;
    return SeatSay::kBack;
}

enum class SeatFrame {
    kNothing,  // its Start is said, its player on the way in, or let go to the session just now
    kSayRoom,  // the room with its Start is said to it now
    kChooses,  // the lobby's, its friend choosing
    kWaits,    // ready, and no town to start in now
    kComes,    // ready: it comes in by the one way (link TakeArriver, then SeatComes)
    kAfterAll, // handed back to the lobby, and its player plays: let go with its choice as at its Start (handed_back)
    kLost,     // its copy is gone: the seat is freed, and once its Start was said the session lets go of who was to come
};

// What the link knows of a seat at a frame.
struct SeatFacts {
    bool in = false;    // its player is in the session, or its coming in is said already (link ArriverIn)
    bool plays = false; // it is in this copy's group, or an offer is made to it (link PlaysOrOffered)
    bool gone = false;  // its link's watch says its copy is gone
    bool ready = false; // its choice is Ready
    bool town = false;  // there is a town to start it in now
};

// Its player is the session's from here: the seat is let go, who has it and where kept.
inline void SeatPlays(HostSeat &seat, PlayedSeat &played) {
    played.who = seat.who;
    played.at = seat.at;
    played.again = false;
    seat = HostSeat{};
}

// A frame of a seat that has an address: kept, let go to the session, or freed. The link does what the answer says and decides nothing.
inline SeatFrame SeatPlayFrame(HostSeat &seat, PlayedSeat &played, const SeatFacts &is) {
    if (seat.start_says >= 0) {
        if (seat.start_says < kStartSays) {
            ++seat.start_says;
            return SeatFrame::kSayRoom;
        }
        if (is.in) {
            SeatPlays(seat, played);
            return SeatFrame::kNothing;
        }
        return is.gone ? SeatFrame::kLost : SeatFrame::kNothing;
    }
    if (seat.handed_back && is.plays) {
        return SeatFrame::kAfterAll;
    }
    return is.gone ? SeatFrame::kLost : !is.ready ? SeatFrame::kChooses : is.town ? SeatFrame::kComes : SeatFrame::kWaits;
}

// The session has taken its player as one who comes in (link TakeArriver), by its link row `row`: its Start is said from here.
inline void SeatComes(HostSeat &seat, std::optional<PeerIx> row) {
    seat.start_says = 0;
    seat.row = row;
    seat.watch = LinkWatch{};
    seat.waits = JoinWait::kNone;
    seat.handed_back.reset();
}

// A seat with an address is freed: its choice as at its Start is kept, should its copy come in by itself after all (PlayedSeatFrame), whether
// the seat is the session's yet or was handed back. Its answer: whether the session has to let go of who was to come (link ArriverGone).
inline bool SeatFreed(const HostSeat &seat, PlayedSeat &played, const LobbySeat &taken) {
    if (seat.start_says >= 0) {
        played.was = taken;
        played.who = seat.who; // (on its way in as its copy went: its seat all the same)
        return true;
    }
    if (seat.handed_back) { // (the session let go of it as it was handed back)
        played.was = seat.handed_back;
    }
    return false;
}

enum class PlayedFrame {
    kNothing,
    kBack, // its player's copy came back by itself, its seat freed: the seat its own again (played.was)
    kFree, // its player is in the session no more, or its copy is gone while it was in another place: the seat is free
};

// What the host's note says of a seat freed in play: "<Name> lost connection.", or "<Name> left." of one who quit the game by its menu.
inline bool FreedAsLost(bool in, bool said_quit) {
    return in || !said_quit;
}

// A frame of a seat no friend in the lobby holds. `in`: its player is in the session; `here`: in this copy's group; `gone`: the watch on one
// in another place says its copy is gone; `at`: the address its link has now. (Before, the one it had in the lobby: a friend whose router gave another in
// play, and whose game then crashed, came back from the new one, was taken for another PC and told that the game is full.)
inline PlayedFrame PlayedSeatFrame(PlayedSeat &played, const LobbySeat &seat, bool in, bool here, bool gone, const std::optional<transport::Address> &at = std::nullopt) {
    played.at = in && at ? at : played.at;
    if (seat.state == SeatState::kOpen) {
        return played.was && here ? PlayedFrame::kBack : PlayedFrame::kNothing;
    }
    if (!in && !played.was) {
        return PlayedFrame::kNothing; // (seated, its player on its way in)
    }
    played.was = seat;
    return !in || gone ? PlayedFrame::kFree : PlayedFrame::kNothing;
}

} // namespace coop::session
