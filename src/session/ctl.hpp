// ctl.hpp: the control words' one answered channel (s7-ctl-channel; DC1 coop-v04-answered, its netplay_ctl.cpp and DCO-894).
// Jep, 2026-12-15. A word that happens once (wire::EventKind: a Leave, a gone word, the parts asked and said; and an offer given
// up) goes by here and no other way. Before, each lived through loss its own way: a Leave and a gone word again with every frame
// message while there were any, a give-up three times in a row: a burst lost whole was lost for good. Now each word is
//   - numbered, in the order said to its player (seq, from 1 in an outbox's epoch; the epoch new with each outbox begun);
//   - answered with the highest number held in order, and said again every max(50 ms, 1.5 round trips) until it is;
//   - handed on in order and once, as a datagram of its own kind, so the code that read the word alone reads it now (Receive).
// A state (latest wins: inputs, a load's rest, a silence hold) stays a plain datagram, an offer's asks and pieces the transfer's
// own (its window: ask_pace.hpp): lint\ctllint.py holds each wire::Kind to its class in lint\ctl-kinds.txt.
// The channel is the link's own (one a link, beside its Endpoint), an outbox for each player said to and an inbox for each pair
// (the own player a word was said to, its sender), so its numbers run end to end through a copy that passes datagrams on. A
// word said to several players goes to each; a copy that plays two of them hands it on once, by the lowest (the word says whom it
// was said to). No time limit of its own (DC1's): an outbox ends when its player's copy is a new one (its datagrams' session),
// when its player left (Settle) or with its link. Only the game thread calls it.
// DC2's differences: a word is up to one datagram (DC1: 512 bytes), for a gone word's frames and a frame's parts; an answer is a
// datagram of its own, never on the back of a word.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

// kCtl's payload: a word, or the answer to an outbox's words (kind kCtl, `seq` the highest number held in order).
struct CtlMessage {
    wire::Kind                 kind = wire::Kind::kCtl;
    std::uint32_t              epoch = 0; // the sender's outbox (never 0)
    std::uint32_t              seq = 0;
    std::uint32_t              base = 0;  // a word's: its outbox's oldest not yet answered (none before it comes any more)
    wire::PlayerSet            said_to;   // a word's: every player it was said to
    std::vector<unsigned char> bytes;     // a word's: its payload, as it would go alone
};
inline constexpr std::size_t kCtlHead = 1 + 4 + 4 + 4 + sizeof(wire::PlayerSet::Bits) + 2;
inline constexpr std::size_t kCtlWordMost = wire::kMaxPayload - kCtlHead; // a word's payload at most: the rest of one datagram
static_assert(wire::kHeaderSize + kCtlHead + kCtlWordMost == wire::kMaxDatagram && kCtlWordMost < wire::kMaxPayload,
              "a word and its head fill one datagram, no more");
// The parts of a frame at most: a say of them (PartsSay: its frame, their count in a byte, 8 bytes each) is one word of the channel. Link Open
// holds the registry to it.
inline constexpr std::size_t kPartsMost = (kCtlWordMost - 8 - 1) / 8;
static_assert(kPartsMost <= 0xFF);
bool                      WriteCtl(wire::Writer &w, const CtlMessage &message); // false: it does not fit
std::optional<CtlMessage> ReadCtl(wire::Reader &r);

class Ctl {
public:
    static constexpr long long   kAgainMs = 50;       // DC1's floor; its own, not the frame messages' (Lockstep::kResendMs)
    static constexpr long long   kSilentWordsMs = 2000; // a player owed a word and not heard at all for so long answers none (AnsweredByHeard)
    static constexpr std::size_t kInFlight = 8192;    // bytes sent and not yet answered, a player (DC1 kCtlInFlight)
    static constexpr std::size_t kHeldAhead = 256;    // words kept ahead of a gap, a pair (DC1 kCtlHeldMax)

    Ctl(transport::Endpoint &endpoint, wire::PlayerSet own) : endpoint_(endpoint), own_(own) {}
    Ctl(const Ctl &) = delete;
    Ctl &operator=(const Ctl &) = delete;

    // A word to each player of `to` (this copy's own left out), from this copy's first player; sent now. One that does not fit a
    // datagram with its head, or was written past its buffer, is refused whole and said, never cut (false).
    bool Say(wire::PlayerSet to, wire::Kind kind, const wire::Writer &word);
    // The next datagram for this copy, a delivered word's among them as if it had come alone; nothing when none waits, and then
    // what the channel owes goes: the answers due, and the words not answered in time. An event that comes alone is refused.
    std::optional<transport::Received> Receive();
    // Whether every word said to these players is answered.
    bool Answered(wire::PlayerSet by) const;
    // The same, but for one whose game said nothing at all for kSilentWordsMs (it died, it hangs or loads, its cable is out): a word owed is
    // said again every 50 ms, so a game that goes on is heard. For a wait that loses nothing by going on without it.
    bool AnsweredByHeard(wire::PlayerSet by) const;
    // The round trip to a player's copy (ms; under 0: none known), as the session knows it.
    void Trip(PlayerNo player, double ms) {
        trip_[player.row()] = ms;
    }
    void Settle(PlayerNo player); // the player left: what was said to it and not answered is let go
    // This copy's own group ends (a return): what it said to anyone is let go but its Leave, said again until its old group answers it (who plays on
    // one copy stays known).
    void ClearButLeave();
    // Which players one copy plays (s14-three-led): the one answer, for every rule about a whole copy. By that copy's own words (Plays: the `own` its
    // start, rest, frame and leave words carry), never by the link they come by: a joiner reaches every other copy by the host's. Kept here, as this
    // outlives a lockstep: known before the next one's first frame message. A copy started anew plays the same seats (link TakeArriver), so
    // what was said holds till it says another. Nothing said yet: what the link's
    // start knows (link copies.hpp KnowCopies), else the player alone, as every copy of the lobby's is.
    void            Plays(wire::PlayerSet own);
    wire::PlayerSet CopyOf(PlayerNo player) const;
    // How a player's copy is heard, and a probe to it (transport Endpoint::StatusTo): its own quiet, behind the host's link too (s14-quiet-behind).
    std::optional<transport::LinkStatus> StatusTo(PlayerNo player) const {
        return endpoint_.StatusTo(CopyOf(player));
    }
    transport::Sent ProbeTo(PlayerNo player, std::uint32_t nonce) {
        return endpoint_.ProbeTo(CopyOf(player), nonce);
    }

    struct Counts {
        long long said = 0;    // words said, one a player said to
        long long again = 0;   // ... sent again
        long long handed = 0;  // words handed on
        long long refused = 0; // datagrams refused (unread, or an event alone), and words that did not fit
    };
    const Counts &counts() const {
        return counts_;
    }

private:
    struct Word {
        std::uint32_t              seq = 0;
        wire::Kind                 kind = wire::Kind::kCtl;
        wire::PlayerSet            said_to;
        std::vector<unsigned char> bytes;
        long long                  first_ms = 0;
        long long                  sent_ms = 0;
        int                        sends = 0;
    };
    struct Outbox {
        std::uint32_t    epoch = 0; // (0: not begun)
        std::uint32_t    next = 1;
        std::deque<Word> words;     // not answered yet, in order
    };
    struct Inbox {
        std::uint32_t epoch = 0;
        std::uint32_t before = 0;   // the outbox ahead of this one: its late datagrams are nobody's
        std::uint32_t next = 1;     // the number to hand on next
        bool          due = false;  // an answer owed
        std::map<std::uint32_t, transport::Received> held; // come ahead of `next`
    };
    void Heard(const transport::Received &received);
    void Owed(long long now);
    void SendDue(PlayerNo to, long long now);

    transport::Endpoint            &endpoint_;
    wire::PlayerSet                 own_;
    Outbox                          out_[kMaxPlayers];              // by the player said to
    Inbox                           in_[kMaxPlayers][kMaxPlayers];  // by the own player said to, and the sender
    std::uint32_t                   session_[kMaxPlayers] = {};     // each player's copy's session as last read (0: none yet)
    double                          trip_[kMaxPlayers] = {};
    wire::PlayerSet                 plays_[kMaxPlayers];            // the players of each one's copy, as it said (empty: nothing said)
    std::deque<transport::Received> ready_;                         // words to hand on
    Counts                          counts_;
};

} // namespace coop::session
