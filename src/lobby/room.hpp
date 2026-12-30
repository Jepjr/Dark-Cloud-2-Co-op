// room.hpp: the lobby's room, seats 1 to kMaxPlayers, before the link (s7-lobby; mockup 6 frames 05-08; design-principles B3,
// F2; DC1 FEATURES.md "Profiles", "Drop in, drop out"). Jep, 2026-12-09. Each copy's own (LOCAL): the host decides every seat
// (one copy decides a meeting: link's host side hands each joiner's choice here, RoomTake, and says RoomFor(seat) back); a
// joiner holds the room as the host last said it (RoomHeard) and its own choice (Mine), which link says to the host. The host
// is seat 1, its choice its own; a joiner takes the lowest open seat. Each player a different hero: a seat's hero is its pick,
// the hero it is ready on (the hero under a choosing player's cursor is its hover, what its slot shows: DC1 coop_lobby.hpp);
// a hero another seat picked is refused (the seat stays choosing); view dims it ("<Hero> is <Name>'s."). A Ready the host
// refused (two pressed Cross on one hero at once: one copy decides) clears this copy's want as soon as the room says the hero
// is another seat's (DC1: the want cleared, the refusal played, whose it is said): never a Ready later, unpressed. A profile is
// one seat's (DC1 NameInUse), its name matched whatever its case (profiles.hpp). Ready needs a profile and a hero; Start (the
// host's) needs every seated player ready. A new profile starts with an empty bag (players NewBag: a profile no save holds);
// the room's list is the profiles the host's save folder keeps (profiles.hpp), a new name listed at once. Monster badges
// are characters too, offered once core may_play.hpp says they may be played. Who may be played is asked of the room as it stands (RoomPlaying): alone
// with a story that has not met Monica the host is offered Max; left alone again before Start, its Monica falls back to Max, not ready, on its card.
// Seats past what the game can play (RoomSeats: kMaxPlayers, or one a playable character where those are fewer) are never given: a joiner
// past them hears a room with no seat of its own and its join is answered that the game is full, and why (NoSeatWords); view does not draw them
// (DC1 coop_lobby.hpp kLinkPlayers, LinkSeats; DC1 dims them "coming later", the owner wants them unseen: DCO2-NEW-coop-s11-seats-shown).
// The room ends with its lobby (a Circle out, the host's closed word, the host's copy gone: RoomEnd) or with its session (link
// Close: RoomSessionEnded, DC1 coop_lobby_step.ipp SessionEnded, DCO-715): the in-game Multiplayer row is lit only while one
// lives. The host's notes (DC1 coop_lobby_messages.ipp Note, 180 frames in its window): "<Name> joined." as a seat is taken
// and again as it is named, "<Name> left." on its Bye, "<Name> lost connection." when its copy is gone (link LinkWatch).
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/join_wait.hpp"
#include "coop/core/may_play.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/lobby_wire.hpp"

namespace coop::lobby {

// The seats a room gives: as many as may play, kMaxPlayers, or as there are characters that may be played (core may_play.hpp), whichever is
// fewer: nobody is seated with no character left to play.
int RoomSeats();
// The room as may_play.hpp asks of it: who sits in it, the host's story, and on a joiner's copy whom the host's game lets be played (told). Once begun nobody's pick is taken back by who leaves.
Playing RoomPlaying();
// The pick a seat begins on: the first character no other seat holds.
int FirstPick(int seat);
// The monster a character stands in this room's game as, by its number (core may_play.hpp GamesMonster): a joiner's as the host says it. kNoMonster: none.
int RoomMonster(int number);
// What a hero wears in this room's game, by its number (core may_play.hpp GamesWorn): on a joiner's copy, whose own game is a New Game's till it is in the
// host's, as the host says it; from there on its own game has the host's world. kWornUnknown: no hero, or not said yet.
WornItems RoomWorn(int number);
// Whether the player of that seat has another piece for a box of the hero it is on (core may_play.hpp OutfitOf), before the game begins: on a joiner's copy as the
// host says it. A press for one is said with its choice (session LobbySay::pieces), and the host puts it on (RoomTake).
bool RoomMayChange(int seat, int box);
// In play, the player of this copy at its own lobby page: the pieces it looks through on the hero it plays. Its card shows them (RoomWornShown), and the one it
// leaves the box on is put on, once (RoomPieceLeave): each change loads its body anew on every copy. No other piece is there, or it may not change now: refused.
bool RoomPieceTry(int player, int hero, int box, int steps);
enum class PieceLeft { kAsItWas, kPutOn, kRefused };
PieceLeft RoomPieceLeave();
void      RoomPieceDrop(); // the page ended under it: what it only looked at is not put on
WornItems RoomWornShown(int number);
// A joiner's answer to a room the host said with no seat of its own (yours 0): what its title's window says, with the reason where it is
// the characters that ran out; nothing for a room with its seat. One rule for the joiner's room (RoomHeard) and a test's third ask (testhooks lobby_row.cpp).
std::optional<std::string> NoSeatWords(const session::LobbyRoom &room);

enum class RoomRole { kNone, kHost, kJoiner };

struct RoomNow {
    RoomRole            role = RoomRole::kNone;
    session::LobbyRoom  room;      // the seats as this copy knows them (the host's own; a joiner's as last heard)
    session::LobbySay   mine;      // this copy's own choice
    long                heard = 0; // rooms heard (a joiner) or says taken (the host)
    bool                begun = false; // Start opened the link
    struct Stepped { // the host's: the pieces a seat has asked for so far, on which hero (-1: none heard)
        int hero = -1;
        std::array<std::int8_t, kOutfitBoxesMost> pieces{};
    };
    Stepped             stepped[kMaxPlayers];
    struct Trying { // (RoomPieceTry)
        int player = 0, hero = -1, box = -1, steps = 0;
    };
    Trying              trying;
    JoinWait            waits[kMaxPlayers] = {}; // by seat, in a game under way: ready, why its start waits (RoomWaits)
    long                refused = 0;   // this copy's Ready refused, its hero another seat's: its want cleared (view's refusal)
    std::string         note;          // the host's last note (view shows it in the window for a while: DC1's 180 frames)
    long                notes = 0;     // the last note's number, this copy's own count (view's: a new one shows)
};

// The host's room opens with seat 1 its own (on Host New Game or Host Continue); a joiner's when its Hello is the host's.
// monica_met: whether the story the host begins or goes on with has met Monica.
void           RoomOpenHost(const std::string &profile, const std::vector<std::string> &profiles, bool monica_met);
void           RoomOpenJoiner();
void           RoomEnd();
// The session the room began ended (link Close, every orderly end of a linked copy): the room ends with it, said once.
void           RoomSessionEnded(const char *why);
const RoomNow &Room();

// This copy's own choice (view: the Profile row, the Hero row, Cross and Circle). On the host it is seat 1 at once; on a
// joiner it is said to the host (link) and shows once the host's room says it.
void SetMine(const session::LobbySay &say);

// The seat holding `hero`, other than `seat` (0 for none of this copy's); nothing when no other seat holds it.
std::optional<int> HeroHolder(int hero, int seat);
// The seat holding the profile `name` (whatever its letters' case: SameProfile), other than `seat`; nothing when no other seat
// holds it or `name` is empty. The one answer for the room's refusal, the free list, the window's words and the screen's Cross
// (DC1 coop_lobby_profiles.ipp NameInUse).
std::optional<int> ProfileHolder(const std::string &name, int seat);
// The profiles `seat` may pick: the room's, less those another seat holds (DC1 coop_lobby_profiles.ipp FreeProfiles; a
// profile is one seat's: RoomTake refuses a name another seat holds, whatever its letters' case).
std::vector<std::string> FreeProfiles(int seat);
// Every seated player ready, the host's among them.
bool AllReady();
// The host's Start: the room says start to every joiner (link), and this copy begins too.
void RoomStart();

// Link's host side: a joiner's seat (the lowest open one of RoomSeats; nothing when all are taken), its say taken (false: refused, said in
// the log by link), the room as that seat reads it, and a seat left (its joiner's Bye; `lost`: its copy gone), each noted.
// `kept`: seats a dropped player may come back to: given last (DC1 coop_lobby_messages.ipp JoinSeat).
std::optional<int> RoomSeat(const std::array<bool, kMaxPlayers> &kept = {});
bool               RoomTake(int seat, const session::LobbySay &say, std::string *why);
session::LobbyRoom RoomFor(int seat); // (once begun, a game under way: start for a seat once it is ready, s8-drop-in)
void               RoomLeave(int seat, bool lost);
// In a game under way (s8-drop-in): why a ready friend's start waits (kNone: no more), view's line of the friend's lobby; and the seat of
// a player whose copy came back after its seat was freed, its own again.
void RoomWaits(int seat, JoinWait waits);
void RoomBack(int seat, const session::LobbySeat &was);
// In play: the character that seat's player has now (they trade): the seat's pick.
void RoomPlays(int seat, int character);
// A seat's name as the room says it: its profile, or "Player <n>" before it is named (DC1 SeatName).
std::string SeatName(int seat);
// A note of the lobby's own players (local_seats.cpp).
void RoomNote(const std::string &text);
// Link's joiner side: the room as the host said it.
void RoomHeard(const session::LobbyRoom &room);
// Link's, both sides: Start opened the session's link (the screen ends into the game's New Game: view).
void RoomBegun(bool begun);
bool RoomBegun();

} // namespace coop::lobby
