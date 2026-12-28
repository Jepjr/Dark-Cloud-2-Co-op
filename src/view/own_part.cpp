// own_part.cpp: a player's own part and what it asks of the world (view.hpp BeginOwnPart; plan.md a11; design-principles A3,
// B1, B2; DCO2-NEW-coop-s7-own-commands). Jep, 2026-12-09. Nothing here draws.
// A player's own part runs the game's own routines (its menu's open, keys and close, its quick-loadout panel) on the copy that
// draws the player alone, at that copy's own pace (menu.cpp begins and ends it). What such a routine writes of the world would
// be that copy's alone, so it is not written there: the game's own call that would write it becomes the player's ask (the
// menu's UserDataRefresh at its open and every 25th menu frame: the townsfolk's points and refresh hour, the aquarium's hours,
// the items' timers, all in the save), which goes to the step with the player's input (players PlayerAsks; over a link a
// command with its frame's input) and which every copy's step runs in the player's pass on one tick (players RunWorldAsks).
// The game's statics a part keeps for itself (MenuMainKey's refresh_cnt, which the step's own runs of the menu's keys also
// count: the hero change; MenuSeiton's sort_top_type, which each Select on an item page starts from: the bag-full page's too, a town's
// own) hold the player's own values inside its part and the world's outside it, so a copy's own menu never moves a count the step reads. With no member (the plain game) every call here is the game's own.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp" // MENU_ITEM_MOVE_INFO: an item set on its way (CoopSeamMoveTake)
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

struct OwnStatic {
    unsigned char *address = nullptr;
    int            size = 0;
    std::string    name; // (as its routine hands it in: an anchor names it so)
};
// LOCAL, lifetime: process. The game's statics an own part keeps for itself, as their routines hand them in
// (CoopSeamOwnStatic): where each is and its size. Each player's own bytes of each are its own row's (PlayerOwnRow).
struct OwnStatics {
    std::vector<OwnStatic> list;
};
OwnStatics g_own_statics;

// The own statics an anchor carries, in this order: their world's values (outside every own part, as the step's own runs of
// their routines count them), so a copy that takes an anchor counts on from the leader's count and not its own (a copy that
// comes back had its first time's; s7-drop-hold). A static not handed in yet holds its initializer: `first`, its bytes.
struct Carried {
    const char   *name;
    int           size;
    unsigned char first[2];
};
constexpr Carried kCarried[] = {{"MenuMainKey refresh_cnt", 1, {0, 0}}, {"MenuSeiton sort_top_type", 2, {1, 0}}};

// SHARED, lifetime: link (an anchor's take to its static's first hand-in; emptied at the link's open and close:
// ResetOwnStaticsPending). The world's values an anchor gave statics this copy's routines had not handed in yet: written at the
// hand-in, before any own part takes it in.
struct PendingStatics {
    std::vector<unsigned char> bytes[std::size(kCarried)];
};
PendingStatics g_pending_statics;

// LOCAL, lifetime: tick (a part begins and ends inside one frame). The own part that runs now: its player and, for each own
// static its routines handed in during it, the world's bytes it holds outside the part.
struct OwnPartNow {
    std::optional<PlayerNo>                                 player;
    std::vector<std::pair<int, std::vector<unsigned char>>> world; // (index into g_own_statics.list, the world's bytes)
    bool                                                    sorted = false; // its page sorts the bag: that is one act, its exchanges none
    OwnFadeSwap                                             fade;  // the screen fade its Begin swapped in (own_effects.cpp)
};
OwnPartNow g_own_part;

// LOCAL, lifetime: process (the game's queue is the copy's from its start to its end: CoopSeamReadQueue). The copy's one
// background-read queue (dataread.cpp owned_bg_slots): the slots StartReadBG empties, LoadFileBG fills, ReadBGSync polls and
// FindBackgroundRead names by place (DCO2-NEW-coop-s7-own-menu-reads; DC1 coop-invcrash). The game reads through it for its
// world and for its menu alike: it stands the world while its menu is open, so the two never meet. Beside a player's own
// part the world runs on: the part's StartReadBG cancelled the world's reads on that copy, its pending reads held the
// world's ReadBGSync and took the slots the world's preloads wanted, and a world read in the menu's place stood in for the
// menu's file. A player's own part reads through a queue of its own, the game's size, exchanged with the game's slots where
// the part begins and ends: the game's read code runs unchanged on whichever slots are in.
struct ReadQueue {
    std::shared_ptr<dc2::io::FileReadState> *slots = nullptr; // the game's slots, as DataReadIndex handed them in
    int                                      count = 0;
};
ReadQueue g_read_queue;

// LOCAL, lifetime: session (a player's from its first own part to its leave: ResetOwnReads, the record registry's line). Each player's own queue on this copy, its
// reads as its last part left them (empty until its first part reads), and whether it is in the game's slots now.
struct OwnReads {
    std::array<std::vector<std::shared_ptr<dc2::io::FileReadState>>, kMaxPlayers> queue;
    std::optional<PlayerNo>                                                       in;
};
OwnReads g_own_reads;

// The player's own queue in the game's slots, the world's kept in its place (an exchange: no read is copied or dropped).
void OwnReadsIn(PlayerNo player) {
    if (g_read_queue.slots == nullptr || g_own_reads.in || SwitchOn(TestSwitch::kMenuReadsWorld)) {
        return; // (no queue handed in, or the twin: the part reads through the world's queue, as the game's menu does)
    }
    auto &mine = g_own_reads.queue[static_cast<std::size_t>(player.row())];
    mine.resize(static_cast<std::size_t>(g_read_queue.count));
    std::swap_ranges(mine.begin(), mine.end(), g_read_queue.slots);
    g_own_reads.in = player;
}

// The world's queue back in the game's slots, the player's kept as its part left it.
void OwnReadsOut() {
    if (!g_own_reads.in) {
        return;
    }
    auto &mine = g_own_reads.queue[static_cast<std::size_t>(g_own_reads.in->row())];
    std::swap_ranges(mine.begin(), mine.end(), g_read_queue.slots);
    g_own_reads.in.reset();
}

int IndexOf(const unsigned char *address) {
    for (std::size_t i = 0; i < g_own_statics.list.size(); ++i) {
        if (g_own_statics.list[i].address == address) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// The static's own value for the part's player in, the world's kept (the player's first part starts from the world's).
void OwnIn(int index) {
    const OwnStatic &own = g_own_statics.list[static_cast<std::size_t>(index)];
    for (const auto &held : g_own_part.world) {
        if (held.first == index) {
            return; // (in already)
        }
    }
    g_own_part.world.emplace_back(index, std::vector<unsigned char>(own.address, own.address + own.size));
    std::vector<std::vector<unsigned char>> &mine = OwnRow(*g_own_part.player).own_statics;
    if (mine.size() <= static_cast<std::size_t>(index)) {
        mine.resize(static_cast<std::size_t>(index) + 1);
    }
    const std::vector<unsigned char> &bytes = mine[static_cast<std::size_t>(index)];
    if (bytes.size() == static_cast<std::size_t>(own.size)) {
        std::memcpy(own.address, bytes.data(), bytes.size());
    }
}

// Every own static the part took in: the player's value kept as its own, the world's back.
void OwnOut() {
    for (const auto &held : g_own_part.world) {
        const OwnStatic &own = g_own_statics.list[static_cast<std::size_t>(held.first)];
        OwnRow(*g_own_part.player).own_statics[static_cast<std::size_t>(held.first)].assign(own.address, own.address + own.size);
        std::memcpy(own.address, held.second.data(), held.second.size());
    }
    g_own_part.world.clear();
}

// The own-write guard (DC2_OWN_GUARD, a row's or a debug run's setting, never a player's): an own part runs on one copy alone, so
// nothing the step sums may change in it (DCO2-NEW-coop-s7-own-commands, -s7-world-hold). Every summed field as it was where
// the part began is compared where it ends; a field that changed is said with its part and field: "1" ends the copy at the
// first (exit 6: the row's red names it), "list" says each one once and goes on.
// LOCAL, lifetime: process. The setting, read once.
struct OwnGuardSetting {
    bool configured = false;
    int  mode = 0; // 0 off, 1 end at the first write, 2 list each write once
    std::vector<std::string> said; // (list) "<site>|<part>|<field>" said already
};
OwnGuardSetting g_guard_setting;

// LOCAL, lifetime: tick (a part begins and ends in one frame). The span the guard watches now: where, whose, the fields before.
struct OwnGuardSpan {
    const char                   *site = nullptr;
    int                           player = 0; // (its number, for the line alone)
    std::vector<SummedField>      before;
};
OwnGuardSpan g_guard_span;

int GuardMode() {
    if (!g_guard_setting.configured) {
        g_guard_setting.configured = true;
        const char *mode = std::getenv("DC2_OWN_GUARD");
        g_guard_setting.mode = mode == nullptr ? 0 : std::strcmp(mode, "1") == 0 ? 1 : std::strcmp(mode, "list") == 0 ? 2 : 0;
    }
    return g_guard_setting.mode;
}

void GuardSays(const OwnGuardSpan &span, const std::string &part, const std::string &field) {
    const std::string key = std::string(span.site) + "|" + part + "|" + field;
    if (std::find(g_guard_setting.said.begin(), g_guard_setting.said.end(), key) != g_guard_setting.said.end()) {
        return;
    }
    g_guard_setting.said.push_back(key);
    coop::LogLine("own-guard: WRITE %s of player %d: part %s, field %s changed\n", span.site,
                  span.player, part.c_str(), field.c_str());
    if (g_guard_setting.mode == 1) {
        coop::LogSettle(); // (std::_Exit runs no exit handler: the line written first)
        std::_Exit(6);
    }
}

} // namespace

void OwnGuardBegin(PlayerNo player, const char *site) {
    if (GuardMode() == 0 || g_guard_span.site != nullptr) {
        return; // (off, or inside a span already: the outer one watches)
    }
    g_guard_span = OwnGuardSpan{site, player.number(), SummedFields()};
}

void OwnGuardEnd(const char *site) {
    if (g_guard_span.site == nullptr || std::strcmp(g_guard_span.site, site) != 0) {
        return;
    }
    const OwnGuardSpan span = std::move(g_guard_span);
    g_guard_span = OwnGuardSpan{};
    const std::vector<SummedField> after = SummedFields();
    if (after.size() != span.before.size()) { // (a part sums more fields while something runs: "screen" a running fade's)
        std::size_t i = 0;
        while (i < after.size() && i < span.before.size() && after[i].part == span.before[i].part &&
               std::strcmp(after[i].field, span.before[i].field) == 0 && after[i].sum == span.before[i].sum) {
            ++i;
        }
        const std::string part = i < after.size() ? after[i].part : i < span.before.size() ? span.before[i].part : "(every part)";
        GuardSays(span, part, "count " + std::to_string(span.before.size()) + " to " + std::to_string(after.size()));
        return;
    }
    for (std::size_t i = 0; i < after.size(); ++i) {
        if (after[i].sum == span.before[i].sum && after[i].part == span.before[i].part) {
            continue;
        }
        int nth = 0; // (a part may name several fields alike: the save's spans)
        for (std::size_t j = i; j-- > 0 && after[j].part == after[i].part;) {
            nth += std::strcmp(after[j].field, after[i].field) == 0 ? 1 : 0;
        }
        GuardSays(span, after[i].part, std::string(after[i].field) + (nth > 0 ? "#" + std::to_string(nth) : ""));
    }
}

void DrawGuard(bool begins) {
    if (!begins) {
        OwnGuardEnd("draw");
    } else if (const std::optional<PlayerNo> view = ViewPlayer()) {
        OwnGuardBegin(*view, "draw");
    }
}

namespace {
// LOCAL, lifetime: process. A row's picture to throw away in a player's own menu (PictureOutForTest): the player's number, 0 none.
struct PictureOutTest {
    int player = 0;
    int place = 0;
};
PictureOutTest g_picture_out_test;
} // namespace

void PictureOutForTest(int player, int place) {
    g_picture_out_test = PictureOutTest{player, place};
}

bool BeginOwnPart(PlayerNo player) {
    if (g_own_part.player) {
        return false;
    }
    OwnGuardBegin(player, "own part");
    if (!BeginOwnPass(player)) {
        OwnGuardEnd("own part");
        return false;
    }
    g_own_part.player = player;
    if (!SwitchOn(TestSwitch::kMenuActsOwn)) {
        BeginActsView(player); // (inside its own pass: its bag is the game's board)
        BeginOwnAqua(player);  // (its shown fish's health over it: own_aqua.cpp)
        BeginOwnRod(player);   // (its rod's points page not kept yet: rod_points.cpp)
    }
    BeginOwnEffects(player); // (the effects its part makes and steps are its own: own_effects.cpp)
    g_own_part.fade = BeginOwnFade(player); // (and the screen fade its part fades and steps: own_effects.cpp)
    BeginOwnSound(player);   // (the music volume its menu writes and the streams it opens are its own: own_sound.cpp)
    OwnStacksIn(player);     // (the memory its page loads into on a floor is its own)
    OwnReadsIn(player);      // (the files its part reads go through its own queue)
    BeginOwnTextures();      // (the textures it enters are its own, none of the world's slots)
    if (g_picture_out_test.player == player.number() && OwnRow(player).menu.open && GetUserDataMan() != nullptr) {
        g_picture_out_test.player = 0;
        GetUserDataMan()->invent_data.DeletePhotoData(g_picture_out_test.place);
    }
    return true;
}

void EndOwnPart() {
    if (!g_own_part.player) {
        return;
    }
    EndOwnTextures();
    OwnReadsOut();
    OwnStacksOut();
    EndOwnRod(*g_own_part.player);
    EndOwnAqua(*g_own_part.player); // (with its own tank still in, and before the acts' view is taken)
    OwnOut();
    EndActsView(); // (before its own pass ends: the world's bytes back, its bag the one its pass found)
    EndOwnEffects();
    EndOwnSound();
    EndOwnFade(g_own_part.fade);
    g_own_part = OwnPartNow{};
    EndOwnPass();
    OwnGuardEnd("own part");
}

// The record registry's line for g_own_part (start.cpp): a part begins and ends in one frame, so none runs at a tick's start
// or a leave; the player's own values are its own row's.
void ResetOwnPart(PlayerNo player) {
    if (g_own_part.player == player) {
        g_own_part = OwnPartNow{};
    }
}

// The record registry's line for g_own_reads (start.cpp): a leaving player's own reads end with it (the FileReads its pages
// hold keep their bytes); a part begins and ends in one frame, so none is in at a leave or a session's start.
void ResetOwnReads(PlayerNo player) {
    if (g_own_reads.in == player) {
        OwnReadsOut();
    }
    g_own_reads.queue[static_cast<std::size_t>(player.row())].clear();
}

} // namespace coop

using namespace coop;

// MenuMainInit and MenuMainKey (menumain.cpp): the game's UserDataRefresh. Inside a player's own part with its own menu open on
// this copy it is the player's ask (PlayerOwnRow.refresh: its next input takes it to the step); anywhere else (the plain
// game, the step's own runs of the menu's routines: the hero change; an event's menu; a menu that holds the world) the game's
// own call. The twin menu-refresh-own: run where the menu runs, on its copy alone (as before).
void CoopSeamMenuRefresh(void (*refresh)()) {
    const std::optional<PlayerNo> owner = g_own_part.player;
    if (!owner || !OwnRow(*owner).menu.open || !roster::In(*owner) || SwitchOn(TestSwitch::kMenuRefreshOwn)) {
        refresh();
        return;
    }
    PlayerOwnRow &own = OwnRow(*owner);
    own.refresh = std::min(own.refresh + 1, PlayerAsks::kMaxRefreshes);
}

// MenuExitCore (menumain.cpp): the game's SetActiveChrNo at a menu's close (the hero's battle status set again: its timers
// cleared, its values refreshed and stamped with the world's time). Inside a player's own part with its own menu open on this
// copy it is the player's ask (PlayerOwnRow.active: its next input takes it to the step, which runs the game's own call in
// the player's pass on every copy); anywhere else (the plain game, the step's own runs of the menu's routines, an event's
// menu) the game's own call. The twin menu-active-own: run where the menu closes, on its copy alone (as before).
void CoopSeamMenuActive(void (*active)(int), int hero) {
    const std::optional<PlayerNo> owner = g_own_part.player;
    if (!owner || !OwnRow(*owner).menu.open || !roster::In(*owner) || hero < 0 || hero >= PlayerAsks::kActiveHeroes ||
        SwitchOn(TestSwitch::kMenuActiveOwn)) {
        active(hero);
        return;
    }
    OwnRow(*owner).active = hero;
}

// DngMenuClose and TownMenuClose's fishing pieces (recipes 1271, 1272: the sub game's end, start or restart by the close's
// end code, its result's rod and bait and its etc flag's hero reload). Inside a player's own part with its own menu open on
// this copy the pieces it reaches are the player's ask (PlayerOwnRow.fishing, with what the close gave them: its next input
// takes it to the step, which runs the same pieces in the player's pass on every copy, players asks.cpp, so the player is the
// sub game's taker on every copy, taker.cpp): 1, the piece not run here. Anywhere else (the plain game, an event's menu, a menu
// that holds the world) 0: the game's piece runs. The twin menu-fishing-own: 0, run where the menu closes, on its copy alone
// (as before: its sub game started on that copy alone, DCO2-NEW-coop-s7-own-menu-rest).
int CoopSeamMenuFishing(int piece) {
    const std::optional<PlayerNo> owner = g_own_part.player;
    if (!owner || !OwnRow(*owner).menu.open || !roster::In(*owner) || piece < 0 || piece > 2 || SwitchOn(TestSwitch::kMenuFishingOwn)) {
        return 0;
    }
    PlayerFishing &fishing = OwnRow(*owner).fishing;
    fishing.pieces |= 1 << piece; // (PlayerFishing's kDng, kTownExit, kTownStart)
    fishing.fishing = MenuArg.end_code == MENU_END_FISHING;
    fishing.reload = (GetMenuEtcFlag() & MENU_ETC_FLAG_CHARA_RELOAD) != 0;
    fishing.rod = fishing.fishing ? MenuArg.result[0] : 0; // (the result is the rod's and bait's only when the close fishes)
    fishing.bait = fishing.fishing ? MenuArg.result[1] : 0;
    return 1;
}
static_assert(PlayerFishing::kDng == 1 << 0 && PlayerFishing::kTownExit == 1 << 1 && PlayerFishing::kTownStart == 1 << 2,
              "a fishing seam's piece is its bit");

// DngMenuClose's end of the eye view (recipe 1350: its ResetEyeView line moved unchanged into DngMenuEyeView): the eye view, and
// the camera item's photo mode it may hold (EndTakePhoto), are the world's (DngStatus.eye_view and the photo state are summed:
// the eye view hides the body and its step reads them). Inside a player's own part with its own menu open on this copy it is
// the player's ask (PlayerOwnRow.eye_end: its next input takes it to the step, whose key pass runs the game's ResetEyeView
// for the player on every copy, its own camera in: camera.cpp CoopSeamPlayerKeyPass); anywhere else (the plain game, an
// event's menu, a menu that holds the world) the game's own line. The twin menu-eye-own: run where the menu closes, on its copy
// alone (as before: the eye view ended on that copy alone, DCO2-NEW-coop-s7-own-close-writes). 1: asked; 0: the game's line runs.
int CoopSeamMenuEyeView() {
    const std::optional<PlayerNo> owner = g_own_part.player;
    if (!owner || !OwnRow(*owner).menu.open || !roster::In(*owner) || SwitchOn(TestSwitch::kMenuEyeOwn)) {
        return 0;
    }
    OwnRow(*owner).eye_end = true;
    return 1;
}

// DisablePadReset (menumain.cpp, at the menu's open and close): the floor's pause flag DNG_PAUSE_PAD_RESET in the world's
// BattleAreaScene says "this copy's menu is open", for this copy's own readers (the debug floor exit's START+SELECT, the mouse
// camera, the eye view's walk). Inside a player's own part with its own menu open on this copy it is that menu's alone: the
// world's flags are left as they are (non-zero), so the frame's sums (part mode) and the world's step see the world's flags on
// every copy (DCO2-NEW-coop-s7-own-menu-floor). No reader needs it there: the step's readers run in the world's frame, where
// a world beside an own menu has no menu open, and the debug exit reads the menu's player's step pad, at rest while its menu
// is open. Not an ask: the world has no use for it. Anywhere else (the plain game, the step's own runs of the menu's routines:
// the hero change, an event's menu, a menu that holds the world) the game's own write (zero). The twin pad-reset-world: written
// there, on the menu's copy alone (as before).
int CoopSeamMenuPadReset() {
    const std::optional<PlayerNo> owner = g_own_part.player;
    return owner && OwnRow(*owner).menu.open && roster::In(*owner) && !SwitchOn(TestSwitch::kPadResetWorld) ? 1 : 0;
}

// DataReadIndex (dataread.cpp), at the copy's start: the game's background-read queue, whose slots an own part exchanges for
// its player's own (OwnReadsIn). Each later index hands in the same slots.
void CoopSeamReadQueue(std::shared_ptr<dc2::io::FileReadState> *slots, int count) {
    if (g_own_reads.in) {
        OwnReadsOut(); // (the world's back first: an index inside a part would leave its reads in the world's place)
    }
    g_read_queue = ReadQueue{count > 0 ? slots : nullptr, count > 0 ? count : 0};
    EventReadQueue(slots, count);
}

// A game's static that a player's own part keeps for itself (the line after its declaration): inside an own part the
// player's own value, outside it the world's. Handed in at each run of its routine; taken in at once inside a part.
void CoopSeamOwnStatic(void *address, int size, const char *name) {
    if (SwitchOn(TestSwitch::kSortCounterCopied) && name != nullptr && std::strcmp(name, "MenuSeiton sort_top_type") == 0) {
        return; // (the copy's own, as it was)
    }
    auto *at = static_cast<unsigned char *>(address);
    int   index = IndexOf(at);
    if (index < 0) {
        g_own_statics.list.push_back(OwnStatic{at, size, name != nullptr ? name : ""});
        index = static_cast<int>(g_own_statics.list.size()) - 1;
        for (std::size_t line = 0; line < std::size(kCarried); ++line) { // (an anchor taken before its first hand-in)
            std::vector<unsigned char> &pending = g_pending_statics.bytes[line];
            if (!pending.empty() && g_own_statics.list.back().name == kCarried[line].name && pending.size() == static_cast<std::size_t>(size)) {
                std::memcpy(at, pending.data(), pending.size());
                pending.clear();
            }
        }
    }
    if (g_own_part.player) {
        OwnIn(index);
    }
}

// MenuDataSwap, GameDataSwap and CMenuItemUse::UseItem (menusys.cpp, userdata.cpp, menucls1.cpp), at their tops: inside a
// player's own part with its own menu open on this copy, the act (the item page's pick-up and drop, its Equip command; an item
// used on a target) is the player's: its places, named as every copy names them, go to its own row (AskAct), and every copy's
// step runs the same routine in its pass at one tick; the routine runs on here too, on the menu's view of the world
// (acts_view.cpp), so the menu reads its result
// at once. An act naming a place no act names (a copy the menu keeps for itself) stays the menu's view, said once. Anywhere
// else (the plain game, the step's own run of an act, an event's menu, a menu that holds the world) nothing. The twin
// menu-acts-own: nothing asked and no view kept: the routine writes the world where the menu runs, on its copy alone (as before).
namespace {
// The acts trace (DC2_OWN_ACTS=1, a row's or a debug run's setting, never a player's): each act seam reached, said on stderr
// with the part it ran in, whether its player's menu is open and in the place, so a seam that asks nothing shows why.
// LOCAL, lifetime: process. The setting, read once.
struct ActsTrace {
    bool configured = false;
    bool on = false;
};
ActsTrace g_acts_trace;

void TraceSeam(const char *what) {
    if (!g_acts_trace.configured) {
        g_acts_trace.configured = true;
        const char *on = std::getenv("DC2_OWN_ACTS");
        g_acts_trace.on = on != nullptr && std::strcmp(on, "1") == 0;
    }
    if (!g_acts_trace.on) {
        return;
    }
    const std::optional<PlayerNo> owner = g_own_part.player;
    coop::LogLine("own acts trace: %s part=%d open=%d in=%d\n", what, owner ? owner->number() : 0,
                  owner && OwnRow(*owner).menu.open ? 1 : 0, owner && roster::In(*owner) ? 1 : 0);
}

} // namespace

std::optional<PlayerNo> coop::ActOwner() {
    const std::optional<PlayerNo> owner = g_own_part.player;
    if (!owner || !OwnRow(*owner).menu.open || !roster::In(*owner) || SwitchOn(TestSwitch::kMenuActsOwn)) {
        return std::nullopt;
    }
    return owner;
}

void CoopSeamMenuSwap(CGameDataUsed *destination, CGameDataUsed *source, int quantity) {
    TraceSeam("menu swap");
    MenuSwapBegin(); // (on every run of the routine: the step's too; its end seam closes it)
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    const std::optional<ActPlace> a = MenuPlaceOf(destination);
    const std::optional<ActPlace> b = MenuPlaceOf(source);
    if (!a || !b || quantity < 0 || quantity > 255) {
        SayUnnamedAct(*owner, "swap");
        return;
    }
    AskAct(*owner, PlayerAct{ActKind::kSwap, *a, *b, {}, quantity});
}

// GameDataSwap's own act, unless MenuDataSwap called it (its act is the menu swap's: MenuSwapBegin/End bracket that routine).
void CoopSeamGameSwap(CGameDataUsed *first, CGameDataUsed *second, int mode) {
    TraceSeam("game swap");
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner || InMenuSwap() || g_own_part.sorted) {
        return;
    }
    const std::optional<ActPlace> a = MenuPlaceOf(first);
    const std::optional<ActPlace> b = MenuPlaceOf(second);
    if (!a || !b || mode < 0 || mode > 255) {
        SayUnnamedAct(*owner, "exchange");
        return;
    }
    AskAct(*owner, PlayerAct{ActKind::kExchange, *a, *b, {}, mode});
}

// MenuSeiton (menucommon.cpp), after its order's own static is in: a sort on a player's own item page is one act, with the kind its order
// starts from. Every copy's step runs the same routine on the bag as it is at that tick: the piles it joins, and all its exchanges, however
// many. In the step's run the act's start goes in. The twin sort-by-swaps: each exchange an act, as many as a press may have, the piles untold.
void CoopSeamBagSort(CGameDataUsed *items, int count, short *first) {
    SortStarts(first);
    const std::optional<PlayerNo> owner = ActOwner();
    CUserDataManager *const       user = GetUserDataMan();
    if (!owner || user == nullptr || items != user->used_data || count != MENU_BAG_PLACE_MAX || SwitchOn(TestSwitch::kSortBySwaps)) {
        return;
    }
    g_own_part.sorted = true;
    AskAct(*owner, PlayerAct{ActKind::kSort, {}, {}, {}, *first});
}

void CoopSeamMenuSwapEnd() {
    MenuSwapEnd();
}

void CoopSeamMenuUse(CGameDataUsed *item, int target_type, void *target) {
    TraceSeam("use");
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    const std::optional<ActPlace> a = MenuPlaceOf(item);
    const std::optional<ActPlace> b = MenuTargetOf(target_type, target);
    if (!a || !b) {
        SayUnnamedAct(*owner, "item use");
        return;
    }
    AskAct(*owner, PlayerAct{ActKind::kUse, *a, *b, {}, 0});
}

// What its inventions page does to the album (inventmn.cpp; s9-photos-together): a picture thrown away, or moved to its copy's album file
// (each ends in Init_USER_PICTURE_INFO of its place), one brought in from that file (Copy_USER_PICTURE_INFO into a place of the album) and a
// sort (PictureSeiton), told before the line runs, in their order, as the player's own (players PlayerPictures). The album file is the
// copy's own, not the world's. Anywhere but in a player's own menu on this copy: nothing.
namespace {
bool InAlbum(const USER_PICTURE_INFO *picture) {
    const CUserDataManager *user = GetUserDataMan();
    return user != nullptr && picture >= std::begin(user->invent_data.photo) && picture < std::end(user->invent_data.photo);
}
std::optional<PlayerNo> AlbumOwner(const USER_PICTURE_INFO *picture) {
    return InAlbum(picture) && !PicturesUntold() ? ActOwner() : std::nullopt;
}
void AskPicture(PlayerNo owner, PlayerPictures::One one) {
    one.ask.act = true;
    OwnRow(owner).pictures.asks.push_back(std::move(one));
    CountAct(owner);
}
} // namespace

void CoopSeamPhotoOut(USER_PICTURE_INFO *picture) {
    const std::optional<PlayerNo> owner = AlbumOwner(picture);
    if (owner && picture->used != 0) {
        const int place = static_cast<int>(picture - std::begin(GetUserDataMan()->invent_data.photo));
        AskPicture(*owner, {PictureAsk{PictureAskKind::kOut, true, place, PictureWhole(*picture)}, {}});
    }
}

void CoopSeamPhotoIn(const USER_PICTURE_INFO *from, const USER_PICTURE_INFO *to) {
    const std::optional<PlayerNo> owner = AlbumOwner(to);
    if (!owner || from == nullptr || from->used == 0 || from->image == nullptr || InAlbum(from)) {
        return;
    }
    PlayerShot        picture;
    USER_PICTURE_INFO record = *from;
    record.image = nullptr;
    picture.made = picture.picture = true;
    std::memcpy(picture.record.data(), static_cast<const void *>(&record), sizeof record);
    std::memcpy(picture.pixels.data(), from->image, picture.pixels.size());
    AskPicture(*owner, {PictureAsk{PictureAskKind::kIn, true, 0, 0}, {picture}});
}

void CoopSeamPhotoSort(const USER_PICTURE_INFO *photos, signed char &by) {
    if (PictureSortKey(by)) { // (the step's run)
        return;
    }
    if (const std::optional<PlayerNo> owner = AlbumOwner(photos)) {
        AskPicture(*owner, {PictureAsk{PictureAskKind::kSort, true, by, 0}, {}});
    }
}

// The item page's moves (menusys.cpp CommonSetMoveItemClass and its Set Active Item's set-aside, menucls1.cpp CMenuMoveItem):
// each line that writes an item is told before it runs, as an act of the same line on the places named (players acts.cpp):
// a copy of one place into another, an Init, a DeleteNum, an item set on its way, its landing, and the bag's keep-one trim the
// game runs after (CheckEnableHaveItemNum, told at its top unless MenuDataSwap runs it: its act is the swap's). The lift's own
// two copies (its local MENU_ITEM_MOVE_INFO pair) are named by their order, and an item set on its way names the copy it takes.
namespace {
// LOCAL, lifetime: tick (a lift is one call). The lift's two copies on this copy now, so a take names the one it takes.
struct MoveLift {
    const void *copies[2] = {nullptr, nullptr};
};
MoveLift g_move_lift;

void AskLine(PlayerNo owner, const char *what, ActKind kind, const std::optional<ActPlace> &a, const std::optional<ActPlace> &b, int quantity,
             const std::optional<ActPlace> &c = ActPlace{}) {
    if (!a || !b || !c || quantity < 0 || quantity > 255) {
        SayUnnamedAct(owner, what);
        return;
    }
    AskAct(owner, PlayerAct{kind, *a, *b, *c, quantity});
}
} // namespace

void CoopSeamMoveLift(int copy, MENU_ITEM_MOVE_INFO *lift, CGameDataUsed *source) {
    TraceSeam("lift");
    if (copy < 0 || copy > 1) {
        return;
    }
    g_move_lift.copies[copy] = lift;
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "lift", ActKind::kCopy, ActPlace{ActPlaceKind::kLift, copy, 0}, MenuPlaceOf(source), 0);
    }
}

void CoopSeamItemCopy(CGameDataUsed *destination, CGameDataUsed *source) {
    TraceSeam("copy");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "copy", ActKind::kCopy, MenuPlaceOf(destination), MenuPlaceOf(source), 0);
    }
}

// A copy with quantity 2: one of the kind in the source, by the game's CopyDataItem (players acts.cpp).
void CoopSeamItemGive(CGameDataUsed *destination, CGameDataUsed *like) {
    TraceSeam("give");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "give", ActKind::kCopy, MenuPlaceOf(destination), MenuPlaceOf(like), 2);
    }
}

// The put-back's locals are the batch's kept places (players acts.cpp OwnPlaces::kept); its CopyGameData back is a copy with
// quantity 1 (the game's routine, not the byte line).
void CoopSeamItemKeep(int copy, CGameDataUsed *source) {
    TraceSeam("keep");
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && copy >= 0 && copy < 2) {
        AskLine(*owner, "put-back's copy", ActKind::kCopy, ActPlace{ActPlaceKind::kKept, copy, 0}, MenuPlaceOf(source), 0);
    }
}

void CoopSeamItemPutBack(CGameDataUsed *destination, int copy) {
    TraceSeam("put back");
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && copy >= 0 && copy < 2) {
        AskLine(*owner, "put-back", ActKind::kCopy, MenuPlaceOf(destination), ActPlace{ActPlaceKind::kKept, copy, 0}, 1);
    }
}

void CoopSeamItemInit(CGameDataUsed *item) {
    TraceSeam("init");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "init", ActKind::kInit, MenuPlaceOf(item), ActPlace{}, 0);
    }
}

void CoopSeamItemDelete(CGameDataUsed *item, int count) {
    TraceSeam("delete");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "delete", ActKind::kDelete, MenuPlaceOf(item), ActPlace{}, count);
    }
}

void CoopSeamMoveTake(int flight, MENU_ITEM_MOVE_INFO *request) {
    TraceSeam("take");
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    std::optional<ActPlace> copy;
    for (int i = 0; i < 2; ++i) {
        if (request != nullptr && g_move_lift.copies[i] == request) {
            copy = ActPlace{ActPlaceKind::kLift, i, 0};
        }
    }
    const std::optional<ActPlace> on_way = flight >= 0 && flight < PlayerUserData::kFlights ? std::optional<ActPlace>(ActPlace{ActPlaceKind::kFlight, flight, 0}) : std::nullopt;
    AskLine(*owner, "take", ActKind::kTake, on_way, copy, request != nullptr ? request->mode : -1, request != nullptr ? MenuPlaceOf(request->dest) : std::nullopt);
}

void CoopSeamMoveLand(void (*land)(MENU_ITEM_MOVE_INFO *), int flight, MENU_ITEM_MOVE_INFO *entry) {
    TraceSeam("land");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        const std::optional<ActPlace> on_way = flight >= 0 && flight < PlayerUserData::kFlights ? std::optional<ActPlace>(ActPlace{ActPlaceKind::kFlight, flight, 0}) : std::nullopt;
        AskLine(*owner, "land", ActKind::kLand, on_way, ActPlace{}, 0);
    }
    land(entry); // the game's landing, where the menu runs (on its own view of the world inside its part)
}

// Its put-back's swap is told by GameDataSwap. Untold, the world kept the place and a hero change's own put-back put the rod on again.
void CoopSeamRodAway() {
    TraceSeam("rod away");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskAct(*owner, PlayerAct{ActKind::kRodAway, {}, {}, {}, 0});
    }
}

// The time a battle status is refreshed at is a player's own summed value (swap_set.cpp), and a refresh inside its own part is this copy's
// alone: the rod's put-back on the Character page refreshes (SetChrEquip), and the copies parted there. The part leaves the time as it was; the
// act of what it did refreshes on every copy (players acts.cpp kRodAway), as a menu's close does by its ask (CoopSeamMenuActive).
void CoopSeamBattleTime(float *time, float kept) {
    if (g_own_part.player && roster::In(*g_own_part.player) && !SwitchOn(TestSwitch::kBattleTimeOwn)) {
        *time = kept;
    }
}

void CoopSeamHaveItemTrim() {
    TraceSeam("trim");
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && !InMenuSwap()) {
        AskAct(*owner, PlayerAct{ActKind::kTrim, {}, {}, {}, 0});
    }
}

// Spectrumise's two lines and the build-up (DCO2-NEW-coop-s7-own-menu-rest): told as the moves' lines are, each before it runs.
void CoopSeamSpectrumAside(CGameDataUsed *item, int count) {
    TraceSeam("aside");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "spectrum's set-aside", ActKind::kAside, MenuPlaceOf(item), ActPlace{}, count);
    }
}

void CoopSeamSpectrum(CGameDataUsed *aside, CGameDataUsed *place) {
    TraceSeam("spectrum");
    if (const std::optional<PlayerNo> owner = ActOwner()) {
        AskLine(*owner, "spectrum", ActKind::kSpectrum, MenuPlaceOf(aside), MenuPlaceOf(place), 0);
    }
}

// The build-up names the new weapon by its place in the weapon's own list (the game's CheckBuildUp, as the page made it): the
// act's byte holds no item number.
void CoopSeamBuildUp(CGameDataUsed *weapon, int item_no) {
    TraceSeam("build-up");
    const std::optional<PlayerNo> owner = ActOwner();
    if (!owner) {
        return;
    }
    const std::optional<int> which = MenuBuildUpOf(weapon, item_no);
    AskLine(*owner, "build-up", ActKind::kBuildUp, MenuPlaceOf(weapon), ActPlace{}, which.value_or(-1));
}

void CoopSeamBreakSeal(CGameDataUsed *scroll) {
    TraceSeam("seal");
    if (const std::optional<PlayerNo> owner = ActOwner(); owner && !SwitchOn(TestSwitch::kSealGameOwn)) {
        AskLine(*owner, "seal", ActKind::kSeal, MenuPlaceOf(scroll), ActPlace{}, 0);
    }
}

// The Monster Transform page's class change (DCO2-NEW-coop-s7-own-badge-class): its three writes told as the build-up is, each
// before it runs. The badge is named by its place in the box (the page's select) with its class as the page sees it now (b),
// so every copy's step runs the act only on the badge the page decided on (DC1 DCO-192: applied on its tick, or refused where
// the world no longer is as the menu saw it); the form by its place in the page's list, the reward by the page's table's entry
// for the badge and the item by its number and count (c), as the page's tables are its function statics. The twin
// badge-class-own: no act asked (the page's lines run on the menu's view alone, put back: lost on every copy, as before).
namespace {
// The badge and its class as the page sees them now (on the menu's view of the world), or nothing.
std::optional<std::pair<ActPlace, ActPlace>> BadgeSeen(int badge) {
    CUserDataManager       *user = GetUserDataMan();
    const MOS_CHANGE_PARAM *record = user != nullptr && badge >= 0 && badge < MOS_SELECT_BADGE_KIND_NUM ? user->GetMonsterBajjiDataPtr(badge + 1) : nullptr;
    if (record == nullptr || record->class_level < 0 || record->class_level >= MONSTER_PROGRESS_LEVEL_NUM) {
        return std::nullopt;
    }
    return std::pair{ActPlace{ActPlaceKind::kMonster, badge, 0}, ActPlace{ActPlaceKind::kNone, record->class_level, 0}};
}
// LOCAL, lifetime: tick (from CoopSeamClassOwes to the class change told on the next line). What the page's tables give for that change.
struct ClassOwes {
    int entry = 0;
    int item_no = 0; // (0: nothing told: no act)
};
ClassOwes               g_class_owes;
std::optional<PlayerNo> BadgeOwner() {
    return SwitchOn(TestSwitch::kBadgeClassOwn) ? std::nullopt : ActOwner();
}
} // namespace

void CoopSeamClassOwes(int entry, int item_no) {
    TraceSeam("class owes");
    g_class_owes = ClassOwes{entry, item_no};
}

void CoopSeamBadgeClassUp(int badge, int form) {
    TraceSeam("class");
    if (const std::optional<PlayerNo> owner = BadgeOwner()) {
        const auto      seen = BadgeSeen(badge);
        const ClassOwes owes = std::exchange(g_class_owes, ClassOwes{});
        if (const std::optional<PlayerAct> act = seen ? ClassAct(seen->first, seen->second, form, owes.entry, owes.item_no) : std::nullopt) {
            AskAct(*owner, *act);
        } else {
            SayUnnamedAct(*owner, "class change");
        }
    }
}

void CoopSeamBadgeReward(int badge, int entry) {
    TraceSeam("class reward");
    if (const std::optional<PlayerNo> owner = BadgeOwner()) {
        const auto seen = BadgeSeen(badge);
        AskLine(*owner, "class reward", ActKind::kClassReward, seen ? std::optional(seen->first) : std::nullopt,
                seen ? std::optional(seen->second) : std::nullopt, entry);
    }
}

void CoopSeamClassNoPlace() {
    TraceSeam("class no place");
    if (const std::optional<PlayerNo> owner = ActOwner()) { // (what is owed is the player's own record's: the act names no more, and with nothing owed pays nothing)
        AskLine(*owner, "class reward", ActKind::kClassReward, ActPlace{}, ActPlace{}, 0, ActPlace{ActPlaceKind::kNone, 1, 0});
    }
}

void CoopSeamBadgeItem(int badge, int item_no, int count) {
    TraceSeam("class item");
    if (const std::optional<PlayerNo> owner = BadgeOwner()) {
        const auto seen = BadgeSeen(badge);
        const bool counted = count >= 0 && count < PlayerUserData::kPlaces; // (an act place's range)
        AskLine(*owner, "class item", ActKind::kClassItem, seen ? std::optional(seen->first) : std::nullopt,
                seen ? std::optional(seen->second) : std::nullopt, item_no,
                counted ? std::optional<ActPlace>(ActPlace{ActPlaceKind::kNone, count, 0}) : std::nullopt);
    }
}

// MenuSePlay and the item use's cure sound: an act's sound is the menu's that made it (heard where the menu ran it); the
// step's run of the act on every copy is quiet.
int CoopSeamMenuSoundQuiet() {
    return RunningAct() ? 1 : 0;
}

void CoopSeamMenuActSound(void (*sound)(CScene *), CScene *scene) {
    if (!RunningAct()) {
        sound(scene);
    }
}

namespace coop {
namespace {
// The world's bytes of an own static now: the address's outside a part, the kept ones inside one; nothing when not handed in.
unsigned char *WorldBytesOf(const Carried &carried) {
    for (std::size_t i = 0; i < g_own_statics.list.size(); ++i) {
        OwnStatic &own = g_own_statics.list[i];
        if (own.name != carried.name || own.size != carried.size) {
            continue;
        }
        for (auto &held : g_own_part.world) {
            if (held.first == static_cast<int>(i)) {
                return held.second.data();
            }
        }
        return own.address;
    }
    return nullptr;
}
} // namespace

std::size_t OwnStaticsWorldBytes() {
    std::size_t size = 0;
    for (const Carried &carried : kCarried) {
        size += static_cast<std::size_t>(carried.size);
    }
    return size;
}

std::vector<unsigned char> OwnStaticsWorld() {
    std::vector<unsigned char> bytes;
    for (std::size_t line = 0; line < std::size(kCarried); ++line) {
        const Carried                    &carried = kCarried[line];
        const unsigned char              *at = WorldBytesOf(carried);
        const std::vector<unsigned char> &pending = g_pending_statics.bytes[line];
        if (at != nullptr) {
            bytes.insert(bytes.end(), at, at + carried.size);
        } else if (!pending.empty()) {
            bytes.insert(bytes.end(), pending.begin(), pending.end());
        } else {
            bytes.insert(bytes.end(), carried.first, carried.first + carried.size); // (its initializer: never run here)
        }
    }
    return bytes;
}

void TakeOwnStaticsWorld(const unsigned char *bytes) {
    for (std::size_t line = 0; line < std::size(kCarried); ++line) {
        const Carried &carried = kCarried[line];
        if (unsigned char *at = WorldBytesOf(carried)) {
            std::memcpy(at, bytes, static_cast<std::size_t>(carried.size));
            g_pending_statics.bytes[line].clear();
        } else {
            g_pending_statics.bytes[line].assign(bytes, bytes + carried.size);
        }
        bytes += carried.size;
    }
}

void ResetOwnStaticsPending() {
    g_pending_statics = PendingStatics{};
}

} // namespace coop
