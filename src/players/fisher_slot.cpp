// fisher_slot.cpp: a player's own fishing (fisher_slot.hpp). Jep, 2026-12-26. The words are listed at the ends of the game's own files
// (fishing_words.ipp, fishing_line_words.ipp, sub_game_words.ipp) and change places as an own event's do (word_slots.hpp).
#include "coop/players/fisher_slot.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <span>
#include <tuple>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/players.hpp"
#include "coop/players/read_queue.hpp"
#include "coop/players/word_slots.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop::fisher {
namespace {

constexpr std::size_t kSlotBytes = 16 * 1024; // (some 9.5 KB by the build's map; Words checks it)

// SHARED, lifetime: zone. By its player's row: whether it fishes and, outside its passes, its fishing's words; inside one, the place's.
// Written by the step's passes alone. Summed: the player part "own fishing" (the words fishing_words.ipp names); the rest sum: carried.
// held: loaded here for a state that is not put yet, so nobody sees it run; the state's own bytes take the mark away (fishing_as_giver.ipp).
// order: StartedAs: who comes back loads the fishings as they started (the sounds' two banks lie in the memory of who started last).
// window: the scene's window 1, in which the game shows a catch: two who land a fish at once each read their own.
struct FisherSlot {
    bool                      fishes = false, held = false;
    int                       order = 0;
    alignas(16) unsigned char aside[kSlotBytes]{};
    alignas(16) unsigned char window[sizeof(ClsMes) + 32]{};
};
FisherSlot g_fisher_slots[kMaxPlayers];
// SHARED, lifetime: zone. By the player's row: the five arenas of its fishing. The first row's are the game's own, so what one player fishes lies where it
// always did. sum: none: carried (the arenas' own numbers are compared as a state goes in: state arena_leases.cpp).
// load, menu: what a later row's fishing is started with (SubGameInfo::load_buff, menu_buff), on its row's room; town: what the game's own start binds
// to the first row's memory, unused by a later one's.
struct FisherArenas {
    mgCMemory bait, sounds, moves, read, fish, load, menu, town;
};
FisherArenas g_fisher_arenas[kMaxPlayers];
// SHARED, lifetime: zone. By the player's row, what its fishing has asked to be read, the same files on every copy (g_event_reads' way): a start, a cast and a
// bite each empty the queue as they ask (fishing.cpp StartReadBG), so with one for all a fisher's dropped what another's loader had not taken yet. In the
// game's place while its words are. sum: none: carried by none (each is a file every copy asks for by itself, and a state put here drops it).
reads::Queue g_fisher_reads[kMaxPlayers];
// SHARED, lifetime: tick. Whose pass runs.
std::optional<PlayerNo> g_fisher_in;

// DC1's fishing players have 4 MB each (coop_eventslots.cpp g_parked_arena); here the files read lie in the second part, as in the town's menu memory.
constexpr int kLoadQuadwords = 131072, kMenuQuadwords = 262144;
// SHARED, lifetime: floor. The rooms of the rows after the first, on the town's or the dungeon's arena. sum: none: carried.
struct FisherRooms {
    mgCMemory rows[kMaxPlayers - 1];
};
FisherRooms g_fisher_rooms;

// SHARED, lifetime: tick. Whose catch's window the scene has outside that one's pass: round a copy's draw of the place alone (WindowIn to WindowOut), so
// at every step of every copy nobody's, as g_fisher_in between two passes.
std::optional<PlayerNo> g_window_shown;

// SHARED, lifetime: tick. From ReplayPrevBGM to CoopSeamFishingOver, both in one sgExitFishing: the game's note that the fishing's song was loaded.
struct SongKept {
    int *flag = nullptr;
    int  was = 0;
};
SongKept g_song_kept;

FisherSlot &SlotOf(PlayerNo player) {
    return g_fisher_slots[player.row()];
}

// Every word of one fishing, in the one order every copy exchanges them. None starts as the place's: plain ones start at zero, as the game's own do
// in a new process, so what somebody fished before a session is in nobody's.
struct List {
    words::Fields                                                          fields;
    std::array<const char *, std::tuple_size_v<decltype(words::Fields::list)>> summed{}; // (its name in the checksum, by the word's place in the list)
};
List Listed() {
    List                  whole;
    words::Fields        &fields = whole.fields;
    const words::WordSink sink{&whole, [](void *to, void *at, unsigned long long bytes, words::WordMake make, words::WordMake drop, const char *summed) {
                                   words::Fields &list = static_cast<List *>(to)->fields;
                                   static_cast<List *>(to)->summed[static_cast<std::size_t>(list.count)] = summed;
                                   words::AddBytes(list, at, bytes);
                                   words::Field &field = list.list[static_cast<std::size_t>(list.count - 1)];
                                   field.make = make;
                                   field.drop = drop;
                               }};
    words::AddFishingWords(sink);
    words::AddFishingLineWords(sink);
    words::AddSubGameWords(sink);
    for (int i = 0; i < fields.count; ++i) {
        if (words::Field &field = fields.list[static_cast<std::size_t>(i)]; field.make == nullptr) {
            field.make = [](unsigned char *at, std::size_t bytes) { std::memset(at, 0, bytes); };
        }
    }
    return whole;
}

const List &Whole() {
    static const List whole = Listed(); // CONST: the addresses of the game's own statics
    return whole;
}

const words::Fields &Words() {
    return Whole().fields;
}

// The scene's window a catch is shown in (fishing.cpp GetMessage(1)).
words::Fields WindowWords() {
    words::Fields fields;
    CScene *const scene = PlaceScene();
    if (ClsMes *const mes = scene != nullptr ? scene->GetMessage(1) : nullptr; mes != nullptr) {
        words::AddWindow(fields, *mes);
    }
    return fields;
}

void ExchangeSlot(PlayerNo player) {
    words::Exchange(Words(), SlotOf(player).aside);
    reads::Exchange(g_fisher_reads[player.row()]);
    if (g_window_shown != player) { // (else it is in already)
        words::Exchange(WindowWords(), SlotOf(player).window);
    }
}

void DropSlot(PlayerNo player) {
    words::Drop(Words(), SlotOf(player).aside);
    reads::EndAndBack(g_fisher_reads[player.row()]);
    DropReads(player);
    words::Drop(WindowWords(), SlotOf(player).window);
    SlotOf(player) = FisherSlot{}; // (an old name of a loaded thing in it would count as in use for one who comes: reached.hpp)
}

// The arena of the player whose pass runs.
mgCMemory &Arena(mgCMemory *words::FishingArenas::*games, mgCMemory FisherArenas::*own) {
    if (!g_fisher_in || g_fisher_in->row() == 0) {
        return *(words::FishingArenasOfGame().*games);
    }
    return g_fisher_arenas[g_fisher_in->row()].*own;
}

// The player's fishing and what the globals hold change places; whoever does not fish has none.
void Change(std::optional<PlayerNo> player) {
    if (player && SlotOf(*player).fishes) {
        ExchangeSlot(*player);
    }
}

void Part(PlayerNo player, state::Fields &fields) {
    const int fishes = SlotOf(player).fishes ? 1 : 0;
    fields.Field("fishes", &fishes, sizeof fishes);
    // (a sum is taken between two passes: the words lie aside)
    const unsigned char *aside = SlotOf(player).aside;
    for (std::size_t i = 0; i < static_cast<std::size_t>(Words().count); ++i) {
        const words::Field &word = Words().list[i];
        if (fishes != 0 && Whole().summed[i] != nullptr) {
            fields.Field(Whole().summed[i], aside, word.bytes);
        }
        aside += word.Room();
    }
}

} // namespace

void Start() {
    if (const std::size_t bytes = words::Bytes(Words()); bytes > kSlotBytes) {
        LogLine("players: CHECK a fishing's words take %zu bytes, over %zu\n", bytes, kSlotBytes);
        std::abort();
    }
    state::AddPlayerPart("own fishing", Part);
}

void PassIn(PlayerNo player) {
    g_fisher_in = player;
    Change(player);
}

void PassOut(PlayerNo player) {
    FisherSlot &slot = SlotOf(player);
    if (slot.fishes && words::SubGameWord() == SUBGAME_FISHING) {
        ExchangeSlot(player);
    } else if (slot.fishes) { // (it ended in this pass)
        DropSlot(player);
    }
    g_fisher_in.reset();
}

void Begins() {
    if (g_fisher_in && !SlotOf(*g_fisher_in).fishes) {
        words::Make(Words(), SlotOf(*g_fisher_in).aside);
        words::Make(WindowWords(), SlotOf(*g_fisher_in).window);
        DropReads(*g_fisher_in);
        reads::Exchange(g_fisher_reads[g_fisher_in->row()]); // (none asked for yet; the place's lie aside)
        if (ClsMes *const mes = PlaceScene() != nullptr ? PlaceScene()->GetMessage(1) : nullptr; mes != nullptr) { // (shut, whatever the place's shows)
            mes->mes_no = -1;
            mes->text_ptr = nullptr;
            mes->open = 0;
        }
        int last = 0;
        for (const FisherSlot &slot : g_fisher_slots) {
            last = slot.fishes ? std::max(last, slot.order) : last;
        }
        SlotOf(*g_fisher_in).order = last + 1;
        SlotOf(*g_fisher_in).fishes = true;
    }
}

void StartsWith(SubGameInfo &info) {
    if (!g_fisher_in) {
        return;
    }
    const auto row = g_fisher_in->row();
    if (AnotherFishes()) {
        info.keep_bgm = 1; // (the game's own word for a start while the fishing's song plays: the one before it was noted by who fished first)
    }
    if (row == 0) { // (the game's own memory: a town's as its close hands it, a floor's the scene's stack 5)
        return;
    }
    mgCMemory &room = g_fisher_rooms.rows[row - 1];
    if (room.stack == nullptr) {
        LogLine("players: CHECK player %d fishes with no room of its own\n", g_fisher_in->number());
        return;
    }
    FisherArenas &own = g_fisher_arenas[row];
    own.load.stSetBorrowedBuffer(room, std::span<u_long128>(room.stack, kLoadQuadwords));
    own.menu.stSetBorrowedBuffer(room, std::span<u_long128>(room.stack + kLoadQuadwords, kMenuQuadwords));
    info.load_buff = &own.load;
    info.menu_buff = &own.menu;
}

int BlocksPast() {
    return g_fisher_in ? static_cast<int>(g_fisher_in->row()) * kFishingBlocks : 0;
}

bool AnothersBlock(int block) {
    const CScene *const scene = g_fisher_in ? PlaceScene() : nullptr;
    const int           past = scene != nullptr ? block - scene->tex_block_base : -1;
    if (past < 0 || past >= kMaxPlayers * kFishingBlocks) {
        return false;
    }
    const std::size_t row = static_cast<std::size_t>(past / kFishingBlocks);
    return row != g_fisher_in->row() && g_fisher_slots[row].fishes;
}

bool AnotherFishes() {
    for (const PlayerNo player : AllPlayers()) {
        if (player != g_fisher_in && SlotOf(player).fishes) {
            return true;
        }
    }
    return false;
}

void Hold(PlayerNo player, bool held) {
    SlotOf(player).held = held;
}

bool Held(PlayerNo player) {
    return SlotOf(player).held;
}

bool AnyHeld() {
    return std::ranges::any_of(g_fisher_slots, &FisherSlot::held);
}

void WindowIn(PlayerNo player) {
    if (!g_fisher_in && !g_window_shown && SlotOf(player).fishes) {
        words::Exchange(WindowWords(), SlotOf(player).window);
        g_window_shown = player;
    }
}

void WindowOut() {
    if (g_window_shown) {
        words::Exchange(WindowWords(), SlotOf(*g_window_shown).window);
        g_window_shown.reset();
    }
}

void StepWindow() {
    if (ClsMes *const mes = g_fisher_in && PlaceScene() != nullptr ? PlaceScene()->GetMessage(1) : nullptr; mes != nullptr) {
        mes->Step();
    }
}

std::optional<PlayerNo> WindowOwner() {
    return g_fisher_in && SlotOf(*g_fisher_in).fishes ? g_fisher_in : g_window_shown;
}

void RoomsReserved(mgCMemory *arena) {
    ResetRooms();
    for (mgCMemory &room : g_fisher_rooms.rows) {
        u_long128 *const memory = arena != nullptr ? arena->stAlloc64(kLoadQuadwords + kMenuQuadwords) : nullptr;
        if (memory == nullptr) {
            LogLine("players: CHECK no memory for a further player's fishing\n");
            return;
        }
        room.stSetChildBuffer(*arena, memory, kLoadQuadwords + kMenuQuadwords);
    }
    LogLine("players: rooms for %d further fishings (arena %d of %d quadwords used)\n", kMaxPlayers - 1, arena->stGetUsed(), arena->stGetSize());
}

void ViewIn(PlayerNo player) {
    g_fisher_in = player;
    Change(player);
}

void ViewOut() {
    Change(g_fisher_in);
    g_fisher_in.reset();
}

void With(PlayerNo player, const std::function<void()> &block) {
    const std::optional<PlayerNo> was = g_fisher_in;
    if (was == player) {
        block();
        return;
    }
    Change(was);
    g_fisher_in = player;
    Change(player);
    block();
    Change(player);
    g_fisher_in = was;
    Change(was);
}

std::optional<PlayerNo> In() {
    return g_fisher_in;
}

std::optional<PlayerNo> First() {
    for (const PlayerNo player : AllPlayers()) {
        if (fisher::Fishes(player)) { // (coop::Fishes asks the taker: players.hpp)
            return player;
        }
    }
    return std::nullopt;
}

bool Fishes(PlayerNo player) {
    return SlotOf(player).fishes;
}

int StartedAs(PlayerNo player) {
    return SlotOf(player).order;
}

bool AnyFishes() {
    return std::ranges::any_of(g_fisher_slots, &FisherSlot::fishes);
}

void Reset(PlayerNo player) {
    With(player, [&] { // (in whoever's pass that is asked)
        if (SlotOf(player).fishes) { // (what it owns goes)
            DropSlot(player);
        }
        SlotOf(player) = FisherSlot{};
    });
}

// What a fishing still waited to read goes with it.
void DropReads(PlayerNo player) {
    std::ranges::fill(g_fisher_reads[player.row()], nullptr);
}

void ResetArenas(PlayerNo player) {
    FisherArenas &own = g_fisher_arenas[player.row()];
    for (mgCMemory *const arena : {&own.bait, &own.sounds, &own.moves, &own.read, &own.fish, &own.load, &own.menu, &own.town}) {
        arena->stSetBuffer(nullptr, 0);
    }
}

void ResetRooms() {
    for (mgCMemory &room : g_fisher_rooms.rows) {
        room.stSetBuffer(nullptr, 0);
    }
}

void ResetWindowShown() {
    g_window_shown.reset();
}

void ResetIn() {
    g_fisher_in.reset();
}

} // namespace coop::fisher

using coop::fisher::Arena;
using coop::fisher::FisherArenas;
using coop::words::FishingArenas;

// TownMenuFishingStart (editloop.cpp), its FishingBuff: what is left of the first row's hero's memory. Who fishes in a later row binds nothing there, where
// the first row's fishing may run.
mgCMemory &CoopSeamTownFishingRoom() {
    const std::optional<coop::PlayerNo> in = coop::fisher::In();
    return in && in->row() != 0 ? coop::fisher::g_fisher_arenas[in->row()].town : FishingBuff;
}

// ReplayPrevBGM (fishing.cpp), first: non-zero while another still fishes: the song stays, and so does the game's note that it was loaded, which this
// fishing's end clears next: the last one's end puts the place's song back (DC1 DCO-02).
int CoopSeamFishingSongStays(int *read) {
    const bool stays = coop::fisher::In() && coop::fisher::AnotherFishes();
    coop::fisher::g_song_kept = stays ? coop::fisher::SongKept{read, *read} : coop::fisher::SongKept{};
    return stays ? 1 : 0;
}

// A fishing that ended (s10-fished-before). Its rod, float, hook and the hero's fishing moves lay on, live, till the next fishing or the next
// load of the hero's body, and fishing.cpp's own words still name them, so the state counted them as in use: a copy that had not loaded that
// fishing took no state in from one where somebody had ever fished. The memory a town's fishing loads into is an arena of its own
// (editloop.cpp TownMenuFishingStart); a floor's is the scene's stack 5, which only begins anew, and only while the fishing's own lie in it.
// The two ports have one bank each, in the memory of whoever started last: while another fishes on, this one's stays as it is, and the last one's end
// stops both ports and gives every row's back.
void CoopSeamFishingOver(const SubGameInfo *info, mgCMemory &bait, mgCMemory &sounds, mgCMemory &fish, mgCMemory &moves, mgCMemory &read) {
    using coop::fisher::g_song_kept;
    mgCMemory &first = *coop::words::FishingArenasOfGame().sounds; // (the first row's, asked before anything of it goes: whether a floor's stack 5 is a fishing's still)
    const bool lies = dc2::memory::ArenaLifetime::Capture(first).IsLive();
    for (mgCMemory *const own : {&bait, &fish, &moves, &read}) {
        own->stSetBuffer(nullptr, 0);
    }
    if (g_song_kept.flag != nullptr) {
        *g_song_kept.flag = g_song_kept.was;
        g_song_kept = {};
        return;
    }
    // (a sound whose bank is gone can no longer be stopped by its number (snd_mngr.cpp sndSeStop): a reel that turns as another player's door ends the
    // fishing is stopped first, as sgRestartFishing stops both ports, which are the fishing's own while it runs)
    sndSeAllStop(SND_PORT_ENEMY);
    sndSeAllStop(SND_PORT_MENU);
    sounds.stSetBuffer(nullptr, 0);
    first.stSetBuffer(nullptr, 0);
    if (info->dungeon == 0) {
        info->load_buff->stSetBuffer(nullptr, 0);
        FishingBuff.stSetBuffer(nullptr, 0);
    } else if (mgCMemory *const stack = lies ? info->scene->GetStack(5) : nullptr; stack != nullptr) {
        info->scene->AssignStack(5); // (as the fishing's own start did: whoever still has a thing there lets go of it first)
    }
    for (FisherArenas &own : coop::fisher::g_fisher_arenas) {
        own.sounds.stSetBuffer(nullptr, 0);
        own.load.stSetBuffer(nullptr, 0);
    }
}

mgCMemory &CoopSeamFishingBaitArena() {
    return Arena(&FishingArenas::bait, &FisherArenas::bait);
}
mgCMemory &CoopSeamFishingSoundsArena() {
    return Arena(&FishingArenas::sounds, &FisherArenas::sounds);
}
mgCMemory &CoopSeamFishingMovesArena() {
    return Arena(&FishingArenas::moves, &FisherArenas::moves);
}
mgCMemory &CoopSeamFishingReadArena() {
    return Arena(&FishingArenas::read, &FisherArenas::read);
}
mgCMemory &CoopSeamFishingFishArena() {
    return Arena(&FishingArenas::fish, &FisherArenas::fish);
}

// SHARED, lifetime: tick. The fishing's own step gives its loader a turn now.
static bool g_fishing_loads = false;

static bool PlainGame() {
    return !coop::Resident() || !coop::ResidentHolds();
}

void CoopSeamFishingLoads(int own_step) {
    g_fishing_loads = own_step != 0 && !PlainGame();
    if (g_fishing_loads) {
        SwitchGamePadThread(); // (the turn the read of a pad gave it each frame, given here: it is loaded as soon as ever)
    }
}

// The loader is a thread of the pads' priority, so every read of a pad gave it a turn too (gamepad.cpp SwitchGamePadThread), outside every player's pass. What it loads
// "the player" (fishing.cpp: MainChara, on a floor the rod's moves) then went on the body that rests in the scene, whoever fished. And a turn is every ready
// thread's, so each of two loaders goes on only while its own fishing's words, body and queue of reads are in: known by the memory it reads into (the port's
// GetThreadId answers 0 to all). Its first turn is in the step that makes it (fishing.cpp sgLoopFishing 2 and 3). The plain game has one player.
void CoopSeamFishingLoader(int (*turn)(), const u_long128 *its, u_long128 *(*now)()) {
    while (!PlainGame() && (!g_fishing_loads || now() != its)) {
        turn();
    }
}
