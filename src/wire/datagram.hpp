// datagram.hpp: the header every datagram of ours begins with, and the datagram as a type (design-principles C1, C3, G2).
// Jep, 2026-12-08. The header says what a copy needs to pass a datagram on without reading further: who it is from and which
// players it is for. Relaying reads only this, on the socket's reader thread (transport\socket.cpp).
//   byte 0  kMagic     not ours otherwise (a stray datagram, a scan)
//   byte 1  kVersion   the header's own; a copy of another version is refused here, by name, before the Hello;
//                      the greeting (kHelloAsk, kHelloAnswer) alone always goes as kGreetingVersion, so two releases can say which
//   byte 2  kind       wire::Kind, 1 to kCount - 1
//   byte 3  flags      kRelayed: passed on once by a copy it was not for; any other bit refuses it
//   byte 4  from       the player who sent it, 1 to kMaxPlayers; 0: no player yet (a copy before it is a member)
//   byte 5  to         the players it is for, one bit a player (bit 0 is player 1's); 0: the copy at the link's end itself (two bytes past
//                      eight players, what follows one further on: PlayerSet::Bits)
//   bytes 6-7 length   the payload's bytes: all that follow the header, no more and no fewer
//   bytes 8-11 session the session of the copy that sent it first (s7-join-edges; DC1's Packet::session): a random number,
//                      new each time a copy links (link::Open), stamped by its Endpoint (the one sender) and kept by a copy
//                      that passes it on; 0 from a copy before any link (the lobby's ask, a Hello ask). A new one from a
//                      player is a new copy at its address, its earlier copy gone (DC1 netplay_hold.cpp:374-377); an earlier
//                      one after it is refused by the reader (transport\socket.cpp).
// A Datagram is made only by Parse (every header field through the checked reader) or Build; its payload is read only
// through a Reader, and its bytes leave only through transport's Endpoint, the one sender (the SenderKey).
// DC1's faults this shape answers: R2 row 3 (a stranger's datagram read as player 1's: `from` is checked against the link it
// came by), R1 small (a datagram over 2,048 bytes silently not relayed: one size limit for build, send, read and relay).
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/wire/reader.hpp"

namespace coop::transport {
class Endpoint;
}

namespace coop::wire {

// A set of players, one bit a player: the header's `to`, and any wire field naming several players.
class PlayerSet {
public:
    // As wide as the count needs: one byte up to eight players, two past it, in memory and on the wire alike (read by take<PlayerSet::Bits>).
    using Bits = std::conditional_t<kMaxPlayers <= std::numeric_limits<std::uint8_t>::digits, std::uint8_t, std::uint16_t>;
    constexpr PlayerSet() = default;
    static constexpr PlayerSet Of(PlayerNo player) {
        return PlayerSet(static_cast<Bits>(1u << player.row()));
    }
    static constexpr PlayerSet All() {
        return PlayerSet(static_cast<Bits>((1u << kMaxPlayers) - 1u));
    }
    // From a wire byte: nothing when a bit past kMaxPlayers is set.
    static constexpr std::optional<PlayerSet> FromBits(unsigned bits) {
        if ((bits & ~static_cast<unsigned>(All().bits_)) != 0) {
            return std::nullopt;
        }
        return PlayerSet(static_cast<Bits>(bits));
    }
    constexpr bool Has(PlayerNo player) const {
        return (bits_ & Of(player).bits_) != 0;
    }
    constexpr bool empty() const {
        return bits_ == 0;
    }
    constexpr PlayerSet With(PlayerSet more) const {
        return PlayerSet(static_cast<Bits>(bits_ | more.bits_));
    }
    constexpr PlayerSet Only(PlayerSet kept) const {
        return PlayerSet(static_cast<Bits>(bits_ & kept.bits_));
    }
    constexpr PlayerSet Without(PlayerSet gone) const {
        return PlayerSet(static_cast<Bits>(bits_ & ~gone.bits_));
    }
    constexpr Bits bits() const {
        return bits_;
    }
    friend constexpr bool operator==(PlayerSet, PlayerSet) = default;

private:
    constexpr explicit PlayerSet(Bits bits) : bits_(bits) {}
    Bits bits_ = 0;
};
static_assert(kMaxPlayers <= std::numeric_limits<PlayerSet::Bits>::digits, "a player past the set's bits");

inline constexpr std::uint8_t kMagic = 0xD2;
inline constexpr std::uint8_t kVersion = 3; // (2: the session, s7-join-edges; 3: a Leave's `lacks`, s7-went-on-while-held)
// The greeting's version, v0.1.0's, never raised (DCO2-NEW-coop-release-chores): a copy of any release reads the other's Hello and
// says which release it is (session\hello.hpp). Its header and payload keep that shape; what a later release adds goes in the Hello.
inline constexpr std::uint8_t kGreetingVersion = 2;
inline constexpr std::size_t  kHeaderSize = 11 + sizeof(PlayerSet::Bits);
// One limit for every datagram, built, sent, read or passed on: under an internet path's usual 1,280 to 1,500 bytes with
// UDP's and a relay service's own headers on top.
inline constexpr std::size_t kMaxDatagram = 1200;
inline constexpr std::size_t kMaxPayload = kMaxDatagram - kHeaderSize;
inline constexpr std::uint8_t kRelayed = 0x01;
inline constexpr std::uint8_t kFlagBits = kRelayed;

// Every kind of message, one list; a kind added here adds its fuzz case (net-selftest.cpp counts them against kCount; a kind
// whose payload the session reads has its payload's case in session-selftest.cpp, counted against the session's own list).
enum class Kind : std::uint8_t {
    kProbe = 1,   // "are you there": answered by the transport itself, on its reader thread (C6: ask before deciding a drop)
    kProbeAnswer, // the probe's bytes back, and how long the answering copy's game stands (Probe)
    kFrame,       // a copy's players' inputs and commands for the frames its group lacks, its acks and its frames' sums
                  // (session\lockstep.hpp)
    kPartsAsk,    // "say your parts for frames a-b": a copy whose sum of a frame differs asks (session\lockstep.hpp)
    kPartsSay,    // one frame's named parts, the answer
    kHelloAsk,    // "say your Hello": a copy that would join asks; the transport answers it itself, on its reader thread, to
                  // anyone (a stranger above all), and keeps nothing of the asker (design-principles C5; session\hello.hpp)
    kHelloAnswer, // the ask's nonce and the answering copy's Hello
    kRest,        // a copy in a load: its players at rest through a frame, its own word, said by its reader thread for it
                  // (session\lockstep.hpp RestWord, s7-loads)
    kLobbySay,    // a joiner's lobby choice, to the host, before the link (session\lobby_wire.hpp)
    kLobbyRoom,   // the host's lobby room, to one joiner, before the link (session\lobby_wire.hpp)
    kLeave,       // a copy's own word that its players leave the session after a frame (its Quit, its window closed): said
                  // before it tears anything down, and taken whenever it comes, after its drop too (session\lockstep.hpp
                  // LeaveWord; DC1 DCO-952)
    kGone,        // the deciding copy's word that a player is gone (its copy silent, or its Leave heard with frames missing):
                  // that player's frames as the decider holds them, at rest to its out (session\lockstep.hpp GoneWord).
                  // Not a Leave: a copy's own Leave, a decider's gone word, a load's rest, and (when stages 8 and 9 add them)
                  // a catch-up's give-up and a "went on" are each a kind of its own, never one kind with a reason read as
                  // a leave (DC1 DCO-961)
    kOfferAsk,    // an arriver's ask of the leader's copy: an offer, its head, a piece of its anchor or its frames from one
                  // (session\offer.hpp, s8-join: the one way in); answered on the leader's reader thread once the offer is made
    kOfferPiece,  // the answer: the offer's head, a piece of its anchor's bytes, or frames of the leader's log
    kSilenceHold, // the leader's copy's word that it holds a silent member at rest from a frame (its release in it once its copy is
                  // back), or the held copy's answer that it plays the held frames (session\lockstep.hpp SilenceWord, s7-drop-hold)
    kCtl,         // the control words' channel (session\ctl.hpp, s7-ctl-channel): a word that happens once, numbered and said
                  // again until it is answered, or that answer
    kLogPiece,    // a piece of the sending copy's own log, for the copy at the link's end (session\partner_log.hpp): bulk
    kLogAck,      // ... and how much of it that copy holds
    kStart,       // a copy's word in a link's start with every player in at frame 0, before that frame: its clock, the others'
                  // echoed, and the leader's first input delay (session\lockstep.hpp StartWord, s7-link-start; DC1's Hello's)
    kWorldWords,  // what changed in the shared record in the saying copy's group while its players are apart from the hearer's:
                  // session commands of kind kWorld (session\command.hpp; link\link_words.ipp, s9-world-words; DC1's Progress)
    kWorldHad,    // the hearer's word that those are in its group's record now (session\kept_words.hpp WordsMark, s9-words-kept; DC1's
                  // kTaken): the channel's own answer says no more than that they were heard
    kLoadRecord,  // a copy's record of its last load: the numbers each arena it began counted on from (state load_record.hpp,
                  // s9-return-in), to every other copy of the session once a load ends; a copy that loads a place where that one stands
                  // counts from it (DC1's place checkpoint)
    kStanding,    // where a copy's group stands and who is in it, to every copy outside it: what decides who takes whom in as groups meet
                  // (session\who_serves.hpp, s14-who-serves); said at each change and twice a second
    kOfferOver,   // an arriver's word that it takes no offer: the one it heard, or any if it heard of none (session\offer.hpp SayRefusal,
                  // s14-who-serves): its giver takes it out of its group again, where all wait for its frames
    kBeat,        // a copy whose game says nothing for a moment (a save, a slow frame) lives: said by its reader thread, taken by the
                  // hearer's, a Probe's bytes (how long its game stands, whether it loads). No word of its game (s14-busy-beat; DC1's kBusyBeat)
    kCount
};
// The partner log's kinds: bulk, taken on the reader thread alone (transport Endpoint::Duty::kLog). They are no sign of life: a
// copy whose reader thread still answers log pieces while its frames stopped is as silent as one that says nothing (the silence
// rule, session\lockstep.hpp), so the Endpoint neither counts them as heard nor queues them for the game thread.
constexpr bool LogKind(Kind kind) {
    return kind == Kind::kLogPiece || kind == Kind::kLogAck;
}
// The events: a word that happens once and goes on the channel alone (session\ctl.hpp), refused when it comes any other way.
// lint\ctl-kinds.txt classes every Kind and says why; ctllint holds the two to one list.
constexpr bool EventKind(Kind kind) {
    return kind == Kind::kLeave || kind == Kind::kGone || kind == Kind::kPartsAsk || kind == Kind::kPartsSay ||
           kind == Kind::kWorldWords || kind == Kind::kWorldHad || kind == Kind::kLoadRecord || kind == Kind::kOfferOver;
}

constexpr std::uint8_t VersionOf(Kind kind) {
    return kind == Kind::kHelloAsk || kind == Kind::kHelloAnswer ? kGreetingVersion : kVersion;
}

struct Header {
    Kind                    kind = Kind::kProbe;
    bool                    relayed = false;
    std::optional<PlayerNo> from;
    PlayerSet               to;
    std::uint16_t           length = 0;
    std::uint32_t           session = 0; // (0: from a copy before any link)
    std::uint8_t            version = kVersion; // (VersionOf(kind))
};

// The one sender's key to a datagram's bytes: only transport's Endpoint can make one.
class SenderKey {
    SenderKey() = default;
    friend class coop::transport::Endpoint;
};

class Datagram {
public:
    // What came off a link: nothing unless every header field fits (each misfit one Refused line).
    static std::optional<Datagram> Parse(const void *data, std::size_t size);
    // A datagram to send: nothing when the payload is over kMaxPayload, or the sender is among those it is for.
    static std::optional<Datagram> Build(Kind kind, std::optional<PlayerNo> from, PlayerSet to, const void *payload, std::size_t size);

    const Header &header() const {
        return header_;
    }
    // The payload, through the checked reader and no other way.
    Reader payload(const char *what) const {
        return Reader(what, bytes_.data() + kHeaderSize, bytes_.size() - kHeaderSize);
    }
    // The same datagram for the players `to` among its own, marked as passed on (its session the first sender's).
    Datagram Relayed(PlayerSet to) const;
    // A word this datagram carried (kCtl), as the datagram it would have come in alone: its own kind and the players it was said
    // to, this one's sender and session. Nothing when Build refuses it.
    std::optional<Datagram> Carried(Kind kind, PlayerSet to, const void *payload, std::size_t size) const;
    // The same datagram under the sending copy's session: the one sender's alone (the SenderKey), as it sends.
    Datagram Stamped(std::uint32_t session, SenderKey) const;

    const unsigned char *bytes(SenderKey) const {
        return bytes_.data();
    }
    std::size_t size() const {
        return bytes_.size();
    }

private:
    Datagram() = default;
    Datagram Under(std::uint32_t session) const;
    Header                     header_;
    std::vector<unsigned char> bytes_;
};

class Writer;
// kProbe, kProbeAnswer and kBeat (which nobody asked: nonce 0): a number the asker chose, and filler to try a size of datagram on the path.
struct Probe {
    std::uint32_t nonce = 0;
    std::uint16_t filler = 0; // bytes that follow, all kProbeFill
    // An answer's: how long the game's own thread has not read its datagrams (the reader thread answers for it), and whether it is in a load of its
    // game's. So who asks tells a copy that lives from a game that will answer.
    std::uint32_t stood_ms = 0;
    bool          loads = false;
};
inline constexpr std::uint8_t kProbeFill = 0xA5;
inline constexpr std::size_t  kProbeHead = 11; // a probe's payload before its filler: nonce, stood_ms, loads, filler
std::optional<Probe>          ReadProbe(const Datagram &datagram);
void                          WriteProbe(Writer &w, const Probe &probe);
std::optional<Datagram>       BuildProbe(Kind kind, std::optional<PlayerNo> from, const Probe &probe, PlayerSet to = {}); // (to: a player behind a relay)

// kHelloAsk: the asker's number for this ask, and filler (kProbeFill) to kHelloAskSize bytes of payload. A copy answers an ask
// only with an answer no bigger than the ask: no stranger can have a copy send a third address more than the stranger sent.
// kHelloAnswer: the ask's nonce, then the Hello's bytes (session\hello.hpp: read only by session::ReadHello). The nonce alone: this
// copy is there and its Hello is not whole yet (s7-host-silent-row); the asker asks again.
struct HelloAsk {
    std::uint32_t nonce = 0;
    std::uint16_t filler = 0;
};
inline constexpr std::size_t kHelloAskSize = 1024;
std::optional<HelloAsk>      ReadHelloAsk(const Datagram &datagram);
std::optional<Datagram>      BuildHelloAsk(std::uint32_t nonce);
// The answer: nothing when the Hello's bytes would not fit an ask of kHelloAskSize.
std::optional<Datagram> BuildHelloAnswer(std::uint32_t nonce, const unsigned char *hello, std::size_t size);

} // namespace coop::wire
