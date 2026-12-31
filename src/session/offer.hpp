// offer.hpp: the one way in's offer (design-principles B3, B4, B5, C1, C3; plan.md stage 8 tasks 2-3; setup-decisions 89, 104).
// Jep, 2026-12-10. A player comes into a group only by an offer from the group's leader's copy: one numbered offer, made of
//   - its anchor: the state the group's place began from (the game's save document at the area's start, the world's random
//     state, the mode and its argument, the pad object, and co-op's own carried part): bytes here, which the link makes
//     (state\anchor.hpp) and takes;
//   - its head: the frame F the anchor comes before, the member table in force at F, each player's input on the frame before F,
//     and the arriver's commanded frame (pads_from: the In command the leader's input carries with the offer);
//   - every frame the group took from F (each counted member's input and commands as the leader's lockstep took them: its log).
// The arriver takes the anchor behind its own loading card, replays the frames to live, and its own input counts from the
// commanded frame. Its copy's reader thread says its player at rest for every frame the group takes meanwhile (a load's word,
// lockstep.hpp LoadWord), so the players already there never wait for it (B5): the arriver does all the waiting.
// The leader's copy serves the offer on its Endpoint's reader thread (transport Duty::kOffer): the head, the anchor's bytes by
// offset, the log's frames from one; its game thread only takes the anchor at each area start, logs each frame it takes and
// makes the offer once an arriver has asked (its In with its next input). One offer per arriver; a new anchor does not take
// the frames an offer still reads. An ask of an offer that is gone is answered "gone": an arriver still taking its anchor asks
// for one anew, one replaying takes the rest of its frames from the group's frame messages. Every byte through the checked
// reader (C3); asks and pieces are each a kind of their own (DC1 DCO-961).
// DC1's netplay_join.cpp and netplay_catchup.cpp (reuse.md: new in their shape): a checkpoint, then the pads and commands since,
// replayed at speed by the arriver alone. Not taken: the raw state set (DC2's anchor is the save document, setup-decisions 89),
// CatchScope's swapped globals (the peer and the arrival are arguments and objects here), the 1,200 ms clock, the give-up sent
// three times, the blob sent one part a round trip (DC1 DCO-963: asked here under a window).
// Game-free: built alone by debug\build\selftest\session-selftest.cpp.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/stood_at.hpp"
#include "coop/session/ask_pace.hpp"
#include "coop/session/command.hpp"
#include "coop/session/ctl.hpp"
#include "coop/session/lockstep.hpp"
#include "coop/session/rest_word.hpp"
#include "coop/session/members.hpp"
#include "coop/session/piece_fetch.hpp"
#include "coop/session/who_serves.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::transport {
class Endpoint;
struct Received;
}

namespace coop::session {

inline constexpr std::size_t   kOfferPieceBytes = 1024;     // the anchor's bytes in one piece
inline constexpr std::uint32_t kMaxAnchorBytes = 64u << 20; // an anchor at most (the game's own save document is under 1 MB)
// The pages an arriver needs (OfferWhat::kNeed), one bit a page: the bytes in one ask, and in all (a set of 512 MB: snapshot_pages.cpp).
inline constexpr std::size_t   kNeedPieceBytes = 1024;
inline constexpr std::size_t   kMostNeedBytes = (std::size_t{1} << 29) / 4096 / 8;
inline constexpr int           kLogFramesMost = 64;         // the log's frames in one piece at most
// The log's frames an arriver holds at most, not taken yet: asks go kKept frames ahead of the next one, each answered by kLogFramesMost at most
// (an honest arrival's most too: its lockstep takes them each frame, some seconds' worth).
inline constexpr int           kFramesHeldMost = kKept + kLogFramesMost;
inline constexpr int           kLogCommandsMost = kFrameCommandsMost; // one sender's commands in one frame (the frame message's bound)
inline constexpr long long     kAskAgainMs = 60;            // its head's ask not answered in this long is asked again (a lost
                                                            // datagram; the anchor's and the log's asks are paced: AskPace)
// An arriver that heard nothing from any copy it asks for this long, asking all the while (its asks are its probes), gives its
// arrival up: DC1's first wait (netplay.cpp kFirstWaitMs, a minute for the other copy to start and load). A time limit for a
// dead link only (B4): a leader that leaves says so at once (Offers::GiveUp).
inline constexpr long long     kArrivalSilentMs = 60000;
// Frames between the In's own frame and the arriver's commanded frame past the one it must be after: room for the head and its
// first rest word to arrive before the group needs the arriver's input (a head lost once is asked again in kAskAgainMs).
inline constexpr int kOfferLead = 8;

enum class OfferWhat : std::uint8_t {
    kHead,   // the offer's head (number 0 asked: an offer, please)
    kAnchor, // a piece of its anchor's bytes, from a byte offset
    kFrames, // consecutive frames of the leader's log, from a frame
    kNeed,   // an ask alone: which pages of its list the arriver needs (s8-page-diff), said again till the head says their bytes
    kPages,  // a piece of those pages' bytes, from a byte offset
    kGone,   // the answer to an ask of an offer this copy no longer serves; and as an ask, on the channel: the offer of that number is refused, none is asked for
    kGivenUp, // the answer of a copy that serves no offer any more: its players leave the session (its link's Close), so an
              // arriver asks nobody there again (DC1 coop-joingiveup's word; a kind of its own, never read as a Leave: DCO-961)
    kCount
};

// Why an arriver's ask let go the offer it had: its state did not go in there; or that offer was not refused and is done with all the same
// (it went in and that arrival is over, or its ask ended before it was put).
enum class LetGo : std::uint8_t { kNone, kRefused, kOver };
// Whether the leader counts it as a state refused (its three at once, link StateMayFit), by why its player went out last: refused; or gone in,
// and then the sums differed (kCatchUp: the leader's verdict alone puts one out so between its In and its ask). Not one cut off again (dropped,
// parted), nor one that asks before it is named out (its In left no why: kCount).
bool CountsAsRefused(LetGo let_go, OutWhy out);

// kOfferAsk's payload. number 0, kHead: an offer, please (answered with its head once the leader's copy has made it).
inline constexpr std::size_t kAskWhyMost = 200;
struct OfferAsk {
    std::uint32_t number = 0;
    OfferWhat     what = OfferWhat::kHead;
    std::int64_t  at = 0; // kAnchor: a byte offset (a multiple of kOfferPieceBytes); kFrames: the first frame wanted
    // Number 0 alone (s8-state-offer): the place this copy stands in, loaded, as the link names it: its leader's copy in the same
    // one offers the state as it is now (0: by an area start's anchor); and the offer whose state did not go in here (0: none).
    std::uint64_t place = 0;
    std::uint32_t refused = 0;
    std::uint32_t arrival = 0; // number 0 alone: the arrival it stood by as it began to ask (session arrivals.hpp Comings::Offered)
    bool          over = false; // number 0 alone: the offer `refused` names was not refused, and is done with (LetGo::kOver)
    // kNeed alone: the need's bytes from `at` (a multiple of kNeedPieceBytes), and how many it has in all.
    std::uint32_t              need_bytes = 0;
    std::vector<unsigned char> need;
    StandingWord               standing; // number 0 alone: its group's standing as this ask is sent, not as it began (who_serves.hpp)
    std::optional<StoodAt>     stood;    // number 0 alone: where its player stands and is to stay (core stood_at.hpp)
    // Number 0 alone: once a state did not go in there, what its copy has loaded now, folded (any other: something changed), and why, for the giver's log.
    std::uint32_t loaded = 0;
    std::string   why; // (kAskWhyMost bytes at most)
    // Number 0 alone (coop-door-ahead). ahead: no offer yet but the state as it is, its player on its way to `place`: it comes while the door still plays.
    // base: the one it got so, which its offer's state may be told from.
    bool          ahead = false;
    std::uint32_t base = 0;
    friend bool operator==(const OfferAsk &, const OfferAsk &) = default;
};
void                    WriteOfferAsk(wire::Writer &w, const OfferAsk &ask);
std::optional<OfferAsk> ReadOfferAsk(wire::Reader &r);
// An offer refused with none asked for in its place: its ask is over, or it came where none is open (kOfferOver). On the channel, so that no group waits
// for a player who does not come.
void SayRefusal(Ctl &ctl, PlayerNo giver, std::uint32_t number);
std::optional<std::uint32_t> ReadRefusal(wire::Reader &r);
void SendOfferAsk(transport::Endpoint &endpoint, PlayerNo own, wire::PlayerSet to, const OfferAsk &ask);
class Arrival;
void SayAskOver(Ctl &ctl, const Arrival &arrival); // an ask given up: the offer it had refused, or, none heard yet, that it asks no more (number 0)

struct OfferHead {
    std::uint32_t number = 0;
    std::optional<PlayerNo> arriver; // (always set on the wire)
    Tick          from = 0;      // F: the frame the anchor's state comes before, the log's first
    Tick          pads_from = 0; // the arriver's commanded frame (its In's): its own input counts from it
    std::uint32_t anchor_bytes = 0; // 0: its anchor to come (the offer made before the leader's copy had one: from, group and
                                    // before say nothing; the arriver asks its head again until the next anchor binds it)
    bool          state = false; // its bytes are the state before F, put where the arriver stands; else an area start's anchor
    // A state's alone, over a far link (s8-page-diff; DC1's coop-pagediff): its anchor bytes are the list of its pages, and the pages
    // the arriver said it needs are pages_bytes more (0: not packed yet; the arriver asks its head until it says them).
    bool          by_pages = false;
    // A friend new in the session under way (s8-drop-in): its bytes are the leader's save as it is now, before F, with the town it starts in,
    // a group of its own from F. No log, no word: nothing is replayed and nobody waits for it (group: the leader's at F, the arriver not in).
    bool          town = false;
    bool          early = false; // a town's alone: its save is of an earlier frame than `from`, the start of the scene that runs: that world is behind the group's
    bool          far = false; // the arriver is reached over the internet: it paces its asks by that link's queue (AskPace::Far)
    std::uint32_t pages_bytes = 0;
    bool          ahead = false; // a state given ahead (OfferAsk::ahead), by its pages: nobody comes in by it, and none of its frames are kept
    std::uint32_t base = 0;      // a state's alone: its bytes are what differs from the state given ahead of that number (state SnapshotSince; 0: whole, or by pages)
    Group         group;                    // the member table in force at F (before F's own commands): the arriver in it when
                                            // its In was taken before F (pads_from then its own there), else not (pads_from > F)
    FrameInput    before[kMaxPlayers] = {}; // each player's input on the frame before F
    wire::PlayerSet in_now;                 // the group it comes to, as the offer is made: an old anchor's (group) may be from before its giver was in
    StandingWord standing;                  // its giver's group's standing, as this head is sent (who_serves.hpp)
    friend bool operator==(const OfferHead &, const OfferHead &) = default;
};

// One frame of the leader's log: what each counted member gave for it, as its lockstep took it.
struct LoggedFrame {
    Tick                 frame = 0;
    wire::PlayerSet      counted;
    FrameInput           inputs[kMaxPlayers] = {};
    std::vector<Command> commands[kMaxPlayers];
    friend bool operator==(const LoggedFrame &, const LoggedFrame &) = default;
};
// The log's frame from a frame the lockstep took: its counted members' inputs, their commands from the outcomes (by sender, in
// the one order, which is each sender's own: members.hpp TickCommands).
LoggedFrame LogOf(const Due &due);

// kOfferPiece's payload: the head, a piece of the anchor's bytes, consecutive frames of the log, or "gone".
struct OfferPiece {
    std::uint32_t              number = 0;
    OfferWhat                  what = OfferWhat::kHead;
    std::int64_t               at = 0;   // the ask's (kAnchor: the offset; kFrames: the first frame asked)
    OfferHead                  head;     // kHead
    std::vector<unsigned char> bytes;    // kAnchor, kPages
    Tick                       logged_through = -1; // kFrames: the newest frame the log holds (-1: none)
    std::vector<LoggedFrame>   frames;   // kFrames, from `at`
    wire::PlayerSet            leaving;  // kGivenUp: the players of the copy that gives up (never empty)
    friend bool operator==(const OfferPiece &, const OfferPiece &) = default;
};
bool                      WriteOfferPiece(wire::Writer &w, const OfferPiece &piece);
std::optional<OfferPiece> ReadOfferPiece(wire::Reader &r);
// Whether a datagram gives an offer up: the word on the channel (ctl.hpp), or the piece alone (an ask's answer). A row's count.
bool GivesUp(const wire::Datagram &datagram);

// A copy's offers (one object, its link's, on every copy: the copy whose player leads makes them). Its answer is the Endpoint's
// reader thread's duty from its making to its end.
class Offers {
public:
    Offers(transport::Endpoint &endpoint, wire::PlayerSet own, wire::PlayerSet session);
    ~Offers(); // its duty cleared first: no answer runs after
    Offers(const Offers &) = delete;
    Offers &operator=(const Offers &) = delete;

    // The game thread's. An area began: its anchor's bytes, the frame F they come before as the lockstep took it (`first`: the
    // log's first frame, given with the anchor because the game takes F before its area starts, so F is taken, and may be
    // logged, before its anchor is made), the table in force at F and the inputs on the frame before F. The log keeps every
    // frame from the oldest anchor an offer still reads.
    void                Anchor(std::vector<unsigned char> bytes, const LoggedFrame &first, const Group &group, const FrameInput (&before)[kMaxPlayers]);
    std::optional<Tick> AnchorFrom() const;
    // Each frame the lockstep took, in order (none before the first anchor; the anchor's own frame, given with it, is in already
    // whichever of the two came first).
    void Log(const LoggedFrame &frame);
    // The players who asked for an offer and have none (the reader thread notes each ask).
    std::vector<PlayerNo> Waiting() const;
    // The offer to an arriver, made when it asked (its In rides the caller's next input at once, so an arriver that asks before
    // an area begins is in by its start): its head, sent at once; from here the reader thread serves it. With no anchor yet, its
    // head says its anchor is to come and the next Anchor binds it (an arriver's ask of its head then says it).
    // Its own group's standing, given anew each frame: said with every head. And the newest that came with an ask of a player's (who_serves.hpp).
    void Stands(const StandingWord &standing) {
        std::lock_guard<std::mutex> hold(lock_);
        standing_ = standing;
    }
    struct AskSays {
        std::uint32_t session = 0;
        StandingWord  standing;
        std::optional<StoodAt> stood;
        std::uint32_t loaded = 0; // (OfferAsk::loaded, why)
        std::string   why;
    };
    AskSays SaidBy(PlayerNo arriver) const {
        std::lock_guard<std::mutex> hold(lock_);
        return said_[arriver.row()];
    }
    OfferHead Make(PlayerNo arriver, Tick pads_from, wire::PlayerSet in_now, bool far = false);
    // The offer by the state (s8-state-offer): the state before frame `from`, the lockstep's next, taken now and packed on a thread
    // of its own: its head, "to come", is sent at once, the log kept from `from`, and StateBytes binds its bytes (nothing when
    // that offer is gone by then).
    // `by_pages`: its bytes are its page list, and Need then gives, once, the pages its arriver said it needs, whole; PagesBytes binds theirs.
    OfferHead MakeState(PlayerNo arriver, Tick pads_from, Tick from, const Group &group, const FrameInput (&before)[kMaxPlayers], bool by_pages = false,
                        bool far = false, std::uint32_t base = 0);
    // The state given ahead (OfferAsk::ahead), beside any offer: who asks for one, from the place named; its number, its list then bound by StateBytes, its need
    // and its pages as an offer's. AheadBase: the one its newest ask of an offer has (0: none). AheadOver: it is let go.
    std::vector<PlayerNo> WaitingAhead() const;
    std::uint64_t         AheadPlace(PlayerNo arriver) const;
    std::uint32_t         MakeAhead(PlayerNo arriver);
    std::uint32_t         AheadBase(PlayerNo arriver) const;
    void                  AheadOver(PlayerNo arriver);
    void      StateBytes(PlayerNo arriver, std::uint32_t number, std::vector<unsigned char> bytes);
    // The offer by a town (OfferHead::town): its bytes whole now, the log neither read nor held by it.
    OfferHead MakeTown(PlayerNo arriver, Tick from, const Group &group, std::vector<unsigned char> bytes, bool far = false, bool early = false);
    // A state kept for whoever comes (join-long-scenes): the one before frame `from`, the lockstep's next, as a scene that a jump leads to is about to
    // begin; the log kept from there, its bytes given once packed. One at a time, beside any anchor. MakeKept: an offer of it, bound at once (nothing
    // before its bytes are here). An offer made of it outlives DropKept.
    void                     KeepState(Tick from, const Group &group, const FrameInput (&before)[kMaxPlayers]);
    void                     KeptBytes(Tick from, std::vector<unsigned char> bytes);
    std::optional<Tick>      KeptFrom() const; // (with its bytes here)
    std::optional<OfferHead> MakeKept(PlayerNo arriver, Tick pads_from, wire::PlayerSet in_now, bool far = false);
    void                     DropKept();
    std::optional<std::vector<unsigned char>> Need(PlayerNo arriver, std::uint32_t number);
    void      PagesBytes(PlayerNo arriver, std::uint32_t number, std::vector<unsigned char> bytes);
    // The place a waiting player's copy named in its newest ask (0: none), and, once, whether that ask let its offer go, and why.
    std::uint64_t PlaceOf(PlayerNo arriver) const;
    LetGo         TakeLetGo(PlayerNo arriver);
    std::uint32_t ArrivalOf(PlayerNo arriver) const; // the arrival its newest ask said
    // Its arriver takes the offer of that number no more, and asks for none (SayRefusal's word; 0: whichever, it heard of none). False: no offer was open.
    bool Refused(PlayerNo arriver, std::uint32_t number);
    // Its copy (of that session) says it stands in a group: what it asked before it had one is over. It asked every copy then, and one of them served it; the
    // others had it waiting for good, and took it in anew as they came to lead (s14-who-serves).
    void StandsInGroup(PlayerNo player, std::uint32_t session);
    // The arriver's offer let go (it is with the group, or gone), and the log's frames only it read.
    void Done(PlayerNo arriver);
    // Its arriver out again after that offer's In: over too, and the leader learns it as from the arriver's own word (TakeLetGo), which comes later.
    void OutAgain(PlayerNo arriver);
    // No anchor is wanted (every player of the session in, no offer open: link.cpp AnchorWanted): the anchor and the log let go,
    // so a full group keeps no frames (it logged every frame to the session's end: s8-join's review). With an offer open it
    // keeps both. An ask after it gets a head the next Anchor binds (Make).
    void Drop();
    std::optional<OfferHead> Offered(PlayerNo arriver) const;
    bool                     Open() const { // whether any arriver has an offer
        bool open = false;
        for (PlayerNo player : AllPlayers()) {
            open = open || Offered(player).has_value();
        }
        return open;
    }
    // This copy serves no offer from here (its players leave: the link's Close, before its Leave; DC1 StarJoinsSayGaveUp): each
    // arriver it made an offer or that asked is told at once (kGivenUp, on the link's channel: said again until it is answered;
    // DC1 JoinGaveUpSay), and every ask after is answered so until the Endpoint closes, so an arriver never waits for a leader
    // that left.
    void GiveUp(Ctl &ctl);

    // The reader thread's (Duty::kOffer): an ask answered from what the game thread made, under the lock.
    void Answer(const transport::Received &received);

    struct Counts {
        long long   made = 0;
        long long   anchors = 0;
        long long   asks = 0;    // asks answered
        long long   pieces = 0;  // pieces sent
        long long   refused = 0; // asks refused (unread, from a player not of the session or this copy's own, out of range)
        long long   gone = 0;    // asks of an offer this copy no longer serves
        std::size_t log_frames = 0;
        std::size_t anchor_bytes = 0;
    };
    Counts counts() const;

private:
    struct Anchored {
        std::vector<unsigned char> bytes;
        Tick                       from = 0;
        Group                      group;
        FrameInput                 before[kMaxPlayers] = {};
    };
    struct Made {
        OfferHead                       head;
        std::shared_ptr<const Anchored> anchor;
        std::shared_ptr<Anchored>       coming; // a state's, its bytes still being packed
        std::vector<unsigned char>      need;     // by pages: the need as it comes, and which of its pieces came
        std::vector<bool>               need_had;
        bool                            need_given = false; // (Need)
        std::vector<unsigned char>      pages;
    };
    static void         Bind(OfferHead &head, const Anchored &anchor);
    void                SendHeadLocked(PlayerNo arriver, const Made &made);
    std::optional<Made> &MadeLocked(PlayerNo arriver, std::uint32_t number) { // (the one of that number: given ahead, or its offer)
        std::optional<Made> &ahead = ahead_[arriver.row()];
        return ahead && ahead->head.number == number ? ahead : made_[arriver.row()];
    }
    std::optional<Tick> OldestLocked() const; // the oldest frame an anchor or a state in use comes before
    void        SendLocked(PlayerNo to, const OfferPiece &piece);
    bool        NeedLocked(Made &made, const OfferAsk &ask);
    void TrimLocked();

    transport::Endpoint            &endpoint_;
    wire::PlayerSet                 own_;
    wire::PlayerSet                 session_;
    mutable std::mutex              lock_; // the game thread's writes, the reader thread's reads (taken before the Endpoint's)
    std::shared_ptr<const Anchored> anchor_;
    std::shared_ptr<Anchored>       kept_; // (KeepState)
    std::deque<LoggedFrame>         log_;
    std::optional<Made>             made_[kMaxPlayers];
    bool                            waiting_[kMaxPlayers] = {};
    std::optional<Made>             ahead_[kMaxPlayers]; // (MakeAhead)
    bool                            waiting_ahead_[kMaxPlayers] = {};
    std::uint64_t                   ahead_place_[kMaxPlayers] = {};
    std::uint32_t                   base_[kMaxPlayers] = {}; // (AheadBase)
    StandingWord                    standing_; // (Stands)
    AskSays                         said_[kMaxPlayers]; // (SaidBy)
    std::uint64_t                   place_[kMaxPlayers] = {}; // (PlaceOf)
    std::uint32_t                   arrival_[kMaxPlayers] = {}; // (ArrivalOf)
    LetGo                           let_go_[kMaxPlayers] = {}; // (TakeLetGo)
    bool                            given_up_ = false;
    std::uint32_t                   numbers_ = transport::NewSession() >> 1; // (from a random number, so no two Offers give one number: an
                                                                             // arriver refuses the offer it last had by its number, s9-meet)
    Counts                          counts_;
};

// An arriver's side of its offer, on its game thread: its asks (each frame, and in its waits), the pieces it heard, the anchor
// put together, the log's frames until its lockstep takes them.
class Arrival {
public:
    // `own`: this copy's player that arrives; `asked`: the players of the copies its head is asked of (the first that answers
    // with a head serves it: every piece after is asked of that copy alone).
    Arrival(transport::Endpoint &endpoint, PlayerNo own, wire::PlayerSet asked);
    Arrival(const Arrival &) = delete;
    Arrival &operator=(const Arrival &) = delete;
    ~Arrival();

    // What is missing asked: the head (again each kAskAgainMs); then the anchor's pieces; then (once Replaying) the frames from
    // the next one wanted, each under its pace's window and again once its answer is overdue (AskPace: DC1's piece sender).
    void Ask();
    // A datagram read on this copy (the link's pump before the lockstep, the lockstep's Pump after): a piece of this offer kept.
    void Heard(const transport::Received &received);

    long long AskedMs() const { // when its head was last asked for (Endpoint::NowMs; -1: not yet)
        return head_asked_ms_;
    }
    // For the state ahead alone (coop-door-ahead): its asks say so, and it takes no other head; the caller never replays it.
    void Ahead() {
        ahead_ = true;
    }
    // The state given ahead that this copy has, or still fetches: said with its asks. Till GoOn (GoOnBehind) its own bytes wait for that one's, then go on at its pace.
    void Base(std::uint32_t number, bool fetched) {
        base_ = number;
        bytes_wait_ = !fetched;
    }
    void GoOn(const AskPace &pace);
    void GoOnBehind(const Arrival &ahead); // ... or before it is whole, once all of it is asked for
    AskPace Pace() const {
        return PaceNow();
    }

    const std::optional<OfferHead> &head() const {
        return head_;
    }
    bool                              Whole() const; // the head and every byte of the anchor, and by pages of the pages needed
    // By pages: the list whole (its pages come only once this copy says which it needs: Need), and those pages' bytes.
    bool                              ListWhole() const;
    void                              Need(std::vector<unsigned char> need);
    bool                              NeedSaid() const {
        return !need_.empty();
    }
    const std::vector<unsigned char> &pages() const { // (whole; none asked for: empty)
        return BytesOf(pages_);
    }
    const std::vector<unsigned char> &anchor() const {
        return BytesOf(anchor_);
    }
    // The place this copy stands in (0: none), said with its asks of a head from here.
    void StandsIn(std::uint64_t place) {
        place_ = place;
    }
    // What the links to its friends were known to carry, and where that is kept for the next arrival (the session's; it outlives this).
    void Knows(KnownPaces *known) {
        known_ = known;
    }
    // The arrival it stood by as it began to ask, said with every ask: once, so one that goes on while it asks is heard to (Comings).
    void StandsBy(std::uint32_t arrival) {
        stands_by_ = arrival;
    }
    void Stands(const StandingWord &standing) { // (its own group's, given anew each frame: said with each ask as it is then)
        standing_ = standing;
    }
    void StoodAlready(const std::optional<StoodAt> &stood) { // (as the standing: given anew each frame)
        stood_ = stood;
    }
    // Its offer's state did not go in here: that offer let go, another asked for, its place said with the ask.
    void Refuse(const std::string &why = {});
    void Loaded(std::uint32_t has) { // (OfferAsk::loaded)
        loaded_ = has;
    }
    // The offer this copy's arrival before this one took: over with it, so never served or taken again (s8-state-offer: a copy
    // dropped again before that offer was let go got its old head back, and would have replayed from there).
    void Over(std::uint32_t number) {
        refused_ = number;
        over_ = number != 0;
    }
    std::uint32_t refused() const {
        return refused_;
    }
    // The anchor taken: from here the log's frames are asked, from the head's F.
    void Replaying();
    // Its bytes are whole and go in soon: the log's frames are asked from here too, so none is waited for as they are in. FirstHere: F's is here.
    void AskFramesAhead() {
        frames_ahead_ = true;
    }
    bool FirstHere() const {
        return frames_done_ || frames_.contains(next_out_);
    }
    // The log's frames from the next one not handed out, in order, below `below` (the lockstep's room): each handed out once.
    std::vector<LoggedFrame> TakeFrames(Tick below);
    // The frames are the group's frame messages' from here (the leader said the offer is gone, or this copy is with the group).
    bool FramesDone() const {
        return frames_done_;
    }
    void StopFrames() {
        frames_done_ = true;
    }
    // When the leader's copy was last heard from (any piece), or the arrival's start.
    long long HeardMs() const {
        return std::max(heard_ms_, Fetching() ? Fetching()->HeardMs() : -1);
    }
    // The arrival given up (Ask and Heard decide it; nothing more is asked after): every copy it asks said it gives up (kLeft:
    // their players leave), or none was heard for kArrivalSilentMs while it asked (kSilent). The caller says it and ends it.
    enum class End : std::uint8_t { kNone, kLeft, kSilent };
    End GivenUp() const {
        return given_up_;
    }

    // ... and that copy's session (wire Header::session).
    std::uint32_t ServerSession() const {
        return server_session_;
    }
    // The player whose copy made the offer (its head heard).
    std::optional<PlayerNo> Server() const {
        return server_;
    }
    // The players whose copies said they give up, of those it asked: they leave the session (Lockstep::HeardLeaves). Once each: one who starts again and is
    // heard while another copy is still asked had left anew each frame (s14-who-serves; case three-back-again).
    wire::PlayerSet TakeLeaving() {
        return std::exchange(leaving_, wire::PlayerSet{});
    }
    const wire::PlayerSet &asked() const { // whom it asks still
        return asked_;
    }

    struct Counts {
        long long asks = 0;
        long long pieces = 0;
        long long refused = 0;
        long long anchor_ms = -1; // from the first ask to the whole anchor
        long long anew = 0;       // offers asked for anew (the leader said one gone before it was whole)
        long long again = 0;      // pieces and frames asked again (an answer overdue: lost, or the pace's probe into silence)
        long long overdue_ms = 0; // the pace's overdue time and window now, and its answers' averaged latency (-1: none)
        int       window = 0;
        long long unasked = 0;    // answers with frames nobody asked for, or asked again and answered twice: not kept
        long long answer_ms = -1;
    };
    Counts counts() const {
        Counts counts = counts_;
        for (const std::shared_ptr<PieceFetch> &fetch : {anchor_, pages_}) {
            const PieceFetch::Counts of = fetch ? fetch->counts() : PieceFetch::Counts{};
            counts.asks += of.asks;
            counts.pieces += of.pieces;
            counts.again += of.again;
            counts.anchor_ms = of.whole_ms >= 0 ? of.whole_ms - first_ask_ms_ : counts.anchor_ms;
        }
        const AskPace pace = PaceNow();
        counts.overdue_ms = pace.OverdueMs();
        counts.window = pace.Window();
        counts.answer_ms = pace.AnswerMs();
        return counts;
    }

private:
    void SendAsk(const OfferAsk &ask);
    void SayNeed(long long now);
    void Pieces(OfferWhat what, std::size_t bytes, const PieceFetch *behind = nullptr);
    void PagesSaid(const OfferHead &head);
    int  FramesPerAsk() const;
    void Reset();
    void OutAgain(const transport::Received &received); // (a gone word: this copy's player out of its giver's group again)
    bool FramesBehind() const;
    void AskFrames(AskPace &pace, long long now); // the log's frames, each under `pace`
    void Fetched(); // the bytes asked for, let go: what they counted kept
    const std::shared_ptr<PieceFetch> &Fetching() const { // the pages' once they are asked for, else the anchor's (none: no head with bytes)
        return pages_ ? pages_ : anchor_;
    }
    static const std::vector<unsigned char> &BytesOf(const std::shared_ptr<PieceFetch> &fetch) {
        static const std::vector<unsigned char> none;
        return fetch ? fetch->bytes() : none;
    }
    AskPace PaceNow() const { // (the bytes' and then the frames': one after the other)
        return Fetching() && !frames_paced_ ? Fetching()->pace() : pace_;
    }

    transport::Endpoint        &endpoint_;
    PlayerNo                    own_;
    wire::PlayerSet             asked_;  // the players of the copies it may ask (less any that gave up)
    wire::PlayerSet             leaving_; // ... and those that did
    std::uint32_t               server_session_ = 0;
    std::optional<PlayerNo>     server_; // the player whose copy sent its head: its pieces are asked of that copy alone
    End                         given_up_ = End::kNone;
    std::optional<OfferHead>    head_;
    std::uint64_t               place_ = 0;
    std::uint32_t               stands_by_ = 0;
    StandingWord                standing_;
    std::optional<StoodAt>      stood_;
    std::uint32_t               refused_ = 0; // the offer whose state did not go in: its head is not taken again
    bool                        over_ = false; // ... or one not refused and done with (Over)
    bool                        ahead_ = false;      // (Ahead)
    std::uint32_t               base_ = 0;           // (Base)
    bool                        bytes_wait_ = false; // ... whose bytes are not all here yet
    std::uint32_t               loaded_ = 0;   // (Loaded)
    std::string                 why_;          // ... and why the last one did not go in (Refuse)
    long long                   head_asked_ms_ = -1;
    std::shared_ptr<PieceFetch> anchor_, pages_; // its bytes; by pages, the list's, then the pages' (the reader thread's Taker holds one too)
    std::vector<unsigned char>  need_;  // by pages: what this copy needs (empty: not said yet), when it was last said
    long long                   need_said_ms_ = -1;
    KnownPaces                 *known_ = nullptr;
    bool                        known_taken_ = false; // told to its pace: once, before its first bytes
    AskPace                     pace_; // the frames' (from the bytes' on: frames_paced_)
    bool                        frames_paced_ = false;
    long long                   first_frames_ms_ = -1; // its first ask of frames (their pace's silence before any answer)
    long long                   first_ask_ms_ = -1;
    long long                   heard_ms_ = 0;
    bool                        replaying_ = false;
    bool                        frames_ahead_ = false; // (AskFramesAhead: this offer's)
    bool                        frames_done_ = false;
    Tick                        next_out_ = 0;       // the next frame to hand out
    Tick                        known_through_ = -1; // the newest frame the leader's log said it holds
    std::map<Tick, long long>   frames_asked_;       // asks of the log by their first frame, when asked
    std::set<Tick>              frames_again_;       // ... of them asked more than once
    std::set<Tick>              frames_over_;        // asks out as their first frame was handed out: an answer may bring those after it
    bool                        unasked_said_ = false;
    std::map<Tick, LoggedFrame> frames_;             // kFramesHeldMost at most: only what was asked for is kept
    Counts                      counts_;
};

// Whom an arriver tells that its players rest: every player but its own, for another may come to the same group at that moment, and waits for these frames
// as the rest do (in no head yet), whom it stepped with as it asked too: that one may be on its way to the same group. Who is still in the old group
// drops the word by its stay (RestWord::stay, Lockstep::StaysHere).
wire::PlayerSet RestToldTo(wire::PlayerSet own);
// ... and whose frames say how far they rest: the group's it comes to as the offer was made (OfferHead::in_now; its giver is in it). Not that of the anchor,
// which may be from before some of it were in, and no other group's, whose frame numbers are its own.
wire::PlayerSet RestMovedBy(const OfferHead &head, wire::PlayerSet own);

// An arriver's word from its offer's head on (s7-drop-hold, the review's root D; B5): set as its Endpoint's kRest answer as it
// starts to arrive (its open, or a return's first ask), it reads each offer head on the reader thread and, at the first one for
// its arriver, makes the LoadWord that says its players at rest from the head's commanded frame, answering every frame message
// after: so its group never waits on its game thread (in a load, or a hitch, as the head comes). It reads only the datagram and
// what it was given here, through the checked reader. The game thread takes the word once made (Word): the same one, so nothing
// it said is said otherwise.
class ArrivalWord {
public:
    // `own`: this copy's players; `arriver`: its player an offer names; `leader`: the players of the copy asked, whose head alone is taken;
    // `delay`: the link's. Told is everybody who may wait for these frames, not
    // the copy asked alone: RestToldTo; answered is the group in the head: RestMovedBy.
    // `refused`, `before`: after an offer whose state did not go in, that offer's number and its word, said until the next head
    // comes (its player stands in the group at rest by it until the leader takes it out).
    // `trip`: the way there and back in frames, where this copy knows it from before (Lockstep::TripFramesToAll: one that comes back, or
    // meets). Without it the word went kTripUnsaid frames ahead, and on one PC or a home network that was all its player waited for.
    ArrivalWord(transport::Endpoint &endpoint, wire::PlayerSet own, PlayerNo arriver, wire::PlayerSet leader, int delay,
                std::uint32_t refused = 0, std::shared_ptr<LoadWord> before = nullptr, std::optional<int> trip = std::nullopt);
    void                      Heard(const transport::Received &received); // the reader thread's
    std::shared_ptr<LoadWord> Word() const;                               // made once its head came (nothing before)

private:
    transport::Endpoint      &endpoint_;
    wire::PlayerSet           own_;
    PlayerNo                  arriver_;
    wire::PlayerSet           leader_;
    int                       delay_;
    std::uint32_t             refused_;
    std::shared_ptr<LoadWord> before_;
    std::optional<int>        trip_;
    mutable std::mutex        lock_;
    std::shared_ptr<LoadWord> word_; // (under lock_)
};

} // namespace coop::session
