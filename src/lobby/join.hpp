// join.hpp: the joiner's ask, from the title's Join to the host's answer (s7-lobby; mockup 6 frames 03, 04; design-principles
// C5). Jep, 2026-12-09. Each copy's own (LOCAL): view's title rows ask (AskJoin, with what was typed on Join's name entry
// screen), link's frame seam does the asking (JoinAsking: the host to ask; JoinHeard: its verdict, also handed to HelloRefused
// for the reason codes), and view shows where it stands (JoinNow) in the game's message window. A host that does not answer
// within kNoAnswerFrames of the copy's frames (counted until it answers, never while this copy still reads its own scripts) is said as no answer (frames, never wall time); one asked by its code is asked on
// until the player leaves the window, which says so after kCodeNoteFrames, with the reason when this side's router is known to be
// strict (DC1 NatCodeWaitTick: the host may have this copy's code still to type). The lobby holds what was typed as
// text: link reads it as an address or a code (session::ReadJoinTyped), so lobby and view never reach transport.
// The last address and code a host was asked by are kept across runs (DC1 netplay_title.cpp: the config's netplay_peer and
// netplay_last_code): coop_join.json beside the port's config.json in this copy's --save folder (as coop_profiles.json),
// {"address": <text>, "code": <text>, "player": <KeptWho>, "friend": <the friend's code a host took last: internet.hpp>}, written when link read the text as one, read when an entry opens; the first address
// entry starts at this PC's network ("192.168.1.", DC1's subnet start; link says this PC's address, JoinHere).
// DCO2-NEW-coop-s7-lobby-seats-title.
// A join through a Steam friend (steam.hpp, s7-steam-join) is the same ask: the friend's lobby is entered first (kFinding), its code
// is then asked as a typed one is, under the friend's name; no code was typed, so nobody has one to pass on by hand: it gives up
// after kSteamDirectFrames with DC1's words (NatSteamTick's 15 s).
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "coop/session/hello.hpp"
#include "coop/session/join_code.hpp" // JoinBy (an enum: no unit)

namespace coop::lobby {

inline constexpr long kNoAnswerFrames = 300; // ten seconds of the game's frames: fifteen asks (link::HelloAsk::kAskEvery)
inline constexpr long kCodeNoteFrames = 600; // a code's: twenty seconds (DC1's)
inline constexpr long kSteamDirectFrames = 450; // a Steam friend's: fifteen seconds (DC1's)

enum class JoinStage {
    kNone,     // no ask
    kFinding,  // a Steam friend's game: on the way into their lobby on Steam, its code not here yet
    kAsking,   // asking the host's Hello
    kNoAnswer, // no answer in kNoAnswerFrames
    kRefused,  // the host's Hello differs: words says why
    kSame,     // the host's Hello is this copy's: the join goes on (the lobby)
    kUnread,   // what was typed is no address or code: words says so, and what one looks like
    kNoPort,   // no port of this PC's opens to ask from: words says so
    kNoSeat,   // the host's room has no seat for this copy (lobby room.hpp NoSeatWords): words says so
    kOver,     // the host's lobby ended for this copy (its closed word, its copy gone): words says why, on the title
    kGivenUp,  // the join began and was given up before this copy was in (link TakeOffer: its host left, or went silent a
               // minute): words says why; the copy is at its title again (s7-join-edges)
};

struct JoinNow {
    JoinStage                         stage = JoinStage::kNone;
    session::JoinBy                   by = session::JoinBy::kAddress;
    std::string                       typed; // as typed
    std::string                       host;  // the host as link read it (address text), once read
    std::string                       words; // the window's words for the stage
    long                              frames = 0; // frames asked so far with no answer
    bool                              answered = false; // the host answered: only this copy's own Hello is waited for
    long                              asks = 0;   // asks made (link's count, for the rows)
    bool                              keep = true; // typed by its player: kept for the next run
    bool                              steam = false; // through a Steam friend's lobby
    std::string                       game;  // what the words call the game joined: what was typed, or "<friend>'s game"
};

// What link is to ask: the Join row and the text typed on it.
struct JoinAsk {
    session::JoinBy by = session::JoinBy::kAddress;
    std::string     typed;
};

// The title's Join, with the text typed: the ask starts (stage kAsking; link reads the text, JoinUnread if it is none).
// keep false: not its player's own typing (a split screen's pane joins the first pane's game), so not kept for the next run
void AskJoin(session::JoinBy by, const std::string &typed, bool keep = true);
// A Steam friend's game picked (steam.hpp): their lobby is on its way in; then its code came, and the ask starts; or Steam refused it.
void JoinSteam(const std::string &name);
void JoinSteamCode(const std::string &code);
void JoinSteamRefused(const std::string &words);
// The window closed (Circle or Cross on it): no ask, stage kNone. The typed text stays for the next entry's start.
void EndJoin();
const JoinNow &Join();
// The text that Join row's name entry starts from: the last typed in this run, else the one kept in the save folder (DC1:
// the entries remember their last value), else for an address this PC's network.
std::string LastTyped(session::JoinBy by);
// The friend's code a host took last (internet.hpp): the kept one, and one taken now, kept (DC1 lobby_friend_code) and, as DC1, the
// next Join > Code's start too.
std::string KeptFriendCode();
void        KeepFriendCode(const std::string &code);
// Whether the host's panel shows its address (internet.hpp AddressShown), kept beside them.
bool        KeptAddressShown();
void        KeepAddressShown(bool shown);
// This copy's player as every host knows it: a random number made once and kept beside them (DC1 netplay_title.cpp NetplayPlayerId), so a
// player whose game closed is the same one to the host.
std::uint64_t KeptWho();
// Link's word, once: this PC's address on its network ("a.b.c.d:port"), for the first address entry's start.
void JoinHere(const std::string &address);

// Link's side, once a frame: what to ask while the stage is kAsking (else nothing), and a frame counted (kNoAnswer after
// kNoAnswerFrames); the text read as no address or code; the host as read and the asks made so far; the verdict heard
// (join_heard.cpp, so the title's rows never reach the refusal's reader).
std::optional<JoinAsk> JoinAsking();
void                   JoinUnread();
void                   JoinNoPort(); // (no port opens for the ask: it ends, stage kNoPort; the next join tries again)
void                   JoinAsked(const std::string &host, long asks, bool answered);
// Link's: the host said that it is there and its Hello is not whole yet: kNoAnswerFrames count from this frame anew.
void                   JoinHostThere();
void                   JoinHeard(const session::Verdict &verdict);
// join_heard.cpp's answer to the ask: the stage (kSame or kRefused) and its words.
void JoinAnswered(JoinStage stage, const std::string &words);
// The room's answer after kSame: no seat for this copy (stage kNoSeat, its words; room.cpp RoomHeard).
void JoinNoSeat(const std::string &words);
// Link's: the host answered the ask (kSame) and gives no seat yet, its game in a movie or a load: the window says so, the stage as it was.
void JoinWaits();
// Link's: the host's lobby ended for this copy, in the lobby (stage kSame), with its words (DC1 NetplayLobbyLeaveJoin's: "The
// host closed the lobby", "The host's connection was lost"): stage kOver, which the title's window shows once the lobby's
// screen has ended (view), until Cross or Circle closes it.
void JoinOver(const std::string &words);
// link's word that a join that began was given up before this copy was in (link TakeOffer, s7-join-edges): the stage kGivenUp and
// its words, whatever the stage was (the lobby's kSame, or none: a row's join), kept for the title's join window.
void JoinGivenUp(const std::string &words);

} // namespace coop::lobby
