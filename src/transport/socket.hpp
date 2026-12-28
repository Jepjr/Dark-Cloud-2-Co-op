// socket.hpp: a copy's UDP link end (design-principles C1, C2, G2). Jep, 2026-12-08. One Endpoint is one socket with:
//   - a link table of kMaxPlayers rows, each named by a PeerIx argument: no "current peer", no peer that is special, no swap;
//   - one sender (SendNow in socket.cpp is the only socket write; netlint.py refuses another) with the link shaping in front;
//   - one reader thread that owns the receive side from Open to the end: every datagram goes through wire::Datagram::Parse
//     (the checked reader), then is passed on by its header to the players it is for that this copy has a route to, on that
//     thread, whatever the game thread is doing; what is for this copy waits in a queue for Receive.
// Who relays is no role or flag: a copy passes a datagram on exactly when the session gave it routes for the players named.
// In a star (G2) that is player 1's copy, because every joiner links to it; the rule is the same on every copy.
// An Endpoint is an object, not globals: several live in one process (the selftest; a split window's copies do not, each
// is a process). Nothing here is read by the step: a link row is this copy's own (LOCAL, lifetime: link).
// DC1's netplay_socket.* changed (reuse.md): peers as arguments; the test impairment is LinkShape;
// a port range for each copy. Its faults closed here: R2 row 3 (a stranger's datagram read as player 1's: a stranger
// may name no player, and a link may name only players routed by it), R1 small (a datagram over 2,048 bytes silently not
// relayed: wire::kMaxDatagram bounds build, send, read and relay alike), R1 row 7 (peer row 0 special).
// Steam (steam.hpp) is the second way out of SendNow and in to Handle: a link row whose Address names a Steam user goes through
// the Steam helper given by UseSteam, whose reader thread hands every datagram to Handle, so the checked parse, the relay,
// the probe answer, the shaping and the counts are the same for both kinds of link, and one Endpoint holds both.
// The door to a friend on another network (DCO2-NEW-coop-s7-internet-door) is DC1's, on this one socket, so the router's mapping
// it finds and opens is the link's own: StunStart asks a STUN server which address this PC's datagrams leave by (Outside), Punch
// sends four bytes towards a friend so this side's router lets theirs in, and LanSearch sends the joiner's asks to the home
// network too when the host's code names this PC's own internet address. The reader takes a STUN answer and a punch before any
// link sees them.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "coop/core/clock.hpp"
#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/stun.hpp"

namespace coop::transport {

class SteamHelper;

// An IPv4 address and UDP port, as numbers (the port and address in the PC's own byte order); or a Steam user, by SteamID,
// reached through the Steam helper (ip and port 0).
struct Address {
    std::uint32_t ip = 0;
    std::uint16_t port = 0;
    std::uint64_t steam = 0;
    static Address Steam(std::uint64_t id) {
        Address a;
        a.steam = id;
        return a;
    }
    bool is_steam() const {
        return steam != 0;
    }
    // "a.b.c.d" or "a.b.c.d:port" (the port given when the text names none): nothing unless four numbers 0-255, not 0.0.0.0.
    static std::optional<Address> Parse(const char *text, int port);
    std::string                   Text() const;
    // ... as a log says it: a log goes to the other players' PCs (session\partner_log.hpp) and into bug reports, so an address
    // on the internet is named only as one, with its port ("internet:47620"); one inside a home or carrier network is whole.
    std::string                   LogText() const;
    // Inside a home or carrier network, or this PC (DC1 coop_lobby_net.ipp PrivateAddress): never an address on the internet.
    bool                          home() const;
    friend bool                   operator==(const Address &, const Address &) = default;
};
// This PC's address on the network its outgoing route leaves by (a LAN address at home), found without sending anything.
std::optional<Address> LocalAddress();

// The STUN server a copy asks for its internet address (DC1's).
inline constexpr const char *kStunServer = "stun.l.google.com:19302";
// Whether this copy may ask `server` ("host:port") about its way to the internet: a STUN server, or a router's SSDP address
// (empty: the network's routers). A copy a test started (the harness gives each DC2_ROW_LOG; a row DC2_LOBBY_ROW or DC2_LINK_ROW)
// asks nobody but a mock on this PC (127.x): no test run reaches a public server or a real router. Both starts, StunStart and
// UpnpStart, ask this first, so no caller can go round it.
bool MayAskOutside(const std::string &server);

// The UDP ports a copy may listen on: the first free one of `count` from `first`. Each copy on a PC has its own range, so
// two copies (a test's, a split window's) never ask for the same port.
struct PortRange {
    int first = 0;
    int count = 1;
};
inline constexpr int kFirstPort = 47620;
inline constexpr int kPortsPerCopy = 8;
// The range of this PC's copy number n (0 is a player's one game, and what a friend types or forwards).
// The ranges start at kFirstPort; a test pair's start at its own (testhooks first_port.hpp), set once as its copy starts.
// LOCAL, lifetime: process.
inline int g_first_port = kFirstPort;
inline PortRange PortsOfCopy(int n) {
    return PortRange{g_first_port + n * kPortsPerCopy, kPortsPerCopy};
}

// Link shaping, a copy's own: what it does to every datagram it sends (its own and those it passes on) before the socket.
struct LinkShape {
    int      loss_pct = 0;  // dropped, of a hundred
    int      delay_ms = 0;  // held this long
    int      jitter_ms = 0; // and up to this much longer, each its own: datagrams pass each other
    unsigned seed = 0;      // the generator's (with the port: two copies of one row differ, a rerun does not)
    int      copy = -1;     // ... or with this in the port's place: a test whose ports are not the same each time
    int      rate_kbit = 0; // a slow uplink, kbit a second (0: none): each datagram leaves once those before it have, none dropped
    bool     on() const {
        return loss_pct > 0 || delay_ms > 0 || jitter_ms > 0 || rate_kbit > 0;
    }
};
// A clean link. (Read by src\testhooks alone, and goes with its last call there.)
LinkShape LinkShapeFromSwitches();

struct Options {
    PortRange ports = PortsOfCopy(0);
    // Listen on 127.0.0.1 alone: every test copy (Windows asks about the firewall for a new exe that listens on the network,
    // never for loopback; no window on the PC a test runs on).
    bool      loopback_only = false;
    LinkShape shape;
    // The copy's session, stamped on every datagram it sends first (wire\datagram.hpp; s7-join-edges): a link's (NewSession,
    // at link::Open), 0 for an Endpoint before any link (the lobby's, a Hello ask's).
    std::uint32_t session = 0;
    // The clock this copy and everything above it reads and sleeps by (core\clock.hpp): the system's, but for a test that hands
    // every copy of a case one clock of its own (harness-selftest-clock). It outlives the Endpoint.
    const Clock *clock = &kRealClock;
};
// A link's session: a random number, never 0, new each time a copy links (DC1 NewSession, netplay.cpp).
std::uint32_t NewSession();

enum class Sent {
    kSent,   // given to the socket, or to the shaping (which may hold or drop it: a test's link, as a real one may)
    kNoLink, // the link row holds no address
};

// A datagram for this copy, in the order the reader took them. `link`: the row it came by; nothing for a stranger (no row
// holds its address), who can have named no player (the reader refuses one that does): the session answers `from` or not.
// `at_ms`: when the reader thread read it, not when the game thread took it (-1 for a duty's call: it reads it then).
struct Received {
    wire::Datagram        datagram;
    std::optional<PeerIx> link;
    Address               from;
    long long             at_ms = -1; // Endpoint::NowMs() as the reader thread read it (the session's round trip: delay.hpp)
};

// One link row as the transport knows it, for the session's drop question (C6: ask the transport before deciding).
struct LinkStatus {
    bool          set = false;
    long long     heard = 0;          // datagrams read from its address (a log's aside: wire::LogKind, no sign of life)
    long long     last_heard_ms = -1; // Endpoint::NowMs() of the last one
    // The last time its game's own thread is known to have gone on: a datagram that thread sends, or an answer's word of how long it stands. Its reader
    // thread's words (an answer, a rest word, an offer's piece, a datagram passed on) say only that its program runs.
    long long     last_game_ms = -1;
    bool          loads = false;      // ... and whether it was in a load of its game's then (its last answer's word)
    // The gaps between its datagrams as the reader thread read them (s7-drop-hold: the session's silence time is learned from
    // them, session::SilenceTime): when the first came, and the longest gap in the block of kGapBlockMs now and in the one before.
    long long     first_heard_ms = -1;
    long long     gap_block_ms = -1;  // the block now: when it began
    long long     gap_most = 0;       // the longest gap ended in it
    long long     gap_most_before = 0; // ... in the block before it (0: none heard there)
    static constexpr long long kGapBlockMs = 5000;
    long long     answers = 0;        // probe answers among them
    long long     last_answer_ms = -1; // ... and when the last one came: that copy heard this one (session Lockstep::Sees)
    long long     resets = 0;         // the system's word that a datagram sent to its address found no one at its port (the copy there is gone)
    std::uint32_t last_answer = 0;    // the last answer's nonce
    int           steam_session = -1; // a Steam link: Steam's state of the session (wire::pipe::Session::state), -1 unknown
};

struct Counts {
    long long sent = 0;        // datagrams given to the one sender
    long long shaped_drop = 0; // of those, dropped by the link shaping
    long long heard = 0;       // datagrams read, from anyone
    long long refused = 0;     // of those, refused: a header that does not fit, a player the link may not name, a second relay
    long long passed_on = 0;   // datagrams this copy passed on (one per link it went out by)
    long long no_route = 0;    // players a datagram was for that this copy has no way to
    long long resets = 0;      // the system's word that a datagram sent found no one at the port, whoever it was for (a link's own: LinkStatus)
    long long overflow = 0;    // datagrams dropped because the game left kQueueMax bytes unread
    long long strangers_dropped = 0; // datagrams of no link's address dropped, their own share of the queue full (kStrangersMax)
    long long hello_answers = 0;    // Hello asks answered (SetHello)
    long long hello_unanswered = 0; // of the asks that fit, those not answered: no Hello set, or an answer bigger than the ask
    long long stranger_answers = 0; // probes of an address with no link row answered (TakesFriends)
    long long steam_unsent = 0; // datagrams for a Steam user not given to the helper: none in use, or its queue full
    long long cut_drop = 0;     // datagrams sent or read while a test's cable was out (Cut), dropped
    long long restarts = 0;     // a player's copy heard under a new session (its earlier copy gone), each once
    long long hello_not_yet = 0;    // Hello asks told that the Hello is not whole yet (HelloComes)
    // A join by code's story (DC1 NetSocketUdpCounts, NetSocketUdpFresh): what went to the socket, Steam's aside, the punches
    // among them; what came, the punches among them, STUN's aside; what came from an address this socket had never sent to (it
    // proves the port open: an answer to our own comes through the hole we made), and each one's last sender.
    long long udp_sent = 0;
    long long udp_heard = 0;
    long long udp_fresh = 0;
    Address   last_from;
    Address   fresh_from;
};

// Where a copy's ask for its internet address stands (StunStart).
enum class Stun { kNotAsked, kAsking, kAnswered, kNoAnswer };

class Endpoint {
public:
    // Opened on the first free port of the range, its reader running; nothing, with the reason in why, when it cannot.
    static std::unique_ptr<Endpoint> Open(const Options &options, std::string *why);
    ~Endpoint(); // the reader stopped and joined, then the socket closed
    Endpoint(const Endpoint &) = delete;
    Endpoint &operator=(const Endpoint &) = delete;

    int port() const {
        return port_;
    }
    // Its port claimed alone (SO_EXCLUSIVEADDRUSE, as the socket reports it): no other socket binds it, at any address.
    bool alone() const;
    static long long NowMs(); // the system's steady clock's milliseconds: the game's side (link) reads it so; the session reads Now()
    long long        Now() const { // this copy's clock's (Options::clock): LinkStatus::last_heard_ms, every time the session reads
        return clock_->NowMs();
    }
    const Clock &clock() const {
        return *clock_;
    }

    // The link table. Forgetting a row also forgets the routes through it and what the shaping held for it.
    void                   SetLink(PeerIx link, Address address);
    void                   ForgetLink(PeerIx link);
    std::optional<Address> LinkAddress(PeerIx link) const;
    LinkStatus             Status(PeerIx link) const;

    // The link shaping from now on (a row's); the same shape again changes nothing.
    void SetShape(const LinkShape &shape);
    // This copy's session from now on, stamped on every datagram it sends first (Options::session's; the link's Open sets a new
    // one on whichever Endpoint it links on: one opened before it, the lobby's or a row's, sent unstamped until then).
    void SetSession(std::uint32_t session);
    // A test's pulled cable (s7-drop-hold's drop row, testhooks link_row.cpp DC2_ROW_CABLE): for `ms` from now nothing this copy
    // sends leaves and nothing that comes is read, both ways, the reader's probe answers too (counted in cut_drop); `sends_only`:
    // what it sends alone (the session selftest's lost release); `lost`: handed each datagram it takes (a row's count), on the
    // thread that sends it.
    void Cut(long long ms, bool sends_only = false, std::function<void(const wire::Datagram &)> lost = nullptr);
    // A test's frozen copy (s7-drop-hold's frozen rows, testhooks link_row.cpp DC2_ROW_FREEZE): for `ms` from now the reader
    // thread reads nothing, so what comes waits in the system's socket buffer (what overflows it is lost, as on a stalled PC),
    // and no probe is answered; the game thread is held by the hook itself.
    void Freeze(long long ms);
    // The game thread's: it is in a load of its game's from here on, or no more. Said with every probe's answer (wire Probe::loads).
    void InLoad(bool loads);
    // ... and it goes on, where it looks for no datagram for long (an event's movie, run inside one frame). Receive says it by itself.
    void GoesOn();
    // How long the game thread has given no such sign (any thread's to ask; 0 before its first).
    long long StoodMs() const;
    // The beat (s14-busy-beat; DC1 netplay.cpp Keepalive, kBeatAfterMs, DCO-883): from now on, while `while_here` lives, the reader thread says
    // a kBeat to each of these players this copy has said nothing to for kBeatAfterMs, every kBeatEveryMs, by the one sender: so a copy
    // whose game thread only stands (a save, a slow frame) is never as quiet as one whose program or network stopped. All of them are named, those
    // behind a relay too (DC1 DCO-896: peer 0 alone). It says how long the game stands, so the hearer never takes it for the game's word.
    // DC1's 30 ms is under two of its ticks; two of our frames are 67.
    static constexpr long long kBeatAfterMs = 60;
    static constexpr long long kBeatEveryMs = 20;
    void BeatTo(wire::PlayerSet hearers, std::weak_ptr<const void> while_here);
    // The system's word that a datagram this socket sent found no one at `port`: counted, on that port's link alone. The reader thread's as it
    // reads the word; and a selftest's own, given in the system's place: Windows gives some 200 of them a second for the whole PC, so
    // a case that waited for one hung on every other program there (s14-system-word). Never the game's.
    void NoOneAt(const Address &port);
    // The Steam helper this copy's Steam links go through, held while in use (nothing: none, and a datagram for a Steam user is
    // counted in steam_unsent). Its datagrams come to Handle on its reader thread from here on; one Endpoint a helper.
    void UseSteam(std::shared_ptr<SteamHelper> helper);

    // Asks `server` ("host:port") by STUN, from this socket, which internet address and port this PC's datagrams leave by: three
    // requests 700 ms apart, no answer 1.5 s after the last (DC1 NetSocketStunStart). Once an Endpoint; "off", or a server
    // MayAskOutside refuses: nothing. A thread of its own finds the server's address; the reader thread asks and takes the answer.
    void                   StunStart(const std::string &server);
    Stun                   stun() const;
    std::optional<Address> Outside() const; // the answer
    // The answer says a friend cannot reach this PC by it (DC1 NetSocketWanLikelyCgnat): a carrier's address (100.64.0.0/10),
    // or another port than this socket's (a router that gives each way out a port of its own).
    bool                   StrictNat() const;
    // Four bytes towards a friend's address, so this side's router lets that friend's datagrams in (DC1 NetSocketPunch); the far
    // reader drops them. Outside the link shaping, as DC1's.
    void                   Punch(Address to);
    // The joiner's asks on the home network too (DC1 NetSocketLanSearch, NetSocketLanBroadcast): from LanSearch on, LanBroadcast
    // sends a datagram to every port a host there may listen on (`hosts`: a player's game's; a selftest's its own) at `broadcast`.
    void LanSearch(std::uint32_t broadcast = 0xFFFFFFFFu, PortRange hosts = PortsOfCopy(0));
    void LanBroadcast(const wire::Datagram &datagram);

    // Which players this copy plays itself, and by which link each of the rest is reached (nothing: no way to that player).
    void SetOwn(wire::PlayerSet own);
    void SetRoute(PlayerNo player, std::optional<PeerIx> link);
    // The link a player is reached by (nothing: this copy's own, or no way to it): whose Status the session's drop question
    // asks (C6). Routes are never forgotten by a leave: a gone copy's last words still come by its link (DC1 DCO-914).
    std::optional<PeerIx> RouteOf(PlayerNo player) const;
    // How one copy is heard, its players given (session Ctl::StatusTo, ProbeTo ask for a player's copy), and a probe to it, answered by its reader
    // thread; nothing, kNoLink: no way to it. With a link of its own: that link's. Behind a relay (its datagrams come passed on): by the datagrams
    // naming its players, whoever else the relay's link brings (s14-quiet-behind); a log's are no sign of life there either. Of a closed far
    // link (Steam's state, a port's reset) nothing is known here then. Nothing of it come yet: the link's.
    std::optional<LinkStatus> StatusTo(wire::PlayerSet copy) const;
    Sent                      ProbeTo(wire::PlayerSet copy, std::uint32_t nonce);

    // The one sender's doors. A datagram goes whole or not at all.
    Sent SendToLink(PeerIx link, const wire::Datagram &datagram);
    // To a stranger's address (the answer to a first message, before a link row is its own).
    void SendToAddress(Address to, const wire::Datagram &datagram);
    // From one of this copy's own players to other players: one datagram a link, each naming the players that link reaches.
    // Returns the players not sent to: those with no route, all of `to` when `from` is no player of this copy or the payload
    // is over wire::kMaxPayload.
    wire::PlayerSet SendToPlayers(wire::Kind kind, PlayerNo from, wire::PlayerSet to, const void *payload, std::size_t size);
    // "Are you there" down one link; the far reader thread answers, and Status counts the answer.
    Sent Probe(PeerIx link, std::uint32_t nonce);
    // This copy's Hello is not whole yet (its scripts are still read): until SetHello, an ask is answered with its nonce alone, so the
    // asker hears that this copy is there. A Hello already set goes on being the answer.
    void HelloComes();
    // This copy's Hello (session::WriteHello's bytes): from now on the reader thread answers every kHelloAsk with them, from
    // anyone, and keeps nothing of the asker, so no joiner, refused or not, changes what this copy hears (design-principles C5;
    // DC1 R3 row 2: a refused joiner made the host deaf for the session). Empty: no answer.
    void SetHello(const unsigned char *hello, std::size_t size);
    // The game thread's: this copy hosts a room a friend may come into (true), or none (false, as an Endpoint opens). While it does, the
    // reader thread answers a stranger's "are you there" too, as it answers the ask, and keeps nothing of it (C5): a friend with no
    // seat yet, the host's game thread being in a movie or a load, hears that the host lives.
    void TakesFriends(bool takes);

    // While set, the reader thread hands a duty every datagram for this copy that came by a link, as it queues it: what the
    // session owes its group while the game thread is busy and cannot. kRest: a copy in a load, or arriving, says its players'
    // rest, so no copy waits for its load or its replay (s7-loads, s8-join); kOffer: the leader's copy serves an arriver's
    // offer, its anchor and the frames since, so no arrival costs the group a frame (s8-join, design-principles B5); kLog: the
    // copies' logs, whose datagrams (wire::LogKind) come here alone, never to Receive (session\partner_log.hpp); kGoodbye: a copy gone on
    // says its last frames again to its old group (session\lockstep_goodbye.ipp). Each reads
    // only the datagram and what the session gave it, never the game's state, and sends through this Endpoint's one sender.
    // Cleared (nullptr): once SetAnswer returns, no call of that duty runs or will run.
    enum class Duty : int { kRest, kOffer, kLog, kGoodbye, kCount };
    void SetAnswer(Duty duty, std::function<void(const Received &)> answer);

    // The next datagram for this copy; nothing when none waits.
    std::optional<Received> Receive();
    Counts                  counts() const;

    static constexpr std::size_t kQueueMax = 4u << 20;
    // ... of which no address a link row holds has this much for all of them, beside the links' own (s8-seat-asks-hello): what a stranger
    // may say is a lobby word or a Hello's answer, said again until heard. Full, only a stranger's is dropped.
    static constexpr std::size_t kStrangersMax = 64u << 10;

private:
    Endpoint() = default;
    struct Link {
        Address    address;
        LinkStatus status;
    };
    struct Held {
        long long      due_ms = 0;
        Address        to;
        wire::Datagram datagram;
    };
    void                  SendLocked(const Address &to, const wire::Datagram &datagram);
    void                  SendNow(const Address &to, const wire::Datagram &datagram);
    void                  Write(const Address &to, const unsigned char *data, std::size_t size);
    void                  NoteSentLocked(const Address &to);
    bool                  CutLocked() const;
    void                  StunStep();
    bool                  TakeOutside(const unsigned char *data, std::size_t size, const Address &from);
    void                  ReleaseLocked();
    void                  Beat();
    wire::PlayerSet       SendToPlayersLocked(wire::Kind kind, PlayerNo from, wire::PlayerSet to, const void *payload, std::size_t size);
    std::optional<PeerIx> LinkOfLocked(const Address &from) const;
    bool                  SessionLocked(PlayerNo from, std::uint32_t session);
    void                  Run();
    void                  Handle(const unsigned char *data, std::size_t size, const Address &from);
    static void           Learn(LinkStatus &status, long long now, bool game);
    wire::Probe           AnswerLocked(const wire::Probe &probe) const;
    void                  Queue(const wire::Datagram &datagram, std::optional<PeerIx> link, const Address &from);

    std::uintptr_t socket_ = 0;
    int            port_ = 0;
    UdpPlace       here_; // (its address and port, as the clock counts datagrams by)

    mutable std::mutex    lock_; // the link table, the routes, the shaping and the counts; held around every send
    Link                  links_[kMaxPlayers];
    std::optional<PeerIx> routes_[kMaxPlayers];
    wire::PlayerSet       own_;
    LinkShape             shape_;
    long long             cut_until_ms_ = -1; // Cut: NowMs() before which nothing goes or is read
    bool                  cut_sends_only_ = false; // ... nothing goes, what comes read
    std::function<void(const wire::Datagram &)> cut_lost_; // ... and who is handed each it takes
    std::mt19937          random_{1};
    std::vector<Held>     held_;
    double                uplink_free_ms_ = 0; // the shaping's slow uplink: when the last datagram given to it has left
    std::vector<unsigned char> hello_; // this copy's Hello, the same for every asker
    bool                  hello_comes_ = false; // HelloComes, until SetHello
    Counts                counts_;
    std::uint32_t         session_ = 0; // this copy's (Options::session)
    // Each player's copy's session as the reader took them (s7-join-edges): the one it speaks under now, and the earlier ones,
    // whose datagrams are an earlier copy's still on their way (refused). A player of this copy's own is never heard.
    static constexpr int kSessionsKept = 4; // a player's copy's earlier sessions refused (restarts faster than its datagrams fade)
    struct Heard {
        std::uint32_t now = 0;
        std::uint32_t before[kSessionsKept] = {};
    };
    Heard                 sessions_[kMaxPlayers];
    // Each player as heard by datagrams a relay passed on, naming it (StatusTo). Not set: none, or its last came by its own link.
    LinkStatus                behind_[kMaxPlayers];
    std::optional<LinkStatus> BehindLocked(wire::PlayerSet copy) const;
    std::optional<PlayerNo>   FirstOwnLocked() const;

    // The STUN ask (under lock_). `found`: the server's address, put there by the thread that looks it up, which holds it alone:
    // a lookup can take seconds on a broken network, and closing the Endpoint never waits for it.
    struct StunServer {
        std::atomic<bool>          done{false};
        std::atomic<std::uint32_t> ip{0}; // (0 once done: not found)
    };
    std::shared_ptr<StunServer> stun_server_;
    std::string                 stun_name_;
    Address                     stun_at_;
    wire::StunId                stun_id_{};
    Stun                        stun_ = Stun::kNotAsked;
    int                         stun_asks_ = 0;
    long long                   stun_due_ms_ = 0;
    Address                     outside_;
    static constexpr std::size_t kSentToMost = 256; // (DC1's)
    std::vector<Address>        sent_to_;           // the addresses this socket sent to (udp_fresh)
    std::uint32_t               lan_ = 0;           // LanSearch's broadcast address, 0 not looking
    PortRange                   lan_hosts_;         // ... and the ports it asks at

    std::mutex           queue_lock_;
    std::deque<Received> queue_;
    std::size_t          queued_bytes_ = 0;   // the links'
    std::size_t          stranger_bytes_ = 0; // ... and everyone else's (Received::link: none)

    std::shared_ptr<SteamHelper> steam_; // (under lock_)

    wire::PlayerSet           beat_to_;                // BeatTo's (under lock_, with the three below)
    std::weak_ptr<const void> beat_while_;
    long long                 said_ms_[kMaxPlayers] = {}; // when this copy last said something to each player, its beats and logs aside
    long long                 beat_ms_ = 0;            // ... and its last beat

    std::mutex                              answer_lock_; // taken alone, or before lock_ (the answer sends): never after it
    std::function<void(const Received &)> answers_[static_cast<int>(Duty::kCount)]; // (under answer_lock_)

    const Clock           *clock_ = &kRealClock; // (Options::clock)
    std::thread            reader_;
    std::atomic<bool>      reader_over_{false}; // (for JoinOnClock: Run's last word before it leaves the clock)
    std::atomic<bool>      stop_{false};
    std::atomic<long long> stepped_ms_{-1};     // the game thread's last sign that it goes on (Receive, GoesOn, InLoad)
    std::atomic<bool>      loads_{false};       // InLoad
    std::atomic<bool>      takes_friends_{false}; // TakesFriends
    std::atomic<long long> frozen_until_ms_{-1}; // Freeze: NowMs() before which the reader reads nothing
};

} // namespace coop::transport
