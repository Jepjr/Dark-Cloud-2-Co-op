// delay.hpp: the input delay that follows each player's longest trip (s7-input-delay; DC1 DCO-345, 346, 432 ported: DC1's
// netplay_commands.ipp AdaptDelay, netplay_wire.cpp SlackKeep, SlackOf, SlackTake, SlackSay, QuietSay, its round trip by
// echo, netplay.cpp RttStallMs). Jep, 2026-12-14. The rule, one for every player:
//   - each frame message says its sender's next (DC1's send tick), whether that copy plays live (its own input counting, with its
//     group: not catching up, not held), and the longest trip it saw of each player's messages in the last one to two seconds: a
//     message sent at its sender's next S and read by this copy before it takes frame R (the first read of its wait) took R - S
//     frames, one more when this copy already waited on it (a stall). Only the first message of each next counts (a resend of the
//     same next is the same trip), and none while either copy is not live or within a quiet (below);
//   - each copy's delay is the longest trip any other copy tells of its messages, never under the round trip's half, never over
//     the round trip's half and a frame (DC1 DCO-432: a trip counts the copies' pace too; a slower copy's partner waits on it
//     each frame, a trip of the delay and one, and a delay that followed it grew with no end), a frame at least; before any trip
//     is told, the round trip's half and a frame to spare, never under the session's setting (DC1's least delay); before any
//     round trip, the setting. It grows a frame at a time, each frame it wants more, and shrinks a frame after a second of
//     wanting less (a quarter second while it is more than DC1's four ticks over);
//   - a trip seen is taken less the lead the other copy says this copy holds over it (DC2's, s7-input-delay; the twin
//     trip-lead-counted: whole, as DC1). DC2's pace rule (pace.hpp, DC1's rephase) moves a copy that waits until its frames
//     start just past the inputs it waits for: the copy that leads reads each message of the copy it leads that copy's delay
//     after it was sent, whatever the link, and tells that trip, so the copy led keeps the delay it had when the leader moved
//     (on one PC 2 frames for good: the cap above is 2 on any round trip over 0 ms). The lead shows on the copy led as the
//     leader's messages coming before they are needed, a trip under 0: each message says, of each player's, the most frames
//     early any came in the trips' blocks, and the leader takes each trip it sees of that copy's messages less its own early
//     frames as that same message says them, a trip and a lead of one time (a lead taken off after it was given back made the
//     trips told rise again) and of one phase: the longest trip and the most early are each where the leader's frames start
//     latest against the other copy's (a copy within the link's time of a whole frame behind the other reads that copy's
//     messages a frame later by turns, and the other its own a frame earlier by turns; less the least early, the trips told
//     were a frame high for as long as the copies stood there, and the copy led kept its delay: 15 s in one row's run of
//     six). The round trip in frames while it leads by more than the way back, the trip itself when it does not. A shrink
//     this allows is made room for first (below), and only where the whole room can be made: a lead that does not hold (a
//     link whose time varies one way only: its most early and its longest trip of different messages) leaves a want of less
//     that no room serves, and the copy led keeps its delay (no move, no wait). Open (DC2's): the lead counts whole frames, so
//     where the copy that leads stands part of a frame more ahead than the way back (a round trip of 20 to 50 ms), the trip
//     told is a frame over what fits and the copy led keeps a frame more than it needs (never more than before: main's 2); a
//     lead in ms, from the rooms the copies measure, is its root;
//   - a shrink is made room for (DC2's, s7-input-delay; the twin shrink-no-room: at once, as DC1): a copy's inputs then come a
//     frame later than they did, and a copy whose frames start less than a frame and kRoomMarginMs after they came waits on
//     them, its first frame that waits showing the wait whole (a picture 33.3 ms and the wait after the last: the pace rule
//     leaves the copy that leads 8 ms past the inputs it waits for, so a shrink of the copy it leads made it wait 21 ms, a
//     55 ms frame gap; DC1's tick, half DC2's frame, kept that wait under the bar). Each copy measures how long before it asked
//     for a frame each player's input for it came (the least of the blocks; no sample of a wait past a slow frame's time) and
//     says it, with the delay it wants, once kRoomFresh frames measured it since its own clock last moved or its samples
//     stopped (a move is measured again, not reckoned: a move at the pads holds the frame's work before them too; a load's
//     or a catch-up's end moves the clock too); the room a live copy says on another's inputs (the least of that copy's own
//     players' it says) is taken only from its messages sent after it took the first frame of that copy's inputs sent since
//     that copy's clock last moved or its delay last came down (said before it, it is more than there is). A copy that hears a
//     copy want less than its delay, with less room than a frame and kRoomMarginMs on its inputs, moves its clock later by up to
//     kRoomStepMs, at its next frame's start (the move alone: the link's Rephase), never past the room each other copy says it
//     has on its own inputs; a copy shrinks only once every other copy says that room on its inputs. Two copies that both want
//     less: the one with the lower player number first (the other makes room for it; it makes none for the other till then).
//     A copy moves only where the room each other copy says on its inputs covers the whole room the shrink needs (the room
//     here and the room there sum the same whatever its clock: a part of it only spends the other's room). A copy's own move
//     for room is no trip, as a slow frame is none (DC1 DCO-345): from a move until it finds none to make, kRoomMakingMs
//     after its last at most, its trips of the others' messages are held as they were (a hold: its clock passes where the
//     trip and the lead, each in whole frames, change at different moves, and the trip less the lead read a frame more there
//     on a link of 20 ms; the copy it made room for wanted its delay back and the room stopped short; its root is the open
//     lead in ms above). Open (DC2's, three copies or more): a copy that wants less makes no room for a higher player
//     number's shrink, so one whose own shrink never finds room holds that shrink too (its delay stays: no wait, no gap); a
//     copy whose clock is not on real time (unbounded) never moves, so the copies that it leads keep their delay;
//   - the round trip: each message carries its sender's clock and, for each other copy, the newest clock it read from it and how
//     long it held it, so the copy whose clock it is reads the round trip with no shared clock (an average, DC1's 0.9 and 0.1).
//     The times are the reader thread's (transport Received::at_ms): the trip in frames counts the game thread's reads, the
//     round trip the network's alone (DC1 read both once a tick on its game thread; DC2's reader thread is its own);
//   - a slow frame is no trip (DC1 DCO-345: the state load at a link's start sent every link to 4 ticks): a copy that read
//     nothing for a frame and a half (DC1's 40 ms at 60 a second) takes no trip or round trip for kTripQuietMs, and a copy whose
//     own sends were that far apart says what is left of that quiet with every message, so no copy takes a trip of it meanwhile;
//   - a copy apart starts again (DC1's coop-joindelay and SlackReset ported: netplay_catchup.cpp:766-770 and 779, a join's two
//     copies back at the delay the link began at and their trips cleared; DC1's hold only took no trips, netplay_wire.cpp:1316;
//     the twin trips-kept-apart: kept, as before). DC2 differs: every catch-up's end anchors the copy's clock anew (link.cpp
//     PaceBehind), so every copy apart starts again, not a join's alone: a copy whose own input does not count (catching up,
//     held by its leader's silence word, in a load's rest and replay, cut off) comes back where its catch-up ends, a
//     phase nobody chose, and a delay shrunk with room made on its clock before may have none on
//     that one (before, a copy held through a 1.5 s stall came back at 1 frame, its inputs 18 ms late for the leader, whose first
//     frame that waited was 52 ms; at 2 frames it had about 15 ms to spare). So while a
//     copy is apart nothing measured between it and the others is kept, both ways (its trips of their messages, theirs of its,
//     what each told the other: the told trips kept by the copy that told them, counted from the group's copies only, as the
//     round trip is), and its delay goes back up to the rule's start, a frame each frame, never down (a held copy grows at its
//     first frame held, before its first input after the release); back live, it keeps that until a trip of its messages is
//     told again, and shrinks again only by the rule, with room made first. A copy whose group is the apart copy alone is told
//     no trip meanwhile and goes back to the start too (DC1's join: both copies); with more, the others' trips still count.
//     A held copy's catch-up ends where an input it gives would be in time at that delay (lockstep LateThere, s7-slow-catchup). Open (DC2's, read, not measured): a load's and an
//     arrival's catch-up still end level with the newest frame the group said, up to two frames and the link behind it, so on a
//     link slower than the room the start's delay leaves the group can wait once for that copy's first own input.
// What a frame changes (Lockstep::Input): a growth's frame passed over is given the input before it (DC1), its one-shot parts
// aside (its mouse look since the frame before, its trade word: DC2's input carries them); a shrink's frame was given already, so
// its read's new presses, its mouse look and its commands go with the next frame (DC1's Link::carry).
// DC2 differs from DC1 in the unit (the world's frame, 33.3 ms at 30 a second: K10): DC1's tick counts become times (its block
// of 60 ticks a second, its shrink after 60 ticks or 15 when 4 over) or a frame and a half (its 40 ms); the frame's time comes
// from the caller each frame (the world's rate). A row's pad script is read at the link's first delay, whatever this
// copy's delay (testhooks script_reads.cpp: DC1's coop-loadcause ScriptReads), so a row's press lands where it did.
//   - the start (s7-link-start; DC1 DCO-905, 954: StartTripDelay, StarStartDelay): a link whose players are all in at frame 0
//     starts at the round trip's half and a frame to spare, the trip known from its copies' start words before frame 0
//     (StartDelay; lockstep.hpp StartTogether); in a star a joiner's input reaches the others through the leader's copy, both
//     legs: the two slowest copies' trips summed (StartPath).
// Values and arithmetic only, every time given by the caller: no clock read, nothing global. Header-only, as pace.hpp: a unit of
// its own would grow every piece that reaches the session. Game-free: the session-selftest's case `delay`.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/command.hpp"
#include "coop/session/pace.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

inline constexpr std::uint8_t  kTripNone = 0xFF;     // no trip seen (DC1's kSlackNone)
inline constexpr int           kTripMost = 100;      // a trip's bound (DC1's)
inline constexpr long long     kTripBlockMs = 1000;  // the trips' blocks: the longest of the block and the one before (DC1: 60 ticks)
inline constexpr long long     kTripQuietMs = 500;   // no trip or round trip after a slow frame (DC1's kRttQuietMs)
inline constexpr long long     kTripStallMs = 40;    // a slow frame: no read or send for this, or a frame and a half (DC1 RttStallMs)
inline constexpr long long     kShrinkMs = 1000;     // a shrink after this much wanting less (DC1: 60 ticks)
inline constexpr long long     kFastShrinkMs = 250;  // ... or this while more than kFastOverMs over (DC1: 15 ticks, 4 over)
inline constexpr long long     kFastOverMs = 67;
inline constexpr std::uint16_t kNoEcho = 0xFFFF;     // no clock of that copy's held (DC1: an echo held past 65,535 ms is none)
inline constexpr long long     kRoomMarginMs = kPhaseMarginMs; // the room kept past a frame's inputs (the pace rule's margin)
inline constexpr long long     kRoomStepMs = kPhaseMarginMs; // the most a frame's clock moves later for room: the pace rule's own move (a picture 41.3 ms)
inline constexpr int           kRoomFresh = 4;       // the frames measured since this copy's clock moved before its room counts
inline constexpr long long     kRoomMakingMs = 300;  // a copy making room holds its trips this long after its last move at most
inline constexpr std::uint16_t kRoomNone = 0xFFFF;   // no room measured
inline constexpr long long     kRoomMost = 60000;    // a room's bound as said (ms)

// One value for each player (kMaxPlayers of them).
template <typename T> constexpr std::array<T, kMaxPlayers> EachPlayer(T value) {
    std::array<T, kMaxPlayers> each{};
    for (T &one : each) {
        one = value;
    }
    return each;
}

// What a frame message says for the rule (its sender's word, through the writer and the checked reader alone).
struct TripSay {
    bool                                   live = false; // its next is a trip's start: its sender plays live
    std::uint8_t                           delay = 0;    // its input delay now
    std::uint8_t                           want = 0;     // the delay its rule wants (under its delay: a shrink to make room for)
    std::array<std::uint8_t, kMaxPlayers>  trip = EachPlayer(kTripNone); // the longest trip of each player's messages it saw
    std::array<std::uint8_t, kMaxPlayers>  early = EachPlayer(std::uint8_t{0}); // the frames before it needed them they came (its
                                                                                // trips under 0: the least of the blocks')
    std::array<std::uint16_t, kMaxPlayers> room = EachPlayer(kRoomNone); // how long before it asked for a frame each player's
                                                                         // input came (ms, the least of the blocks; 0: after)
    std::uint32_t                          stamp = 0;    // its clock as it sent (milliseconds, its low 32 bits)
    std::array<std::uint32_t, kMaxPlayers> echo = EachPlayer(std::uint32_t{0}); // the newest clock it read of each player's copy
    std::array<std::uint16_t, kMaxPlayers> echo_hold = EachPlayer(kNoEcho);     // ... and how long it held it
    std::uint16_t                          quiet_ms = 0; // what is left of its own quiet (kTripQuietMs after a slow frame of its own)
    friend bool operator==(const TripSay &, const TripSay &) = default;
};
inline constexpr std::size_t kTripSayBytes = 1 + 1 + 1 + kMaxPlayers + kMaxPlayers + 2 * kMaxPlayers + 4 + 4 * kMaxPlayers + 2 * kMaxPlayers + 2;

inline void WriteTripSay(wire::Writer &w, const TripSay &say) {
    w.put(static_cast<std::uint8_t>(say.live ? 1 : 0));
    w.put(say.delay);
    w.put(say.want);
    for (std::uint8_t trip : say.trip) {
        w.put(trip);
    }
    for (std::uint8_t early : say.early) {
        w.put(early);
    }
    for (std::uint16_t room : say.room) {
        w.put(room);
    }
    w.put(say.stamp);
    for (std::uint32_t echo : say.echo) {
        w.put(echo);
    }
    for (std::uint16_t hold : say.echo_hold) {
        w.put(hold);
    }
    w.put(say.quiet_ms);
}

// Each value in its range (`most`: the input delay's bound, kMaxDelay): a word that does not fit refuses the message whole.
inline TripSay ReadTripSay(wire::Reader &r, int most) {
    TripSay say;
    say.live = r.within(r.take<std::uint8_t>("live"), 0, 1, "live") != 0;
    say.delay = r.within(r.take<std::uint8_t>("delay"), 0, most, "delay");
    say.want = r.within(r.take<std::uint8_t>("want"), 0, most, "want");
    for (std::uint8_t &trip : say.trip) {
        trip = r.take<std::uint8_t>("trip");
        r.fits(trip == kTripNone || trip <= kTripMost, "trip", trip);
    }
    for (std::uint8_t &early : say.early) {
        early = r.take<std::uint8_t>("early");
        r.fits(early <= kTripMost, "early", early);
    }
    for (std::uint16_t &room : say.room) {
        room = r.take<std::uint16_t>("room");
        r.fits(room == kRoomNone || room <= kRoomMost, "room", room);
    }
    say.stamp = r.take<std::uint32_t>("stamp");
    for (std::uint32_t &echo : say.echo) {
        echo = r.take<std::uint32_t>("echo");
    }
    for (std::uint16_t &hold : say.echo_hold) {
        hold = r.take<std::uint16_t>("echo hold"); // (any: kNoEcho is none)
    }
    say.quiet_ms = r.within(r.take<std::uint16_t>("quiet"), 0, kTripQuietMs, "quiet");
    return say;
}

// The longest value of a block of time and of the block before it (DC1 SlackBlock, SlackKeep, SlackOf); a value may be under 0
// (a trip of a message that came before it was needed), kTripNone is none.
struct TripBlocks {
    long long block = -1;
    int       cur = kTripNone;
    int       prev = kTripNone;
    void Keep(int value, long long now) {
        const long long at = now / kTripBlockMs;
        if (at != block) {
            prev = at == block + 1 ? cur : kTripNone;
            cur = kTripNone;
            block = at;
        }
        if (cur == kTripNone || value > cur) {
            cur = value;
        }
    }
    int Of(long long now) const { // kTripNone: none in the last two blocks
        const long long at = now / kTripBlockMs;
        int             value = kTripNone;
        const auto      take = [&](int v) {
            if (v != kTripNone && (value == kTripNone || v > value)) {
                value = v;
            }
        };
        if (at == block) {
            take(cur);
            take(prev);
        } else if (at == block + 1) {
            take(cur);
        }
        return value;
    }
};

// The least value of a block of time and of the block before it (a room: how long before this copy asked for a frame a
// player's input for it came, in ms, any value; TripBlocks holds frames, kTripNone among them).
struct RoomBlocks {
    long long                block = -1;
    std::optional<long long> cur;
    std::optional<long long> prev;
    void Keep(long long value, long long now) {
        const long long at = now / kTripBlockMs;
        if (at != block) {
            prev = at == block + 1 ? cur : std::nullopt;
            cur.reset();
            block = at;
        }
        cur = cur ? std::min(*cur, value) : value;
    }
    std::optional<long long> Of(long long now) const { // none: no sample in the last two blocks
        const long long          at = now / kTripBlockMs;
        std::optional<long long> value;
        const auto               take = [&](const std::optional<long long> &v) {
            if (v) {
                value = value ? std::min(*value, *v) : *v;
            }
        };
        if (at == block) {
            take(cur);
            take(prev);
        } else if (at == block + 1) {
            take(cur);
        }
        return value;
    }
};

// The input delay a round trip wants before any trip is told: its half and a frame to spare, within `least` (the session's
// setting) and `most`; no round trip known (under 0): the least (DC1 StartTripDelay).
inline int StartDelay(double rtt, double frame_ms, int least, int most) {
    return rtt < 0.0 ? least : std::clamp(static_cast<int>(std::ceil(rtt / 2.0 / frame_ms)) + 1, least, most);
}

// The way there and back between the two copies furthest apart, from the leader's round trips to each copy elsewhere (under 0:
// none there, or not known): one such copy, its trip; more, the two slowest summed, their inputs going through the leader's copy
// (DC1 StarStartDelay). `one_leg`: the twin star-start-one-leg, the slowest alone.
inline double StartPath(const std::array<double, kMaxPlayers> &trips, bool one_leg = false) {
    double slowest = -1.0, next = -1.0;
    for (double trip : trips) {
        next = std::max(next, std::min(slowest, trip));
        slowest = std::max(slowest, trip);
    }
    return next < 0.0 || one_leg ? slowest : slowest + next;
}

// One copy's input delay by the rule (one object a lockstep: LOCAL, lifetime: the lockstep's; its own players' delay, the copies
// it hears' trips and round trips by player).
class InputDelay {
public:
    struct Change {
        int    from = 0;
        int    to = 0;
        double rtt = -1.0; // the round trip it followed (ms)
        int    trip = kTripNone; // the longest trip told of this copy's messages
        int    counted = kTripNone; // ... as counted (within the round trip's half and a frame)
    };

    // `start`: the session's setting, the delay at the start and its least before a trip is told; `most`: the bound (kMaxDelay).
    InputDelay(int start, int most) : least_(std::clamp(start, 0, most)), most_(most), delay_(least_), want_(least_) {}

    int Now() const {
        return delay_;
    }
    int Least() const {
        return least_;
    }
    // The link's first delay (StartDelay, never under the setting), before any frame.
    void Start(int first) {
        delay_ = want_ = std::clamp(first, least_, most_);
    }
    // A slow frame's time at this frame time: no read or send for a frame and a half, DC1's 40 ms at least.
    static long long StallMs(double frame_ms) {
        return std::max<long long>(kTripStallMs, static_cast<long long>(std::lround(1.5 * frame_ms)));
    }

    // What this copy says with a frame message sent now (`live`: it plays live; its next is its message's own).
    TripSay Say(bool live, long long now) {
        TripSay say;
        say.live = live;
        say.delay = static_cast<std::uint8_t>(delay_);
        say.want = static_cast<std::uint8_t>(want_);
        for (PlayerNo player : AllPlayers()) {
            const int trip = seen_[player.row()].Of(now);
            say.trip[player.row()] = static_cast<std::uint8_t>(trip == kTripNone ? kTripNone : std::clamp(trip, 0, kTripMost)); // (0 at least: DC1's)
            const int ahead = ahead_[player.row()].Of(now); // (the most early: the least trip, kept negated)
            say.early[player.row()] = static_cast<std::uint8_t>(ahead != kTripNone && ahead > 0 ? std::min(ahead, kTripMost) : 0);
            const std::optional<long long> room = live ? Room(player, now) : std::nullopt;
            say.room[player.row()] = room ? static_cast<std::uint16_t>(std::clamp(*room, 0LL, kRoomMost)) : kRoomNone;
            const long long held = now - stamp_at_[player.row()];
            if (stamp_got_[player.row()] && held >= 0 && held < kNoEcho) {
                say.echo[player.row()] = stamp_[player.row()];
                say.echo_hold[player.row()] = static_cast<std::uint16_t>(held);
            }
        }
        say.stamp = static_cast<std::uint32_t>(now);
        if (sent_ms_ >= 0 && now - sent_ms_ > StallMs(frame_ms_)) {
            slow_ms_ = now; // (a slow frame of its own, or a load: its next messages' trips are not the network's)
        }
        sent_ms_ = now;
        const long long since = now - slow_ms_;
        say.quiet_ms = static_cast<std::uint16_t>(slow_ms_ >= 0 && since < kTripQuietMs ? kTripQuietMs - since : 0);
        return say;
    }

    // This copy reads what came (its Pump): a gap past a slow frame's time since its last read starts its own quiet.
    void Read(long long now) {
        if (read_ms_ >= 0 && now - read_ms_ > StallMs(frame_ms_)) {
            own_quiet_until_ = now + kTripQuietMs;
        }
        read_ms_ = now;
    }

    // A frame message of the copy playing `from`, read now (`at_ms`: when its reader thread read it, -1 unknown) before this copy
    // takes frame `read_at` (`waiting`: in its wait's later reads); `sent`: its next, `fresh`: no message of that next or later
    // was read before; `own`: this copy's players, `live_here`: whether this copy plays live; `lead_counted`: the twin
    // trip-lead-counted (each trip taken whole, its lead in it, as DC1); `kept_apart`: the twin trips-kept-apart (what was
    // measured with a copy kept while either is apart, as before); each read by the caller each message, as a switch is.
    void Heard(wire::PlayerSet from, wire::PlayerSet own, const TripSay &say, Tick sent, bool fresh, Tick read_at, bool waiting,
               bool live_here, long long now, long long at_ms, bool lead_counted = false, bool kept_apart = false) {
        const long long arrived = at_ms >= 0 ? at_ms : now;
        bool            quiet = now < own_quiet_until_;
        const bool      apart = (!say.live || !live_here) && !kept_apart; // (either copy apart: what was measured between them is of a phase gone)
        std::optional<PlayerNo> me; // (this copy's first player: what that copy says of this copy's messages is said of each)
        for (PlayerNo player : AllPlayers()) {
            if (own.Has(player) && !me) {
                me = player;
            }
        }
        for (PlayerNo player : AllPlayers()) {
            if (!from.Has(player)) {
                continue;
            }
            const int row = player.row();
            if (apart) { // (its trips here, its early frames said, what it told of this copy's: none kept, the rule's start)
                ahead_[row] = TripBlocks{};
                seen_[row] = TripBlocks{};
                told_[row] = TripBlocks{};
            }
            if (fresh) {
                heard_delay_[row] = say.delay;
                heard_want_[row] = say.want;
                if (sent > room_from_) { // (it took this copy's inputs since its last move or shrink)
                    told_room_[row] = say.live ? TellsRoom(own, say) : -1;
                }
            }
            // Its clock, the newest of it: echoed with this copy's messages; its quiet word taken (DC1 QuietSay).
            if (!stamp_got_[row] || static_cast<std::int32_t>(say.stamp - stamp_[row]) > 0) {
                stamp_got_[row] = true;
                stamp_[row] = say.stamp;
                stamp_at_[row] = arrived;
                if (say.quiet_ms > 0) {
                    quiet_until_[row] = std::max(quiet_until_[row], now + static_cast<long long>(say.quiet_ms));
                }
            }
            quiet = quiet || now < quiet_until_[row];
        }
        // The round trip: this copy's clock as that copy last read it, and how long it held it before this message.
        if (me && say.echo_hold[me->row()] != kNoEcho && !quiet) {
            const auto   since = static_cast<std::int32_t>(static_cast<std::uint32_t>(arrived) - say.echo[me->row()]);
            const double rtt = static_cast<double>(since) - static_cast<double>(say.echo_hold[me->row()]);
            if (rtt >= 0.0 && rtt < 60000.0) {
                for (PlayerNo player : AllPlayers()) {
                    if (from.Has(player)) {
                        double &avg = rtt_[player.row()];
                        avg = avg < 0.0 ? rtt : avg * 0.9 + rtt * 0.1;
                    }
                }
            }
        }
        // Its trip here: the first message of its next, both copies live, neither in a quiet (DC1 SlackTake); kept as it came,
        // negated (its early frames said), and less this copy's lead as this message says it (the trip said). While this copy
        // makes room its trips are held as they were (its own move is no trip; none at all ran its blocks out).
        if (fresh && say.live && live_here && !quiet) {
            const int  raw = static_cast<int>(std::clamp<Tick>(read_at - sent + (waiting ? 1 : 0), -kTripMost, kTripMost));
            const int  lead = me && !lead_counted ? say.early[me->row()] : 0;
            const bool making = now < making_until_;
            for (PlayerNo player : AllPlayers()) {
                if (from.Has(player)) {
                    TripBlocks &ahead = ahead_[player.row()], &as_said = seen_[player.row()];
                    const int   held_ahead = ahead.Of(now), held_said = as_said.Of(now);
                    if (!making) {
                        ahead.Keep(-raw, now);
                        as_said.Keep(std::max(raw - lead, -kTripMost), now);
                    } else if (held_ahead != kTripNone && held_said != kTripNone) {
                        ahead.Keep(held_ahead, now);
                        as_said.Keep(held_said, now);
                    }
                }
            }
        }
        // What it says of this copy's messages (the longest of this copy's players'; DC1: each peer's word of it), kept by its
        // players while neither copy is apart.
        int said = kTripNone;
        for (PlayerNo player : AllPlayers()) {
            if (own.Has(player) && say.trip[player.row()] != kTripNone) {
                said = said == kTripNone ? say.trip[player.row()] : std::max<int>(said, say.trip[player.row()]);
            }
        }
        for (PlayerNo player : AllPlayers()) {
            if (from.Has(player) && said != kTripNone && !apart) {
                told_[player.row()].Keep(said, now);
            }
        }
    }

    // A frame this copy took: `player`'s input for it came `early_ms` before this copy asked for the frame (under 0: after, the
    // wait); `live_here`: this copy plays live. No sample in a quiet (a slow frame's) or of a wait past a slow frame's time (a
    // stall or a start: not where the frames start).
    void Early(PlayerNo player, long long early_ms, bool live_here, long long now) {
        const int row = player.row();
        if (!live_here || now < own_quiet_until_ || now < quiet_until_[row] || early_ms < -StallMs(frame_ms_)) {
            return;
        }
        if (early_at_[row] >= 0 && now - early_at_[row] > StallMs(frame_ms_)) { // (its samples stopped: measured again from here)
            room_[row] = RoomBlocks{};
            fresh_[row] = 0;
        }
        early_at_[row] = now;
        room_[row].Keep(early_ms, now);
        ++fresh_[row];
    }

    // This copy's frame clock moved later (the pace rule's move, or room's), its inputs from frame `from` on sent that much
    // later: each room here is measured again from its next frame, and each told of its inputs taken again past `from` (Stale).
    void Moved(Tick from) {
        for (PlayerNo player : AllPlayers()) {
            room_[player.row()] = RoomBlocks{};
            fresh_[player.row()] = 0;
        }
        Stale(from);
    }
    // This copy's inputs from frame `from` on come later than before (its clock's move, or its delay a frame less): the room each
    // copy said on them is none until a message of it sent after it took frame `from` (its least then that frame's or less).
    void Stale(Tick from) {
        for (PlayerNo player : AllPlayers()) {
            told_room_[player.row()] = -1;
        }
        room_from_ = std::max(room_from_, from);
    }

    // How far this copy's frame clock moves later at its next frame's start for a shrink to come (0: not at all), by the rule's
    // room above: `group` as Adapt's, `own` this copy's players. Only on rooms measured since its clock last moved; never past
    // the room each copy of the group says it has on this copy's inputs (none while one says nothing of it); while this copy
    // wants less itself, none for a player numbered past its own first; none unless each copy's room covers the whole need. `no_room`:
    // the twin shrink-no-room (none: as DC1). A move starts its making room (its trips held, kRoomMakingMs on), a decision of
    // none ends it; one it cannot make yet leaves it as it was.
    long long RoomMove(wire::PlayerSet group, wire::PlayerSet own, long long now, bool no_room = false) {
        std::optional<PlayerNo> me;
        for (PlayerNo player : AllPlayers()) {
            if (own.Has(player) && !me) {
                me = player;
            }
        }
        if (no_room || !me) {
            making_until_ = 0;
            return 0;
        }
        long long need = 0;
        for (PlayerNo player : AllPlayers()) {
            const int row = player.row();
            if (!group.Has(player) || heard_want_[row] < 0 || heard_want_[row] >= heard_delay_[row] ||
                (want_ < delay_ && player.number() > me->number())) {
                continue;
            }
            const std::optional<long long> room = Room(player, now);
            if (!room) {
                return 0; // (not measured since the last move yet)
            }
            need = std::max(need, RoomMs() - *room);
        }
        if (need <= 0) {
            making_until_ = 0;
            return 0;
        }
        for (PlayerNo player : AllPlayers()) {
            if (group.Has(player)) {
                if (told_room_[player.row()] < 0) {
                    return 0;
                }
                if (told_room_[player.row()] - kRoomMarginMs < need) { // (the whole room cannot be made: none)
                    making_until_ = 0;
                    return 0;
                }
            }
        }
        making_until_ = now + kRoomMakingMs;
        return std::min(need, kRoomStepMs);
    }

    // The delay for this copy's next input, by the rule: `group` the players of the copies that wait for its input (its group's
    // members elsewhere), `frame_ms` the world's frame now. A change, said by the caller; nothing when it stays. A shrink waits
    // for every copy of the group to say the room for it (`no_room`: the twin shrink-no-room, at once).
    std::optional<Change> Adapt(wire::PlayerSet group, long long now, double frame_ms, bool no_room = false) {
        frame_ms_ = frame_ms > 0.0 ? frame_ms : frame_ms_;
        const double rtt = GroupRtt(group);
        if (rtt < 0.0) {
            return std::nullopt; // (no round trip yet: the setting, as DC1 before its first sample)
        }
        const int half = static_cast<int>(std::ceil(rtt / 2.0 / frame_ms_));
        int       want = std::clamp(half + 1, least_, most_);
        const int trip = ToldBy(group, now);
        int       counted = kTripNone;
        if (trip != kTripNone) {
            counted = std::min(trip, half + 1); // (DC1 DCO-432: a trip past the round trip's half and a frame is the pace's)
            want = std::clamp(std::max({counted, half, 1}), 1, most_);
        }
        want_ = want;
        const Change change{delay_, delay_, rtt, trip, counted};
        const auto   frames = [&](long long ms) { // (never sooner than the time: a quarter second at 30 a second is 8 frames, not 7)
            return std::max(1, static_cast<int>(std::ceil(static_cast<double>(ms) / frame_ms_ - 1e-6)));
        };
        if (want > delay_) {
            ++delay_;
            shrink_wait_ = 0;
        } else if (const int after = (delay_ - want) * frame_ms_ > kFastOverMs ? frames(kFastShrinkMs) : frames(kShrinkMs);
                   want < delay_ && ++shrink_wait_ >= after) {
            if (no_room || Roomy(group)) {
                --delay_;
                shrink_wait_ = 0;
            } else {
                shrink_wait_ = after; // (due, held until the room is said)
            }
        } else if (want >= delay_) {
            shrink_wait_ = 0;
        }
        if (delay_ == change.from) {
            return std::nullopt;
        }
        Change done = change;
        done.to = delay_;
        return done;
    }

    // The delay for this copy's next input while it is apart (its own input not counting: catching up, held, in a load, cut
    // off; the rule's start above): up a frame each frame to the round trip's half and a frame (`group` as Adapt's), never under
    // the setting (the setting before any round trip), never down; what it wants said as that (no copy makes room for it).
    std::optional<Change> Apart(wire::PlayerSet group, double frame_ms) {
        frame_ms_ = frame_ms > 0.0 ? frame_ms : frame_ms_;
        const double rtt = GroupRtt(group);
        const int    start = StartDelay(rtt, frame_ms_, least_, most_);
        shrink_wait_ = 0;
        want_ = std::max(start, delay_);
        if (delay_ >= start) {
            return std::nullopt;
        }
        Change done{delay_, delay_ + 1, rtt, kTripNone, kTripNone};
        ++delay_;
        return done;
    }

    // A player out before comes in again (the lockstep's one way in): nothing its copy said or was measured before is kept (a
    // copy started after the one before it on that player's number has an older clock: its stamps would never be newer).
    void Forget(PlayerNo player) {
        const int row = player.row();
        ahead_[row] = TripBlocks{};
        seen_[row] = TripBlocks{};
        told_[row] = TripBlocks{};
        rtt_[row] = -1.0;
        heard_delay_[row] = -1;
        heard_want_[row] = -1;
        told_room_[row] = -1;
        room_[row] = RoomBlocks{};
        fresh_[row] = 0;
        early_at_[row] = -1;
        stamp_got_[row] = false;
        stamp_[row] = 0;
        stamp_at_[row] = 0;
        quiet_until_[row] = 0;
    }

    // The copy playing `player` said its delay (its newest message's; the setting before any).
    int HeardDelay(PlayerNo player) const {
        return heard_delay_[player.row()] >= 0 ? heard_delay_[player.row()] : least_;
    }
    // The round trip to the copy playing `player` (ms; -1: none yet), and the longest trip told of this copy's messages now.
    double RoundTrip(PlayerNo player) const {
        return rtt_[player.row()];
    }
    // The way there and back as an arriver's word measured it, for a copy no echo has come from yet: its first delay follows it (DC1's
    // StarJoinDelay, netplay_join.cpp:1185: by the acknowledged round trip); the first echo takes its place in the average.
    void FirstTrip(PlayerNo player, double ms) {
        if (rtt_[player.row()] < 0.0) {
            rtt_[player.row()] = ms;
        }
    }
    int Told(long long now) const {
        return ToldBy(wire::PlayerSet::All(), now);
    }

private:
    // The longest round trip to a copy of `group` (ms; -1: none yet).
    double GroupRtt(wire::PlayerSet group) const {
        double rtt = -1.0;
        for (PlayerNo player : AllPlayers()) {
            if (group.Has(player) && rtt_[player.row()] >= 0.0) {
                rtt = std::max(rtt, rtt_[player.row()]);
            }
        }
        return rtt;
    }
    // The longest trip the copies of `group` tell of this copy's messages (kTripNone: none told).
    int ToldBy(wire::PlayerSet group, long long now) const {
        int trip = kTripNone;
        for (PlayerNo player : AllPlayers()) {
            const int of = group.Has(player) ? told_[player.row()].Of(now) : kTripNone;
            if (of != kTripNone) {
                trip = trip == kTripNone ? of : std::max(trip, of);
            }
        }
        return trip;
    }
    // The room a frame less of delay takes: a frame (whole ms, up) and kRoomMarginMs.
    long long RoomMs() const {
        return static_cast<long long>(std::ceil(frame_ms_ - 1e-6)) + kRoomMarginMs;
    }
    // The room a copy's message says on this copy's inputs: the least it says of this copy's own players' (one out says none;
    // -1: none said).
    static long long TellsRoom(wire::PlayerSet own, const TripSay &say) {
        long long room = -1;
        for (PlayerNo player : AllPlayers()) {
            if (own.Has(player) && say.room[player.row()] != kRoomNone) {
                room = room < 0 ? say.room[player.row()] : std::min<long long>(room, say.room[player.row()]);
            }
        }
        return room;
    }
    // This copy's room on `player`'s inputs, once kRoomFresh frames measured it since its clock last moved.
    std::optional<long long> Room(PlayerNo player, long long now) const {
        return fresh_[player.row()] >= kRoomFresh ? room_[player.row()].Of(now) : std::nullopt;
    }
    // Every copy of the group says room on this copy's inputs for a frame less of delay.
    bool Roomy(wire::PlayerSet group) const {
        for (PlayerNo player : AllPlayers()) {
            if (group.Has(player) && told_room_[player.row()] < RoomMs()) {
                return false;
            }
        }
        return true;
    }

    int        least_;
    int        most_;
    int        delay_;
    int        want_; // the rule's want at its last frame (said: a shrink to come when under the delay)
    int        shrink_wait_ = 0;
    double     frame_ms_ = 1000.0 / 30.0;
    TripBlocks ahead_[kMaxPlayers];  // the trips of each player's messages to this copy, negated: the most frames before
                                     // needed they came (the early frames said; under 0, after)
    TripBlocks seen_[kMaxPlayers];   // the trips of each player's messages to this copy, each less this copy's lead its
                                     // message said (the trips said)
    TripBlocks told_[kMaxPlayers];   // what each player's copy says of this copy's messages
    std::array<double, kMaxPlayers> rtt_ = EachPlayer(-1.0); // the round trip to each player's copy (an average; -1 none)
    std::array<int, kMaxPlayers>    heard_delay_ = EachPlayer(-1); // each player's copy's delay as it said it (-1: none heard)
    std::array<int, kMaxPlayers>    heard_want_ = EachPlayer(-1);  // ... and the delay it wants
    std::array<long long, kMaxPlayers> told_room_ = EachPlayer(-1LL); // the room each player's copy says on this copy's inputs (ms; -1 none)
    RoomBlocks room_[kMaxPlayers];   // the room on each player's inputs here (ms before asked; under 0: waited)
    int        fresh_[kMaxPlayers] = {}; // ... the frames measured since this copy's clock last moved
    std::array<long long, kMaxPlayers> early_at_ = EachPlayer(-1LL); // ... and when the last was
    Tick       room_from_ = -1;          // the first frame of this copy's inputs since its last move or shrink (Stale)
    long long  making_until_ = 0;        // this copy makes room (RoomMove) until then: its trips held
    bool       stamp_got_[kMaxPlayers] = {};
    std::uint32_t stamp_[kMaxPlayers] = {};    // the newest clock read of each player's copy
    long long  stamp_at_[kMaxPlayers] = {};    // ... when it came
    long long  quiet_until_[kMaxPlayers] = {}; // its own word: no trip of it before this
    long long  own_quiet_until_ = 0;           // this copy's own slow frame: no trip or round trip before this
    long long  read_ms_ = -1;                  // this copy's last read
    long long  sent_ms_ = -1;                  // its last send, and the last one after a gap past a slow frame's time
    long long  slow_ms_ = -1;
};

} // namespace coop::session
