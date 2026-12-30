// room.cpp: the lobby's room (room.hpp), and the session's lines in the game's log (lobby.hpp SessionLine). Jep, 2026-12-09.
#include "coop/lobby/room.hpp"

#include <algorithm>
#include <utility>

#include "coop/lobby/game_api.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/local_seats.hpp"
#include "coop/lobby/profiles.hpp"
#include "coop/split/local_play.hpp"

namespace coop::lobby {
namespace {

using session::LobbySeat;
using session::SeatState;

// LOCAL, lifetime: link (its lobby's before it: the room begins the link, and is over with it). This copy's room, from Host or
// the Hello's same verdict to the lobby's end (a Circle out, the host's closed word or its copy gone) or, once Start began it, to its session's end (RoomSessionEnded: DC1 SessionEnded).
RoomNow g_room;
// LOCAL, lifetime: process. Notes made on this copy, every room's: each note's number (RoomNow::notes), never used twice, so a
// screen that showed one room's notes never takes a later room's first note for one it showed.
long g_notes_made = 0;

LobbySeat &SeatOf(int seat) {
    return g_room.room.seats[static_cast<std::size_t>(seat - 1)];
}

// The one end of a room, whichever way it came (a Circle out, a new room, the host's closed word, its session's end), and with it of the
// seats on this PC, their controllers and their games.
void Emptied() {
    g_room = RoomNow{};
    LocalSeatsEnd();
}

// A note in the host's window (DC1 coop_lobby_profiles.ipp Note), said in the log too.
void Note(const std::string &text) {
    g_room.note = text;
    g_room.notes = ++g_notes_made;
    SessionLine("room: note: " + text);
}

// Whose clothes a seat's are, for the game's own answer.
Wearer WearerOf(int seat) {
    return {SeatOf(seat).name, seat == g_room.room.yours, Host().new_game};
}

// Before the game begins, on the host's copy: a seat that chooses changes the clothes of the hero it is on, unless another seat has that hero.
bool Changes(int seat) {
    const LobbySeat &at = SeatOf(seat);
    return g_room.role == RoomRole::kHost && !g_room.begun && !g_room.room.start && at.state == SeatState::kChoosing && at.hover >= 0 && !HeroHolder(at.hover, seat);
}

// A seat's say heard: the pieces it asks for past those it has asked for. On another hero than before, or heard for the first time, the count is begun anew.
std::array<int, kOutfitBoxesMost> StepsSaid(int seat, const session::LobbySay &say) {
    RoomNow::Stepped                 &before = g_room.stepped[seat - 1];
    std::array<int, kOutfitBoxesMost> steps{};
    for (std::size_t box = 0; box < steps.size() && before.hero == say.hero; ++box) {
        steps[box] = static_cast<std::int8_t>(static_cast<std::uint8_t>(say.pieces[box]) - static_cast<std::uint8_t>(before.pieces[box]));
    }
    before = {say.hero, say.pieces};
    return steps;
}

} // namespace

bool RoomMayChange(int seat, int box) {
    if (seat < 1 || seat > kMaxPlayers || box < 0 || box >= kOutfitBoxesMost) {
        return false;
    }
    return g_room.role == RoomRole::kHost ? Changes(seat) && OutfitMayChange(SeatOf(seat).hover, box, WearerOf(seat)) : (SeatOf(seat).changes >> box & 1) != 0;
}

bool RoomPieceTry(int player, int hero, int box, int steps) {
    RoomNow::Trying &now = g_room.trying;
    if (!OutfitMayChange(hero, box, {.in_play = player})) {
        return false;
    }
    if (now.player != player || now.hero != hero || now.box != box) {
        now = {player, hero, box, 0};
    }
    now.steps += steps;
    return true;
}

PieceLeft RoomPieceLeave() {
    const RoomNow::Trying now = std::exchange(g_room.trying, {});
    const Wearer          who{.in_play = now.player};
    if (now.steps == 0 || OutfitAfter(now.hero, now.box, now.steps, who, RoomWorn(now.hero)) == RoomWorn(now.hero)) { // (round to the piece that is on)
        return PieceLeft::kAsItWas;
    }
    return OutfitStep(now.hero, now.box, now.steps, who) ? PieceLeft::kPutOn : PieceLeft::kRefused;
}

void RoomPieceDrop() {
    g_room.trying = {};
}

WornItems RoomWornShown(int number) {
    const RoomNow::Trying &now = g_room.trying;
    return now.steps == 0 || now.hero != number ? RoomWorn(number) : OutfitAfter(number, now.box, now.steps, {.in_play = now.player}, RoomWorn(number));
}

void RoomNote(const std::string &text) {
    Note(text);
}

void RoomOpenHost(const std::string &profile, const std::vector<std::string> &profiles, bool monica_met) {
    Emptied();
    g_room.role = RoomRole::kHost;
    g_room.room.profiles = profiles;
    g_room.room.yours = 1;
    g_room.room.monica_met = monica_met;
    g_room.mine.profile = profile; // ("": not named yet; the lobby's New profile names it)
    g_room.mine.new_profile = true;
    for (const std::string &known : profiles) {
        g_room.mine.new_profile = g_room.mine.new_profile && known != profile;
    }
    SeatOf(1) = LobbySeat{SeatState::kChoosing, profile, -1, -1};
}

void RoomOpenJoiner() {
    Emptied();
    g_room.role = RoomRole::kJoiner;
    // The host's settings this copy plays with for the session, told as the room's first note (the join's words past their
    // first line, join_heard.cpp JoinedWords; the title's window closes at once on a same verdict). DC1 told its joiner the
    // host's options (DCO-26): DCO2-NEW-coop-s7-host-settings.
    const JoinNow &join = Join();
    if (const std::size_t cut = join.words.find('\n'); join.stage == JoinStage::kSame && cut != std::string::npos) {
        Note(join.words.substr(cut + 1));
    }
}

void RoomEnd() {
    const bool seated = g_room.role == RoomRole::kJoiner && g_room.room.yours != 0;
    Emptied();
    if (seated && (split::HandedSeat() || split::OwnWindowSeat())) { // (out of the lobby it was started for: DC1 coop_lobby_seats.ipp Leave)
        SessionLine("room: this copy was started for its seat: it closes");
        split::EndThisCopy();
    }
}

void RoomSessionEnded(const char *why) {
    if (split::HandedSeat()) { // (a pane's player quit, or the host did: its half of the window closes: DC1 SplitViewQuits, DCO-314)
        SessionLine(std::string("room: its session ended (") + why + "): this pane closes");
        split::EndThisCopy();
    }
    if (g_room.role == RoomRole::kNone) {
        return;
    }
    int seated = 0;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        seated += SeatOf(s).state != SeatState::kOpen ? 1 : 0;
    }
    Emptied();
    SessionLine(std::string("room: its session ended (") + why + "): the room emptied (" + std::to_string(seated) + " seats were taken)");
}

std::string SeatName(int seat) {
    if (seat < 1 || seat > kMaxPlayers || SeatOf(seat).name.empty()) {
        return "Player " + std::to_string(seat);
    }
    return SeatOf(seat).name;
}

const RoomNow &Room() {
    return g_room;
}

Playing RoomPlaying() {
    const std::uint32_t told = g_room.role == RoomRole::kJoiner ? g_room.room.may : 0;
    if (g_room.begun || g_room.room.start) {
        return {kMaxPlayers, g_room.room.monica_met, told};
    }
    const auto seated = std::ranges::count_if(g_room.room.seats, [](const LobbySeat &seat) { return seat.state != SeatState::kOpen; });
    return {static_cast<int>(seated), g_room.room.monica_met, told};
}

int RoomSeats() { // (as many as could play, were they all here)
    return std::min(PlayableCount({kMaxPlayers, g_room.room.monica_met, RoomPlaying().told}), kMaxPlayers);
}

int FirstPick(int seat) {
    const Playing game = RoomPlaying();
    const int     first = NextPlayable(-1, 1, game);
    for (int pick = first, tries = PlayableCount(game); tries > 0; --tries, pick = NextPlayable(pick, 1, game)) {
        if (!HeroHolder(pick, seat)) {
            return pick;
        }
    }
    return first;
}

int RoomMonster(int number) {
    const std::optional<Character> character = Character::FromNumber(number);
    return !character ? kNoMonster : g_room.role == RoomRole::kJoiner ? g_room.room.monsters[static_cast<std::size_t>(number)] : GamesMonster(*character);
}

WornItems RoomWorn(int number) {
    const std::optional<Character> character = Character::FromNumber(number);
    if (!character || !character->Person()) {
        return kWornUnknown;
    }
    return g_room.role == RoomRole::kJoiner && !g_room.begun ? g_room.room.worn[static_cast<std::size_t>(number)] : GamesWorn(*character);
}

std::optional<std::string> NoSeatWords(const session::LobbyRoom &room) {
    if (room.yours >= 1 && room.yours <= kMaxPlayers) {
        return std::nullopt;
    }
    const auto taken = std::ranges::count_if(room.seats, [](const LobbySeat &seat) { return seat.state != SeatState::kOpen; });
    if (taken < kMaxPlayers) { // (more could play, had they somebody to play)
        return "This game is full.\nEvery character is taken.";
    }
    return "This game is full."; // (DC1 messages.ipp "the host's lobby has no seat for this copy"; no word of seats to come: the owner, 12-26)
}

std::optional<int> HeroHolder(int hero, int seat) {
    if (hero < 0) {
        return std::nullopt;
    }
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (s != seat && SeatOf(s).state != SeatState::kOpen && SeatOf(s).hero == hero) {
            return s;
        }
    }
    return std::nullopt;
}

std::optional<int> ProfileHolder(const std::string &name, int seat) {
    if (name.empty()) {
        return std::nullopt;
    }
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (s != seat && SeatOf(s).state != SeatState::kOpen && SameProfile(SeatOf(s).name, name)) {
            return s;
        }
    }
    return std::nullopt;
}

std::vector<std::string> FreeProfiles(int seat) {
    std::vector<std::string> free;
    for (const std::string &profile : g_room.room.profiles) {
        if (!ProfileHolder(profile, seat)) {
            free.push_back(profile);
        }
    }
    return free;
}

// This copy's own Ready, refused (its hero or its profile another seat's, or no such hero): the want is cleared (the say no
// longer ready, never resent as ready), and view plays the refusal. One rule for every refusal (DC1 coop_lobby_messages.ipp
// refused, refuse_seq).
void WantRefused(const std::string &why) {
    if (g_room.mine.ready) {
        g_room.mine.ready = false;
        ++g_room.refused;
        SessionLine("this copy's Ready refused: " + why);
    }
}

bool AllReady() {
    bool any = false;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        if (SeatOf(s).state == SeatState::kChoosing) {
            return false;
        }
        any = any || SeatOf(s).state == SeatState::kReady;
    }
    return any;
}

void SetMine(const session::LobbySay &say) {
    g_room.mine = say;
    if (g_room.role == RoomRole::kHost) {
        std::string why;
        if (!RoomTake(1, say, &why) && say.ready) {
            WantRefused(why);
        }
    }
}

void RoomStart() {
    if (g_room.role == RoomRole::kHost && AllReady()) {
        g_room.room.start = true;
        ProfilesPlayed(g_room.room.seats); // (each profile remembers the hero it played: DC1 coop_lobby_draw.ipp's Start)
    }
}

std::optional<int> RoomSeat(const std::array<bool, kMaxPlayers> &kept) {
    for (const bool last : {false, true}) {
        for (int s = 1; s <= RoomSeats(); ++s) { // (seats past RoomSeats are never given, nor drawn)
            if (SeatOf(s).state == SeatState::kOpen && kept[static_cast<std::size_t>(s - 1)] == last) {
                SeatOf(s) = LobbySeat{SeatState::kChoosing, "", -1, -1};
                Note(SeatName(s) + " joined."); // (DC1 coop_lobby_messages.ipp: its seat taken, then again as it is named)
                return s;
            }
        }
    }
    return std::nullopt;
}

bool RoomTake(int seat, const session::LobbySay &say, std::string *why) {
    if (seat < 1 || seat > kMaxPlayers || SeatOf(seat).state == SeatState::kOpen) {
        *why = "no such seat";
        return false;
    }
    ++g_room.heard;
    LobbySeat &taken = SeatOf(seat);
    const std::array<int, kOutfitBoxesMost> steps = StepsSaid(seat, say);
    taken.hover = MayPlay(say.hero, RoomPlaying()) ? say.hero : -1; // (whatever is refused below, its slot shows the hero its player is on)
    // A profile is one seat's (DC1 coop_lobby_profiles.ipp Name, NameInUse: one bag per profile), spelt as the host keeps it.
    const std::string name = ProfileSpelling(say.profile);
    if (const std::optional<int> holder = ProfileHolder(name, seat)) {
        *why = "profile " + name + " is seat " + std::to_string(*holder) + "'s";
        taken.state = SeatState::kChoosing;
        taken.hero = -1;
        return false;
    }
    if (!name.empty() && taken.name.empty() && g_room.role == RoomRole::kHost && seat != g_room.room.yours) {
        Note(name + " joined."); // (a joiner's seat named: DC1 coop_lobby_messages.ipp, its Name taken)
    }
    taken.name = name;
    if (!name.empty() && g_room.role == RoomRole::kHost) { // a new name: kept, and listed at once (DC1's list is the kept profiles)
        ProfileMade(name);
        std::vector<std::string> &listed = g_room.room.profiles;
        if (session::NameFits(name) && listed.size() < session::kLobbyProfilesMost &&
            std::none_of(listed.begin(), listed.end(), [&](const std::string &p) { return SameProfile(p, name); })) {
            listed.push_back(name);
        }
    }
    if (say.hero >= 0 && !MayPlay(say.hero, RoomPlaying())) {
        *why = "nobody may play character " + std::to_string(say.hero);
        taken.state = SeatState::kChoosing;
        taken.hero = -1;
        return false;
    }
    // The seat's hero is its pick, the hero it is ready on; the hero under a choosing player's cursor is its hover and
    // holds nothing (DC1 coop_lobby.hpp: a seat's hover and its pick, "a locked member is nobody else's";
    // DCO2-NEW-coop-s7-lobby-pick-profiles).
    if (!say.ready) {
        taken.state = SeatState::kChoosing;
        taken.hero = -1;
        for (int box = 0; box < kOutfitBoxesMost; ++box) {
            if (steps[static_cast<std::size_t>(box)] != 0 && Changes(seat)) {
                OutfitStep(taken.hover, box, steps[static_cast<std::size_t>(box)], WearerOf(seat));
            }
        }
        return true;
    }
    if (const std::optional<int> holder = HeroHolder(say.hero, seat)) {
        *why = "hero held by seat " + std::to_string(*holder);
        taken.state = SeatState::kChoosing;
        taken.hero = -1;
        return false;
    }
    taken.hero = say.hero;
    taken.state = say.ready && say.hero >= 0 ? SeatState::kReady : SeatState::kChoosing;
    return true;
}

session::LobbyRoom RoomFor(int seat) {
    session::LobbyRoom room = g_room.room;
    room.yours = seat;
    for (int s = 1; s <= kMaxPlayers; ++s) {
        for (int box = 0; box < kOutfitBoxesMost; ++box) {
            room.seats[static_cast<std::size_t>(s - 1)].changes |= static_cast<std::uint8_t>(RoomMayChange(s, box) ? 1u << box : 0u);
        }
    }
    for (int number = 0; number < Character::kCount; ++number) {
        if (MayPlay(number, {kMaxPlayers, room.monica_met})) {
            room.may |= 1u << number;
            room.monsters[static_cast<std::size_t>(number)] = static_cast<std::int16_t>(RoomMonster(number));
        }
    }
    for (std::size_t hero = 0; hero < room.worn.size(); ++hero) {
        room.worn[hero] = RoomWorn(static_cast<int>(hero));
    }
    if (g_room.begun && seat != g_room.room.yours) { // a game under way: start is each seat's own, once it is ready (s8-drop-in;
        const bool ready = seat >= 1 && seat <= kMaxPlayers && SeatOf(seat).state == SeatState::kReady; // DC1 FEATURES.md:66)
        room.waits = ready ? g_room.waits[static_cast<std::size_t>(seat - 1)] : JoinWait::kNone;
        room.start = ready && room.waits == JoinWait::kNone;
    }
    return room;
}

void RoomLeave(int seat, bool lost) {
    if (seat >= 1 && seat <= kMaxPlayers && seat != g_room.room.yours && SeatOf(seat).state != SeatState::kOpen) {
        Note(SeatName(seat) + (lost ? " lost connection." : " left.")); // (DC1 coop_lobby_seats.ipp Leave; messages.ipp kSilence)
        SeatOf(seat) = LobbySeat{};
        g_room.stepped[seat - 1] = {};
        if (g_room.role == RoomRole::kHost && g_room.mine.hero >= 0 && !MayPlay(g_room.mine.hero, RoomPlaying())) { // (alone again: Monica is not offered)
            session::LobbySay mine = g_room.mine;
            mine.hero = NextPlayable(-1, 1, RoomPlaying());
            mine.ready = false; // (never a Ready on a hero nobody pressed it for)
            SessionLine("room: the host is alone again: its pick is character " + std::to_string(mine.hero));
            SetMine(mine);
        }
    }
}

void RoomWaits(int seat, JoinWait waits) {
    if (seat >= 1 && seat <= kMaxPlayers) {
        g_room.waits[static_cast<std::size_t>(seat - 1)] = waits;
    }
}

void RoomBack(int seat, const session::LobbySeat &was) {
    if (seat >= 1 && seat <= kMaxPlayers) {
        SeatOf(seat) = was;
        SessionLine("room: player " + std::to_string(seat) + " is back: its seat its own again");
    }
}

void RoomPlays(int seat, int character) {
    if (seat >= 1 && seat <= kMaxPlayers && SeatOf(seat).state == SeatState::kReady) {
        SeatOf(seat).hero = SeatOf(seat).hover = character;
    }
}

void RoomHeard(const session::LobbyRoom &room) {
    if (g_room.role != RoomRole::kJoiner) {
        return;
    }
    if (const std::optional<std::string> words = NoSeatWords(room)) { // the host's room has no seat for this copy: out, said why
        SessionLine("room: no seat for this copy (" + std::to_string(RoomSeats()) + " seats)");
        JoinNoSeat(*words);
        RoomEnd();
        return;
    }
    if (room.waits != JoinWait::kNone && room.waits != g_room.room.waits) {
        SessionLine("room: this copy waits: " + std::string(JoinWaitLineOf(room.waits).log));
    }
    g_room.room = room;
    ++g_room.heard;
    LocalSeatsHeard();
    const int yours = room.yours;
    // The first room this copy hears has its seat ready: it played in this game, and its game was started anew. Its choice is that one; the
    // start comes with it, or the lobby says why it waits (DC1: a returning player's seat as it was, no card).
    if (g_room.heard == 1 && !g_room.mine.ready && SeatOf(yours).state == SeatState::kReady) {
        g_room.mine.profile = SeatOf(yours).name;
        g_room.mine.new_profile = false;
        g_room.mine.hero = SeatOf(yours).hero;
        g_room.mine.ready = true;
        SessionLine("room: this copy's player is back in seat " + std::to_string(yours) + " as " + SeatOf(yours).name);
    }
    if (yours >= 1 && yours <= kMaxPlayers && SeatOf(yours).state == SeatState::kChoosing && g_room.mine.ready) {
        if (const std::optional<int> holder = HeroHolder(g_room.mine.hero, yours)) { // (the host took another seat's Ready first)
            WantRefused("hero held by seat " + std::to_string(*holder));
        } else if (const std::optional<int> named = ProfileHolder(g_room.mine.profile, yours)) {
            WantRefused("profile " + g_room.mine.profile + " is seat " + std::to_string(*named) + "'s");
        }
    }
}

void RoomBegun(bool begun) {
    g_room.begun = begun;
    if (begun && split::HandOverNow() == split::HandOver::kStarting) { // (the split window takes this copy's picture: present)
        split::SetHandOver(split::HandOver::kBegun);
    }
}

bool RoomBegun() {
    return g_room.begun;
}

void SessionLine(const std::string &line) {
    CT_LOG_INFO(Main, "coop: {}", line);
}

std::filesystem::path SessionLogFile() {
    return LogFilePath();
}

} // namespace coop::lobby
