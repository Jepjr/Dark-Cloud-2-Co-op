// room.hpp: the lobby's room, seats 1 to kMaxPlayers, before the link (s7-lobby; mockup 6 frames 05-08; design-principles B3,
// F2; DC1 FEATURES.md "Profiles", "Drop in, drop out"). Jep, 2026-12-09. Each copy's own (LOCAL): the host decides every seat
// (one copy decides a meeting: link's host side hands each joiner's choice here, RoomTake, and says RoomFor(seat) back); a
// joiner holds the room as the host last said it (RoomHeard) and its own choice (Mine), which link says to the host. The host
// is seat 1, its choice its own; a joiner takes the lowest open seat. Each player a different hero: a seat's hero is its pick,
// the hero it is ready on (the hero under a choosing player's cursor is its own screen's: DC1 coop_lobby.hpp hover and pick);
// a hero another seat picked is refused (the seat stays choosing); view dims it ("<Hero> is <Name>'s."). A Ready the host
// refused (two pressed Cross on one hero at once: one copy decides) clears this copy's want as soon as the room says the hero
// is another seat's (DC1: the want cleared, the refusal played, whose it is said): never a Ready later, unpressed. A profile is
// one seat's (DC1 NameInUse), its name matched whatever its case (profiles.hpp). Ready needs a profile and a hero; Start (the
// host's) needs every seated player ready. A new profile starts with an empty bag (players NewBag: a profile no save holds);
// the room's list is the profiles the host's save folder keeps (profiles.hpp), a new name listed at once. Monster badges
// are characters too, not offered here yet: kHeroes is the game's two, Max and Monica.
// Seats past what the game can play (RoomSeats: one a hero, kHeroes of kMaxPlayers) are never given: a joiner past them hears
// a room with no seat of its own and its join is answered that the game is full (NoSeatWords); view does not draw them
// (DC1 coop_lobby.hpp kLinkPlayers, LinkSeats; DC1 dims them "coming later", the owner wants them unseen: DCO2-NEW-coop-s11-seats-shown).
// The room ends with its lobby (a Circle out, the host's closed word, the host's copy gone: RoomEnd) or with its session (link
// Close: RoomSessionEnded, DC1 coop_lobby_step.ipp SessionEnded, DCO-715): the in-game Multiplayer row is lit only while one
// lives. The host's notes (DC1 coop_lobby_messages.ipp Note, 180 frames in its window): "<Name> joined." as a seat is taken
// and again as it is named, "<Name> left." on its Bye, "<Name> lost connection." when its copy is gone (link LinkWatch).
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/session/lobby_wire.hpp"

namespace coop::lobby {

// The characters a player may pick, by their numbers: 0 Maximilian, 1 Monica. The badges after them are not offered yet, and a say that
// names one is refused; which of them are, and with them seats 3 and 4, is a later step's (reviews\four-players-1221.md C2, O1).
inline constexpr int kHeroes = Character::kHeroes;

// The seats a room gives: one a hero, at most kMaxPlayers (a value, never a branch: the badges raise it).
// Twin lobby-seats-all: every seat 1 to kMaxPlayers, as before.
int RoomSeats();
// A joiner's answer to a room the host said with no seat of its own (yours 0): what its title's window says; nothing for a
// room with its seat. One rule for the joiner's room (RoomHeard) and a test's third ask (testhooks lobby_row.cpp).
std::optional<std::string> NoSeatWords(const session::LobbyRoom &room);

enum class RoomRole { kNone, kHost, kJoiner };

struct RoomNow {
    RoomRole            role = RoomRole::kNone;
    session::LobbyRoom  room;      // the seats as this copy knows them (the host's own; a joiner's as last heard)
    session::LobbySay   mine;      // this copy's own choice
    long                heard = 0; // rooms heard (a joiner) or says taken (the host)
    bool                begun = false; // Start opened the link
    bool                waits[kMaxPlayers] = {}; // by seat, in a game under way: ready, its start waits (RoomWaits)
    long                refused = 0;   // this copy's Ready refused, its hero another seat's: its want cleared (view's refusal)
    std::string         note;          // the host's last note (view shows it in the window for a while: DC1's 180 frames)
    long                notes = 0;     // the last note's number, this copy's own count (view's: a new one shows)
};

// The host's room opens with seat 1 its own (on Host New Game or Host Continue); a joiner's when its Hello is the host's.
void           RoomOpenHost(const std::string &profile, const std::vector<std::string> &profiles);
void           RoomOpenJoiner();
void           RoomEnd();
// The session the room began ended (link Close, every orderly end of a linked copy): the room ends with it, said once. Twin
// lobby-room-kept: kept, as before (the in-game Multiplayer row lit with the old seats).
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
std::optional<int> RoomSeat();
bool               RoomTake(int seat, const session::LobbySay &say, std::string *why);
session::LobbyRoom RoomFor(int seat); // (once begun, a game under way: start for a seat once it is ready, s8-drop-in)
void               RoomLeave(int seat, bool lost);
// In a game under way (s8-drop-in): a ready friend's start waits, the host being where nobody can join now, or no more; and the seat of
// a player whose copy came back by itself after its seat was freed, its own again.
void RoomWaits(int seat, bool waits);
void RoomBack(int seat, const session::LobbySeat &was);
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
