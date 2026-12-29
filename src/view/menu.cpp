// menu.cpp: a player's menu and pause are its own (plan.md stage 6 task 8, the menu part; design-principles B2). Jep, 2026-12-08.
// The game has one menu and one pause a copy: they are those of the player this copy draws (View). Nothing of a menu or a
// pause rule is here; this file says whose they are and keeps the world going beside them:
// - a menu request (the game's own block, run for each player in its pass) never changes the world's mode: the asker's key
//   pass is left out for the frame and, on the copy that draws the asker, the game's own MenuMainInit opens the menu;
// - while it is open the game's loop runs its menu frames; before each, the world's own frame runs (the game's DngMainKey,
//   DngStep and DngMainDraw) with the WORLD's mode in DngStatus.mode, so every rule that asks the mode (a death, an event)
//   answers as it does with no menu; the menu's player stands, its pad at rest (players\pads.cpp);
// - the menu's own routines run with its player's actor and its seat's real pad in, and leave that player's body where the
//   world put it;
// - the pause is drawn over the frame by the game's own picture and keys while MainLoop goes on;
// - the town's frame is one routine (EditLoop): with a menu open its frame runs whole in the world's mode (the clock, the
//   control of each player, the step, the draw), and the game's own menu block (moved unchanged into a function) runs over
//   it at the frame's end; a frame of the menu's own pace between two of the world's is the menu's block alone.
// And a copy's own pace while it is behind its group out of a load (PaceBehind; s7-loads, design-principles B3): unpaced; and
// its frame clock moved to where its group's inputs come (PaceMove; s7-pacing, session pace.hpp).
// With no player joined in the place every seam here does nothing: the plain game. The world holds while every member of the
// place is in a pause, a menu or a question (plan.md K6 and b1, as DC1). Unlinked, a member alone in its place asks the game's own
// request and pause, which hold the world as the game does (players.hpp EveryMemberHeld). Linked, every pause and menu of a
// member is its own, and the world's hold is the frame's, decided on every copy from every member's held state in its input
// (players.hpp HoldFrame, WorldHeld): at a held frame the loops' world frame is left out on every copy while frames go on
// (CoopSeamDngHeldFrame, CoopSeamDngMenuWorld, CoopSeamTownMenuOnly), and this copy's own pause or menu runs alone, as it
// looks and answers beside a running world (DCO2-NEW-coop-s7-world-hold).

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <optional>
#include <utility>
#include <span>
#include <thread>
#include <vector>

#include "coop/players/georama_own.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/trade.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: floor. This copy's one menu and one pause. A place's end closes its menu by the game's own exit, whichever way
// the place ends (CoopSeamTownMenuOver, CoopSeamDngMenuEnded, EndOwnMenuWithMode, EndOwnMenuWithFloor); a place starts with none (ResetOwnMenu).
struct OwnMenu {
    std::optional<PlayerNo> owner;     // the player whose menu the game's menu is, from its request to its close
    bool opening = false;              // asked this frame: MenuMainInit has not run yet
    bool ended = false;                // closed in this frame's first half because the world left the field
    int  world_mode = 0;               // the world's DngStatus.mode while the menu's own value is in
    int  town_mode = EDIT_LOOP_WALK_MENU; // the town: the menu's own loop mode (a builder's parts menu: EDIT_LOOP_EDIT_MENU)
    int  event_menu = 0;               // the own event's menu this one is (EventMenuNo), 0: another
    std::array<int, kMaxPlayers> event_answered{}; // by row: the last own event's menu closed here (EventMenuNo counts each ask): not opened again while its answer is on its way
    std::optional<PlayerNo> answered;  // the builder whose parts menu closed here, until its answer has run (its record)
    int  world_rate = 0;               // mgFrameRate as the world ran before the menu set its own
    int  world_light = -1;             // the world's active lighting slot
    int  ticks = 0;                    // menu frames' ticks not yet used by a world frame
    std::optional<PlayerNo> pauser;    // the player whose pause the game's pause is
    void (*pause_frame)(mgCTextureManager *) = nullptr;
    void (*pause_keys)(int &) = nullptr;
    bool clock_stopped = false;        // the world's pause stopped the play-time count (CoopSeamPauseClock): its end restarts it
    bool opened_now = false;           // the town: the game's MenuMainInit ran in this frame (its first menu frame is the next)
    bool loop_ends = false;            // the town: a frame of the menu alone closed it with the loop's end asked
    int  menu_rate = 0;                // the town: mgFrameRate as the menu set it, while the world's is in for a world frame
    bool menu_only = false;            // the loop just run was the menu's own frame alone: the world did not step (TakeMenuOnlyFrame)
    bool close_asked = false;          // the menu's own page asked its close (CoopSeamChrPageChange): the loop's close ends it
    std::optional<PlayerTradeInput> close_said; // the Character page's pick, said with the close (CloseMenu)
    std::optional<PlayerAct>        close_act;  // the Monster Transform's form, the player's act with the close (CloseMenu)
    std::optional<std::array<int, 3>> way_ahead; // the way out asked at the YES (AskWayAhead): the close asks none
    bool world_drew = false;           // the floor: the world's frame ran and drew in this loop, beside the menu
    void (*manual_movie_end)() = nullptr; // the movie's own end (menuop.cpp ManualMovieTerm) while the manual's movie plays
};
OwnMenu g_menu;
// LOCAL, lifetime: tick (one hero change). This copy's own menu, put by while another player's change runs in the game's one menu (MenuOut, MenuIn).
std::optional<OwnMenu> g_menu_by;
// LOCAL, lifetime: process. The cuts of each player's own events this copy has taken the fade off for (CoopSeamDngFadeStep).
int g_cuts_seen[kMaxPlayers] = {};

// LOCAL, lifetime: process (blocks of this copy's own, kept for its next own menu). The work storage of this copy's own menu
// (DCO2-NEW-coop-s7-menu-workbuf; DC1 DCO-155, DCO-165, DCO-166: a menu's memory read over while the world runs on). The game
// gives its menu the place's read buffer as its stack (the floor's BuffReadData, the town's MenuBuffer__2: where the world's
// events, effects and loads read their files) and its manual the bodies' character storage as scratch (cleared for a movie
// topic's file, the party built again at its end): the game stands the world while its menu is open, so nothing else uses
// them then. Beside a player's own menu the world runs on: its loads went over the menu's pages, and the manual's clear
// retired the bodies the world's step ran on. An own menu takes both from blocks of its own, each of the game's size.
struct OwnMenuWork {
    mgCMemory  stack;                // the menu's stack (MenuArg.stack), from the menu's open to its close
    int        stack_quadwords = 0;  // its block's size, the game's stack's (0: no block yet)
    mgCMemory *game_stack = nullptr; // the game's stack the open found, given back at the close
    mgCMemory  scratch;              // the manual's file scratch, the size of the storage the game gave it
    int        scratch_quadwords = 0;
    u_long128 *at = nullptr;         // where the open menu's stack lies (its MenuMainInit builds there), and its size
    int        quadwords = 0;
    bool       watch = false;        // a row's watch (WatchOwnMenuWork): the world's writes into the menu's stack, counted
    long long  world_writes = 0;     // world frames beside the menu that changed its stack's bytes (since its open)
    long long  manual_topics = 0;    // the manual's movie topics this menu started (CoopSeamManualStorage; since its open)
    bool       town_summed = false;  // the town: the stack's sum after the menu's last block (the world's frame runs between)
    unsigned long long town_sum = 0;
};
OwnMenuWork g_work;

// A block of the menu's own for `memory`, at least `quadwords`, empty. Its first use maps it; later uses empty it.
void OwnBlock(mgCMemory &memory, int &held, int quadwords) {
    if (held < quadwords) {
        memory.stSetBuffer(reinterpret_cast<u_long128 *>(ArenaBlock(&memory, static_cast<std::size_t>(quadwords) * sizeof(u_long128))),
                           quadwords);
        held = quadwords;
    }
    memory.stReset();
}

// The own menu's open (its MenuMainInit next): its stack a block of its own, the size of the one the game gave it.
void OwnMenuStack(MENU_INIT_ARG *arg) {
    if (arg->stack != nullptr && arg->stack != &g_work.stack) {
        g_work.game_stack = arg->stack;
        OwnBlock(g_work.stack, g_work.stack_quadwords, arg->stack->stGetSize());
        arg->stack = &g_work.stack;
    }
    g_work.town_summed = false;
    g_work.world_writes = 0;
    g_work.manual_topics = 0;
    g_work.at = arg->stack != nullptr ? arg->stack->stack : nullptr;
    g_work.quadwords = arg->stack != nullptr ? arg->stack->stGetSize() : 0;
}

// The own menu's close: the game's stack back, for a menu that is nobody's own (a hero change run in its player's pass).
void GameStackBack() {
    if (g_work.game_stack != nullptr && MenuArg.stack == &g_work.stack) {
        MenuArg.stack = g_work.game_stack;
    }
    g_work.game_stack = nullptr;
}

// A row's sum of the own menu's stack block (FNV-1a over its quadwords' halves): what the world's frame beside it changed.
unsigned long long WorkSum() {
    const auto        *at = reinterpret_cast<const unsigned long long *>(g_work.at);
    unsigned long long sum = 1469598103934665603ull;
    for (int i = 0; at != nullptr && i < g_work.quadwords * 2; ++i) {
        sum = (sum ^ at[i]) * 1099511628211ull;
    }
    return sum;
}

// SHARED, lifetime: tick. The world's values a pass's block may write and its seam puts back (CoopSeamHeldValue): where each
// is and its bytes as the block's first line found them. The same on every copy: the passes run alike.
struct Held {
    unsigned char             *address = nullptr;
    std::vector<unsigned char> before;
};
// SHARED, lifetime: tick. The held values of the block that runs now; empty between passes.
std::vector<Held> g_held;

// Whether the block that runs now changed a held value.
bool HeldChanged() {
    for (const Held &held : g_held) {
        if (std::memcmp(held.address, held.before.data(), held.before.size()) != 0) {
            return true;
        }
    }
    return false;
}

void Hold(void *address, std::size_t size) {
    auto *at = static_cast<unsigned char *>(address);
    g_held.push_back(Held{at, std::vector<unsigned char>(at, at + size)});
}

// The world's values the game's menu request hides or clears for the one player it knows: the floor's status bar
// (SetStatusBarNow(0)) and the screen's fade (ResetFade). Held through a member's request, so one player's menu leaves both as they
// are for everyone: its own screen's board is hidden in its draw (hud.cpp), its own fade cleared at its open (CoopSeamMenuProbe).
void HoldScreenOfWorld() {
    CScene *scene = GetMainScene();
    if (BattleAreaScene == nullptr || scene == nullptr) {
        return;
    }
    Hold(&BattleAreaScene->statusbar_show, sizeof BattleAreaScene->statusbar_show);
    Hold(&BattleAreaScene->statusbar_show_old, sizeof BattleAreaScene->statusbar_show_old);
    Hold(&BattleAreaScene->statusbar_rate, sizeof BattleAreaScene->statusbar_rate);
    Hold(&BattleAreaScene->statusbar_speed, sizeof BattleAreaScene->statusbar_speed);
    Hold(&scene->fade, sizeof scene->fade);
}

// Every held value back as it was; whether any had changed.
bool PutHeldBack() {
    bool changed = false;
    for (const Held &held : g_held) {
        if (std::memcmp(held.address, held.before.data(), held.before.size()) != 0) {
            std::memcpy(held.address, held.before.data(), held.before.size());
            changed = true;
        }
    }
    g_held.clear();
    return changed;
}

CCameraControl *DungeonCamera() {
    CScene    *scene = GetMainScene();
    mgCCamera *camera = scene != nullptr ? scene->GetCamera(scene->active_camera) : nullptr;
    return camera != nullptr && camera->Iam() == CAMERA_KIND_CONTROL ? static_cast<CCameraControl *>(camera) : nullptr;
}

// The seat's real read of the player in the game's pad globals (the first port, as every player's pass has its own).
void RealPadIn(PlayerNo player) {
    const PlayerInput &input = OwnRow(player).menu.pad;
    if (!input.read) {
        return;
    }
    PAD_STATUS &now = GamePad__2.pad[0];
    PAD_STATUS &before = GamePad__2.previous_pad[0];
    now.button = input.buttons;
    now.left_x = input.stick.lx;
    now.left_y = input.stick.ly;
    now.right_x = input.stick.rx;
    now.right_y = input.stick.ry;
    before.button = input.previous;
    before.left_x = input.stick_before.lx;
    before.left_y = input.stick_before.ly;
    before.right_x = input.stick_before.rx;
    before.right_y = input.stick_before.ry;
    PadCtrl.Update(&GamePad__2);
}

// One of the menu's own routines, as its player: the player's actor and its seat's real pad in, and its body left where the
// world put it (the menu shows the body and its close puts it back where it stood at the open: with the world going on
// beside the menu, that place is the world's alone). The game calls its routine between two of our sites, so the pass is
// begun at the one before it and ended at the one after. The seat's real pad is the part's own: the player's step pad (the
// image its pass swapped in) is kept at the begin and put back at the end, before the pass keeps the globals, so the step
// runs on the input it has (s7-lockstep: the quick-loadout panel's part, run on every floor frame, left the seat's read as
// the drawn player's step pad: under the link the input delay apart from every other copy's step). PadCtrl keeps nothing
// from one Update to the next (padcontrol.cpp), so a menu's part loses nothing by it.
// LOCAL, lifetime: tick. The part that runs now, where the world had its player's body, and the player's step pad.
struct Part {
    bool          open = false;
    CActionChara *body = nullptr;
    float         at[4]{};
    float         turned[4]{};
    bool          pad_kept = false;
    unsigned char pad[sizeof(CGamePad)]{};
    unsigned char control[sizeof(CPadControl)]{};
};
Part g_part;

void BeginPart(PlayerNo owner, bool real_pad = true) {
    if (g_part.open || !BeginOwnPart(owner)) { // (an own part: what it asks of the world is the player's ask: own_part.cpp)
        return;
    }
    g_part.open = true;
    g_part.body = BodyOf(owner);
    if (g_part.body != nullptr) {
        g_part.body->GetPosition(g_part.at);
        g_part.body->GetRotation(g_part.turned);
    }
    PutSaveMarks(owner);
    PartsShownIn();
    if (real_pad) {
        g_part.pad_kept = true;
        std::memcpy(g_part.pad, static_cast<const void *>(&GamePad__2), sizeof g_part.pad);
        std::memcpy(g_part.control, static_cast<const void *>(&PadCtrl), sizeof g_part.control);
        RealPadIn(owner);
    }
}

// The body back where the world had it at the part's begin, on every part's end, the close's too: the menu's close puts it
// where the menu's open found it (menumain.cpp MenuExitCore: menu_old_chara_position, saved by MenuInitCore), a place the
// world may have changed since beside the menu (an event, a stand, a push), on this copy alone (DCO2-NEW-coop-s7-own-menu-
// close-body). Nothing of the close moves the body for the world: its map move (the World Map page: EditMapJump, then the
// map's event 100) places it in the world's frames.
void EndPart() {
    if (!g_part.open) {
        return;
    }
    if (g_part.body != nullptr) {
        g_part.body->SetPosition(g_part.at);
        g_part.body->SetRotation(g_part.turned);
    }
    if (g_part.pad_kept) { // the player's step pad back: the seat's real read was the part's alone
        std::memcpy(static_cast<void *>(&GamePad__2), g_part.pad, sizeof g_part.pad);
        std::memcpy(static_cast<void *>(&PadCtrl), g_part.control, sizeof g_part.control);
    }
    PartsShownOut();
    EndOwnPart();
    g_part = Part{};
}

template <class Fn> void AsOwner(PlayerNo owner, Fn &&part) {
    BeginPart(owner);
    part();
    EndPart();
}

// An own menu's close block, as its player. Its line that shows the status bar again is the player's own screen's, whose board
// shows as its menu ends (hud.cpp); the world's bar, which no own menu hid, stays as it is.
void SayTextures(const char *when);
void CloseAsOwner(void (*close)()) {
    const WorldStatusBar world;
    SayTextures("before an own menu's close");
    AsOwner(*g_menu.owner, close);
    SayTextures("after it");
}

// How full the game's texture pool is, said where an own menu ends and round a hero change (players bodies.cpp ChangeHero).
void SayTextures(const char *when) {
    coop::LogLine("players: textures %s: %d of %d, names %d of %d, blocks %d\n", when, mgTexManager.texture_num, mgTexManager.texture_max,
                  mgTexManager.hash_num, mgTexManager.hash_max, mgTexManager.block_max);
}

void CloseMenu() {
    // A builder's own parts menu that was open always answers, for its record waits for it on every copy: closed by the game's own
    // close with what it picked, ended from outside with nothing.
    const bool parts = g_menu.owner && g_menu.town_mode == EDIT_LOOP_EDIT_MENU && !g_menu.opening && roster::In(*g_menu.owner);
    if (parts && !g_menu.close_act) {
        g_menu.close_act = PartsAnswer(false);
    }
    if (g_menu.owner) {
        GameStackBack();
        CloseOwnAqua(*g_menu.owner); // (what its fish's health changed by since it was last told: own_aqua.cpp)
        CloseOwnInvent(*g_menu.owner); // (a making cut off in its effect: never asked, so not waited for: own_invent.cpp)
        OwnRow(*g_menu.owner).menu.open = false;
        DropOwnMusic(*g_menu.owner); // (this copy hears the world's music again: own_sound.cpp)
        // A page's asks go with the close, after the close's own ask (the hero set active again: the close block that ran
        // before this), so every copy's step takes them in that order and the change they make follows it.
        if (g_menu.close_said) {
            OwnRow(*g_menu.owner).trade.said = *g_menu.close_said;
        }
        if (g_menu.close_act && !AskAct(*g_menu.owner, *g_menu.close_act)) {
            coop::LogLine("players: own menu: player %d's act at its close: no room for it, nothing asked\n", g_menu.owner->number());
        } else if (parts) {
            g_menu.answered = g_menu.owner;
        } else if (g_menu.event_menu != 0 && g_menu.close_act) { // (an event's menu that never answered opens again)
            g_menu.event_answered[g_menu.owner->row()] = g_menu.event_menu;
        }
    }
    PartsShownEnd();
    OwnListOver();
    g_menu.town_mode = EDIT_LOOP_WALK_MENU;
    if (g_menu.owner) {
        ResetOwnFade(*g_menu.owner); // its fade ends with it (own_effects.cpp)
    }
    g_menu.close_said.reset();
    g_menu.close_act.reset();
    g_menu.way_ahead.reset();
    g_menu.owner.reset();
    g_menu.opening = false;
    g_menu.opened_now = false;
    g_menu.menu_rate = 0;
    g_menu.close_asked = false;
    g_menu.event_menu = 0;
}

// An event's menu closed, as its player's own: the answer goes to every copy as one act with the close.
void EventMenuAnswers() {
    if (EventMenuNo(*g_menu.owner) != g_menu.event_menu) {
        return; // (its event was called off: there is nothing to answer)
    }
    const int answer = MenuArg.open_type == MENU_OPEN_REMOVAL ? MenuArg.end_code : MenuArg.result[0]; // (a house's window answers with how it ended)
    const int item = std::clamp<int>(answer, -1, 9998) + 1;
    g_menu.close_act = PlayerAct{ActKind::kEventMenu, ActPlace{ActPlaceKind::kNone, item % 100, 0}, ActPlace{ActPlaceKind::kNone, item / 100, 0},
                                 ActPlace{ActPlaceKind::kNone, g_menu.event_menu, 0}, 0};
}

// The game's close of an event's menu (DngEventMenuFrame's), with its answer.
void EventMenuExit() {
    MenuMainExit();
    EventMenuAnswers();
}

// The close block of the floor's own menu: the game's, or an event's menu's.
void (*FloorClose(void (*close)()))() {
    return g_menu.event_menu != 0 ? &EventMenuExit : close;
}

// The menu a player's own event waits for opens here, as that player's own menu: of the player drawn, else of another who plays here. In a town as
// a builder's parts menu does (OpenPartsMenu): the town's loop runs its own open for it, with the menu's mode.
bool OpenEventMenu() {
    for (PlayerNo player : AllPlayers()) { // (a mark ends with its own ask: one who shopped while cut off counts from the group's number again once back)
        int &mark = g_menu.event_answered[player.row()];
        if (mark != EventMenuNo(player)) {
            mark = 0;
        }
    }
    const bool town = CurrentPlace() == Place::kTown;
    const bool world = town ? PortTownControlMode == EDIT_CONTROL_PLAYER && PortTownLoopMode == EDIT_LOOP_WALK : DngStatus.mode == DNG_STATUS_FIELD;
    if (g_menu.owner || g_menu.pauser || !world) {
        return false;
    }
    std::optional<PlayerNo> asks;
    for (PlayerNo player : AllPlayers()) {
        const int menu = EventMenuNo(player);
        if (menu != 0 && OwnRow(player).PlaysNow() && (IsView(player) || !asks) && g_menu.event_answered[player.row()] != menu) {
            asks = player;
        }
    }
    if (!asks) {
        return false;
    }
    g_menu.owner = asks;
    g_menu.opening = true;
    g_menu.event_menu = EventMenuNo(*asks);
    PutEventMenu(*asks);
    if (town) {
        g_menu.world_mode = PortTownLoopMode;
    }
    OwnShopOpens(*asks);
    OwnRow(*asks).menu.open = true;
    coop::LogLine("players: own menu: the menu of player %d's own event opens\n", asks->number());
    return true;
}

// The menu's backdrop from the frame being drawn: the copy the game's MenuCapture makes at the open (M8's overlay).
void RetakeBackdrop() {
    ui::MenuBackdropFromFrame();
}

bool OwnMenuFrame() {
    return g_menu.owner.has_value() && !g_menu.opening;
}

// LOCAL, lifetime: tick. The game's pad as the frame's step left it, while the real read of the view's seat is in for the
// frame's own readers (the pause's check and keys).
struct StepPad {
    bool       held = false;
    PAD_STATUS now{};
    PAD_STATUS before{};
};
StepPad g_step_pad;

void KeepStepPad() {
    g_step_pad.held = true;
    g_step_pad.now = GamePad__2.pad[0];
    g_step_pad.before = GamePad__2.previous_pad[0];
}

void StepPadBack() {
    if (!g_step_pad.held) {
        return;
    }
    g_step_pad.held = false;
    GamePad__2.pad[0] = g_step_pad.now;
    GamePad__2.previous_pad[0] = g_step_pad.before;
    PadCtrl.Update(&GamePad__2);
}

// The own pause's frame: the game's picture over the frame and its keys, read from the pauser's seat. The caller put that
// seat's real read in.
void OwnPauseFrame() {
    if (!g_menu.pauser) {
        return;
    }
    if (GetPauseFlag() != 0 && g_menu.pause_frame != nullptr) {
        OwnGuardBegin(*g_menu.pauser, "pause");
        g_menu.pause_frame(&mgTexManager);
        int quit = 0;
        g_menu.pause_keys(quit);
        if (quit != 0) {
            PauseEnd();
        }
        OwnGuardEnd("pause");
    }
    if (GetPauseFlag() == 0) {
        OwnRow(*g_menu.pauser).menu.paused = false;
        g_menu.pauser.reset();
    }
}

// The quick loadout's slot a player asked, in the panel's request with its entry in the panel's slot (of the character whose
// values are in) for the one run of the port's request block, and the slot's own entry back after: the slots are the panel's,
// this copy's player's. The block's answer (0: it equipped, the frame's keys wait); 1 when the slot cannot be put in.
int KeyAsked(int (*key)(), int *request, unsigned char *slots, int slot_bytes, int per_chara, const PlayerLoadout &asked) {
    CUserDataManager *user = GetUserDataMan();
    const int         chara = user != nullptr ? user->active_chr_no : -1;
    const int         at = (chara * per_chara + asked.slot) * PlayerLoadout::kEntryBytes;
    if (chara < 0 || asked.slot < 0 || asked.slot >= per_chara || at + PlayerLoadout::kEntryBytes > slot_bytes) {
        return 1;
    }
    unsigned char kept[PlayerLoadout::kEntryBytes];
    std::memcpy(kept, slots + at, sizeof kept);
    std::memcpy(slots + at, asked.entry.data(), sizeof kept);
    *request = asked.slot;
    const int went = key();
    *request = -1;
    std::memcpy(slots + at, kept, sizeof kept);
    return went;
}

// This copy's own pause alone, with its seat's real read: the town's at its frame's end (over the world's draw and the menu's),
// and at a held frame on a floor or in town, where the loop's world frame is left out.
void OwnPauseAlone() {
    if (!g_menu.pauser) {
        return;
    }
    KeepStepPad();
    RealPadIn(*g_menu.pauser);
    OwnPauseFrame();
    StepPadBack();
}

// Around a draw of the world with no step of it (a held frame's; another player's save screen's). The game counts a countdown down in its draw
// (EventTimeDraw, event_func.cpp:3050: 2 a draw, with a step each), and the moon reads it in its step (moon.luau:114). In a hold only a copy with
// no menu and no pause of its own up draws the world, so its countdown alone ran on, and the moon fell there first. Here the count is put back:
// a tick of it is a step's (DCO2-NEW-coop-s11-boss-return).
class StandingWorld {
  public:
    StandingWorld() = default;
    StandingWorld(const StandingWorld &) = delete;
    StandingWorld &operator=(const StandingWorld &) = delete;
    ~StandingWorld() {
        EdEventInfo.stopwatch_limit = countdown_;
    }

  private:
    decltype(EdEventInfo.stopwatch_limit) countdown_ = EdEventInfo.stopwatch_limit;
};

// A held frame on a copy with no own menu open, in place of the loop's world frame: its questions' keys, and this copy's own
// pause alone; with none, the game's own draw of the world as it stands, no step, so a question over it stays on the screen and its
// hand moves (DC1's held world is drawn too). The own-write guard is round the draw: it may change nothing the step sums.
void HeldFrame() {
    const bool town = CurrentPlace() == Place::kTown;
    QuestionsFrame();
    WindowMomentFrame();
    if (const std::optional<PlayerNo> view = ViewPlayer(); view && !g_menu.pauser) {
        OwnGuardBegin(*view, "held draw");
        if (town) {
            StepLeftFades(); // (a player's own camera's cross-fade runs out: output only)
            EditDraw();
            if (CScene *scene = GetMainScene(); scene != nullptr) {
                scene->fade.Draw();
            }
            DrawLeftFade(*view);
        } else {
            const StandingWorld stands;
            DngMainDraw();
        }
        OwnGuardEnd("held draw");
    }
    OwnPauseAlone();
}

using TownMenuFrame = void (*)(int &, CCharacter2 *, SubGameInfo *);

// LOCAL, lifetime: process (EditLoop hands it each frame). The end of the game's town menu frame (TownMenuFrameEnd).
void (*g_town_menu_frame_end)() = nullptr;
// LOCAL, lifetime: process (LoopDungeonMain hands it each frame). The floor loop's step of the scene's fade (DngFadeStep).
void (*g_dng_fade_step)() = nullptr;

// The town's menu frame: the game's own block with the menu's mode in LoopMode and the menu's player in, then the rest of the
// game's menu frame (TownMenuFrameEnd: its scene's fade step and draw) in the same part: the fade there is the player's own
// (own_effects.cpp BeginOwnFade), so it steps once in each frame of the menu's own pace and is drawn over the menu, as in the
// game's menu frame, on every frame of it: one a held frame or the menu's alone, or one over a world frame (whose own walk
// steps and draws the world's fade under the menu) (DCO2-NEW-coop-s7-own-fade). Without it a page's fade never ended while
// the world was held (DCO2-NEW-coop-s7-menu-mp-page). A paused player's menu is drawn with its pad at rest. The block's close
// leaves the world's mode itself (the game's line); else it goes back.
void RunTownMenu(TownMenuFrame frame, int &finish) {
    if (g_work.watch && g_work.town_summed && WorkSum() != g_work.town_sum) {
        ++g_work.world_writes; // the town's frames since the menu's last block changed its stack
    }
    const int world = PortTownLoopMode;
    const int  own = g_menu.town_mode;
    PortTownLoopMode = own;
    BeginPart(*g_menu.owner, !g_menu.pauser.has_value());
    frame(finish, nullptr, nullptr);
    const bool closed = PortTownLoopMode != own;
    if (!closed && g_town_menu_frame_end != nullptr) {
        g_town_menu_frame_end();
    }
    g_work.town_summed = g_work.watch && !closed;
    g_work.town_sum = g_work.town_summed ? WorkSum() : 0;
    if (closed && g_menu.event_menu != 0) {
        EventMenuAnswers();
    }
    EndPart();
    if (closed) {
        CloseMenu();
    }
    if (!closed || own == EDIT_LOOP_EDIT_MENU) { // (a parts menu's close is its builder's: the town walks on)
        PortTownLoopMode = world;
    }
}

} // namespace

WorldStatusBar::WorldStatusBar() {
    if (CurrentPlace() != Place::kDungeon || BattleAreaScene == nullptr) {
        return;
    }
    kept_ = true;
    show_ = BattleAreaScene->statusbar_show;
    show_old_ = BattleAreaScene->statusbar_show_old;
    rate_ = BattleAreaScene->statusbar_rate;
    speed_ = BattleAreaScene->statusbar_speed;
}

WorldStatusBar::~WorldStatusBar() {
    if (kept_ && BattleAreaScene != nullptr) {
        BattleAreaScene->statusbar_show = show_;
        BattleAreaScene->statusbar_show_old = show_old_;
        BattleAreaScene->statusbar_rate = rate_;
        BattleAreaScene->statusbar_speed = speed_;
    }
}

std::optional<PlayerNo> MenuOwner() {
    return g_menu.owner;
}

void WatchOwnMenuWork(bool watch) {
    g_work.watch = watch;
}

OwnMenuWorkSeen OwnMenuWorkNow() {
    OwnMenuWorkSeen seen;
    seen.own = g_work.at != nullptr && g_work.at == g_work.stack.stack;
    const std::span<u8> world = ReadBufferBytes();
    if (g_work.at != nullptr && !world.empty()) {
        const auto *from = reinterpret_cast<const u8 *>(g_work.at);
        const auto *to = from + static_cast<std::size_t>(g_work.quadwords) * sizeof(u_long128);
        seen.apart = to <= world.data() || world.data() + world.size() <= from;
    }
    seen.world_writes = g_work.world_writes;
    seen.manual_topics = g_work.manual_topics;
    return seen;
}

// The record registry's line for g_menu (view.hpp): a leaving player's menu and pause on this copy are nobody's. The game's
// own menu routine ends by its own close (a quit is picked inside it); only co-op's marks of whose it is go here.
void LeaveOwnMenu(PlayerNo player) {
    if (g_menu.owner == player) {
        CloseMenu();
    }
    if (g_menu.pauser == player) {
        g_menu.pauser.reset();
    }
}

void OwnMenuPut(PlayerNo player) {
    g_menu.event_answered[player.row()] = 0; // (its answer went to the group this copy left; the world put in may wait for the menu of that very number)
}

// The line's reset (a place's start, a session's): no player's menu or pause is open on this copy, whoever's was. The marks
// alone: the menu itself ended with its place. A mark kept from a session that ended (a town left by MainLoop's own mode exit,
// which runs no menu exit) had the next session's floor run the world's frame beside a menu nobody had open, in its first
// scene, before the floor has a map: a crash (DCO2-NEW-coop-s7-second-session-crash).
void ResetOwnMenu(PlayerNo) {
    g_menu = OwnMenu{};
}

} // namespace coop

using namespace coop;

void CoopSeamPlayerOwnPass(void (*pass)()) {
    // A pass that changes the map's size is its player's map key (DngPlayerMapKey): kept as this copy's own (own_options.cpp).
    const auto keep_map = [&pass] {
        const SV_CONFIG_OPTION *config = GetSaveData() != nullptr ? GetSaveData()->GetConfig() : nullptr;
        const int               map = config != nullptr ? config->map : 0;
        pass();
        if (config != nullptr && config->map != map) {
            KeepMapSize(config->map);
        }
    };
    if (!Resident()) {
        keep_map();
        return;
    }
    if (SV_CONFIG_OPTION *config = GetSaveData() != nullptr ? GetSaveData()->GetConfig() : nullptr; config != nullptr) {
        // The map's size is a player's own option: the save holds that of the player this copy draws.
        CoopSeamViewStatic(&config->map, static_cast<int>(sizeof(config->map)), "config->map");
    }
    CCameraControl *camera = DungeonCamera();
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            if (!player || IsView(*player)) {
                keep_map(); // (the size the save holds is the drawn player's: above)
            } else {
                pass();
            }
            CameraOut(player, camera);
        },
        [](PlayerNo player) { return !HasEvent(player) && !Fishes(player); });
    CameraOfView(camera);
}

namespace {
// The menu a player's pass asked for: its own, on the copy that shows it.
void OpenAsked(PlayerNo player) {
    if (IsView(player) && OwnRow(player).PlaysNow() && !g_menu.owner) {
        g_menu.owner = player;
        g_menu.opening = true;
        OwnRow(player).menu.open = true;
        coop::LogLine("players: own menu: player %d's opens\n", player.number());
    }
}
} // namespace

// The game's key step ended at the sub game, so one player's fishing on a floor stood everyone. Here it runs in its taker's pass, that player's own
// camera in, as a town's (camera.cpp CoopSeamTownSubGame), and the menu it asks for is that player's own; then the step goes on for the others: its
// passes leave the fisher out, and in theirs no sub game runs.
int CoopSeamFloorSubGame(int (*sub)()) {
    const std::vector<PlayerNo> fishers = Fishers();
    if (!Resident() || fishers.empty()) {
        return sub();
    }
    CCameraControl *camera = DungeonCamera();
    for (const PlayerNo fisher : fishers) {
        AsFisher(fisher, [&] {
            CameraIn(fisher, camera);
            if (camera != nullptr && TickRow(fisher).pad.read) { // (the step's angle is the player's, never the image's)
                camera->angle = TickRow(fisher).pad.yaw;
            }
            g_held.clear();
            HoldScreenOfWorld();
            const auto world = DngStatus.mode;
            sub();
            if (DngStatus.mode != world) { // (its triangle: the menu is its player's, the mode stays the world's)
                PutHeldBack();
                OpenAsked(fisher);
            }
            g_held.clear(); // (else what it wrote is the fishing's own, its first cross-fade, and stands)
            OwnAngleBack(fisher, camera);
            CameraOut(fisher, camera);
        });
    }
    CameraOfView(camera);
    return 1;
}

int CoopSeamPlayerMenuRequest(int (*request)()) {
    if (!Resident()) {
        return request();
    }
    int             plain = 1;
    CCameraControl *camera = DungeonCamera();
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            g_held.clear();
            if (player) {
                HoldScreenOfWorld();
            }
            TakeChange(player.has_value()); // a member's quick change is the trade's: the block's own change lines wait for it
            const int                   went = request();
            const std::optional<HeroId> change = ChangeTaken();
            if (player && change) {
                // The step's (the trade): an ask of the player who plays the hero (nothing changes until a yes: its key pass
                // runs), or the player's own change, run on every copy between two ticks (its key pass left out, as the game
                // leaves the asker's out). No menu opens; the request's own change lines run at the change.
                PutHeldBack(); // (the request's held values as they were: its change lines did not run)
                TickRow(*player).asked_menu = !TradeRequest(*player, *change);
                CameraOut(player, camera);
                return;
            }
            if (player && !g_menu.owner && HeldChanged() && EveryMemberHeld(*player)) {
                // Every member in a menu or a pause: the game's own menu holds the world (its writes stand, and the frame's
                // key pass is left out as the game leaves it out).
                g_held.clear();
                TickRow(*player).asked_menu = went == 0;
                plain = went;
                CameraOut(player, camera);
                return;
            }
            const bool asked = PutHeldBack(); // the request's own: the menu is the asker's, the mode stays the world's
            if (!player) {
                plain = went;
            } else {
                TickRow(*player).asked_menu = went == 0;
                if (asked) {
                    OpenAsked(*player);
                }
            }
            CameraOut(player, camera);
        },
        [](PlayerNo player) { return !TickRow(player).asked_menu && !HasEvent(player) && !Fishes(player); }); // (a Spheda shot's keys are its script's; a quick-loadout equip asked already this tick)
    CameraOfView(camera);
    seal::Step(MayChangeHero);  // (a change it makes is the player's own, run with the trade's)
    seal::SwapsAgreed();
    trade::Step(MayChangeHero); // the trade's one deciding place, once a tick, after every member's request
    return plain;
}

namespace {
// LOCAL, lifetime: tick. The quick-loadout panel's routine runs now, for a player with a window of its own up (CoopSeamQuickLoadoutPanel).
// Never while the step equips a slot (the port's Equip asks Usable too, on every copy alike).
bool g_panel_rests = false;
} // namespace

int CoopSeamPlayerLoadoutKey(int (*key)(), int *request, void *slots, int slot_bytes, int entry_bytes, int per_chara) {
    if (!Resident() || entry_bytes != PlayerLoadout::kEntryBytes) {
        return key(); // the plain game: the port's own block reads its panel's request
    }
    auto *const at = static_cast<unsigned char *>(slots);
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            if (!player) {
                return;
            }
            const PlayerLoadout asked = TakeLoadout(*player); // (kept since it was handed on: players.hpp KeepAsks)
            TakeChange(true); // the equip's quick change is the trade's, as a key's (its change lines run at the change)
            const int                   went = KeyAsked(key, request, at, slot_bytes, per_chara, asked);
            const std::optional<HeroId> change = ChangeTaken();
            if (went == 0 && change) {
                TickRow(*player).asked_menu = !TradeRequest(*player, *change); // (the port's rule: the asker's keys wait)
            }
        },
        [](PlayerNo player) { return LoadoutKept(player) && !trade::GearStays(player); }); // (a slot asked while a trade's answer is on its way waits for it)
    return 1;
}

bool coop::PanelRests() {
    return g_panel_rests;
}

// The panel's own key is read from the PC's input, not from a pad (InputHostHeld, bound to Down), so the pad at rest under a window of
// its player's own does not keep it from it: there the panel's routine runs as where it cannot be used (its Usable: CoopSeamShotKeys),
// so an open panel closes, none opens, and a Down held as the window closes is no new press (DCO2-NEW-coop-loadout-under-menu).
void CoopSeamQuickLoadoutPanel(void (*own)(), int *request, void *slots, int slot_bytes, int entry_bytes, int per_chara) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!Resident() || !view || !OwnRow(*view).seat || CurrentPlace() != Place::kDungeon ||
        entry_bytes != PlayerLoadout::kEntryBytes) {
        own(); // the plain game, or no panel to use here
        return;
    }
    BeginPart(*view);
    if (!g_part.open) {
        own();
        return;
    }
    const int before = GamePad__2.pad[0].button;
    g_panel_rests = OwnWindowUp(*view, OwnRow(*view));
    own();
    g_panel_rests = false;
    if (const int taken = before & ~GamePad__2.pad[0].button; taken != 0) { // the face buttons the panel kept from the game
        TickRow(*view).pad.buttons &= ~taken;
        TickRow(*view).pad_image = false;
    }
    CUserDataManager *user = GetUserDataMan();
    const int         chara = user != nullptr ? user->active_chr_no : -1;
    const int         at = (chara * per_chara + *request) * PlayerLoadout::kEntryBytes;
    if (*request >= 0 && *request < per_chara && chara >= 0 && at + PlayerLoadout::kEntryBytes <= slot_bytes) {
        PlayerLoadout &asked = OwnRow(*view).loadout; // the step equips it in the player's pass, with its next pad
        asked.slot = *request;
        std::memcpy(asked.entry.data(), static_cast<const unsigned char *>(slots) + at, PlayerLoadout::kEntryBytes);
    }
    *request = -1;
    EndPart();
}

void CoopSeamDngMenuInit(void (*own)()) {
    if (!g_menu.owner || !g_menu.opening) { // the plain game, a menu every member holds the world for, an event's menu
        DngStatus.mode == DNG_STATUS_EVENT_MENU ? OpenDngEventMenu(own) : own();
        return;
    }
    AsOwner(*g_menu.owner, own); // (its probes 1 and 2 inside: the open's own part, ended at probe 2)
}

namespace {

// LOCAL, lifetime: floor (a save screen's; set anew as one opens). This copy's side of the save screen an event's menu opened: its player
// here has left it and the word is on its way, and this frame's draw of it was left out (the world is drawn in its place).
struct SaveScreenHere {
    bool left = false;
    bool world = false;
    bool waits = false; // its player has said yes, and a friend's talk is half done (CoopSeamSaveYes)
};
SaveScreenHere g_save_here;

// The save screen is this copy's own player's, in a frame it plays itself: never in one it replays. Any player seated here, not only the
// one this copy draws: with two seats on a copy the second's screen was stepped by no copy at all, and the place stood still for good.
// It holds the place for everyone, so it is what this copy shows meanwhile.
bool SaveScreenIsOurs() {
    const std::optional<PlayerNo> player = SaveScreenNow().player;
    return player && OwnRow(*player).PlaysNow();
}

// The world as it stands in place of another player's save screen, once the menu's frame has drawn nothing: the game's own draw, as a
// held frame's (HeldFrame), with the world's mode, lights and projection in, and the scene's own fade over it (the town's frame draws its).
void WorldForSaveScreen() {
    if (!g_save_here.world || InPass()) {
        return;
    }
    g_save_here.world = false;
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view) {
        return;
    }
    const bool  town = CurrentPlace() == Place::kTown;
    const bool  menu = MenuPosData != nullptr; // (the menu's last frame has put the world's back itself: MenuExitCore)
    const float projection = mgGetProjection();
    const int   light = menu ? mgActiveLighting(0, 0) : 0; // (0: the world's, editloop.cpp InitEditLoop; the menu's is 3)
    if (menu) {
        mgSetProjection(MenuDrawEnv->old_projection);
    }
    OwnGuardBegin(*view, "save screen's world");
    if (town) {
        const int mode = std::exchange(PortTownLoopMode, static_cast<int>(EDIT_LOOP_WALK));
        EditDraw();
        PortTownLoopMode = mode;
    } else {
        const StandingWorld stands;
        const auto          mode = std::exchange(DngStatus.mode, DNG_STATUS_EVENT);
        DngMainDraw();
        DngStatus.mode = mode;
        GetMainScene()->fade.Draw();
    }
    OwnGuardEnd("save screen's world");
    if (menu) {
        mgSetProjection(projection);
        mgActiveLighting(light, 0);
    }
}

} // namespace

void coop::ResetSaveHere() {
    g_save_here = SaveScreenHere{};
}

// The save screen an event's menu opens (players taker.hpp SaveScreen). The game stepped it on every copy by its player's pad, while its
// list is each PC's own (SaveSlotRefresh), so one player's choice was made on every PC's list: a row new on one was a friend's save on
// another, and it was written over (DCO2-NEW-coop-s10-own-save). Its player is the one the event's menu runs as when it opens
// (EventMenuPlayer); it closes once that player has left.
int CoopSeamSaveScreenKey(CSaveMenuClass &menu) {
    if (g_part.open) {
        return 0; // (its player's own menu, on this copy alone: nobody else waits for it)
    }
    const bool closing = menu.CBaseMenuClass::mode == MENU_ASK_MODE_CLOSE;
    if (SaveScreenNow().step == SaveScreenStep::kClosing) {
        if (closing) {
            return 0; // (the game's own closing frames, on every copy)
        }
        SaveScreenTo(SaveScreenStep::kNone); // (that screen is over: this is another)
    }
    if (SaveScreenNow().step == SaveScreenStep::kNone) {
        if (!LockstepInputsOn() || menu.mode != SAVE_MENU_MODE_SAVE) {
            return 0; // (no link, a load's list: the game's own)
        }
        const std::optional<PlayerNo> player = EventMenuPlayer();
        // A save point's, whose player left in its fade: closed at once on every copy. (A floor list whose player left is the holder's to
        // answer, and its Save is then that one's own press.) With no player at all nobody's choice may be made on every list: closed too.
        if (!player || (MenuCommonInfo->open_type == MENU_OPEN_SAVE && EventTakerLeft())) {
            SaveScreenTo(SaveScreenStep::kLeft);
            coop::LogLine("players: own save: the save screen's player left before it was up: closed\n");
            return 0;
        }
        SaveScreenTo(SaveScreenStep::kOpen, player);
        g_save_here = SaveScreenHere{};
        coop::LogLine("players: own save: player %d's save screen opens, %s\n", player->number(), SaveScreenIsOurs() ? "on this copy" : "on its own copy");
    }
    const PlayerNo player = *SaveScreenNow().player;
    if (SaveScreenNow().step == SaveScreenStep::kOpen && InPlace(player) && EventMenuPlayer() == player) {
        return SaveScreenIsOurs() && !g_save_here.left ? 0 : 1;
    }
    SaveScreenTo(SaveScreenStep::kLeft); // (its player left it, or left the place)
    return 0;
}

// A save taken while a friend's talk is half done keeps that half for good: Parn paid, and neither the paint nor Parn. DC1 holds a plain talk's
// flags from the save till the talk is over (DCO-213); here a talk pays in items and members too, which cannot be told from the others' changes
// since, so the save waits. It waits at the game's own question, with Yes under the cursor: No and the back button leave it, nothing saved. The
// file is made in the step after the yes, from the world as it stands then (memcard.cpp SaveToMc), so it is looked at in that step.
// The place's own save screen has no wait: the talks stand still under it (PlaceHoldsTalks), and none would end.
void CoopSeamSaveYes(CSaveMenuClass &menu, int *pushed) {
    if (!g_part.open || !g_menu.owner || menu.mode != SAVE_MENU_MODE_SAVE) {
        return;
    }
    const std::optional<PlayerNo> talker = TalkHalfDone(*g_menu.owner);
    if (menu.phase == SAVE_LIST_PHASE_SAVING && talker) { // (what CSaveMenuClass::EnvSetSave set, back to the question)
        menu.phase = SAVE_LIST_PHASE_CONFIRM_SAVE;
        MenuMesForm[2]->draw_flag = true;
        menu.cursor_form->draw_flag = true;
        SetMenuReturnMsgCtrl(true);
        SaveSlotNew = false;
        g_save_here.waits = true;
        coop::LogLine("players: own save: player %d's save waits for player %d's talk\n", g_menu.owner->number(), talker->number());
        *pushed = 0;
        return;
    }
    if (!g_save_here.waits) {
        return;
    }
    const bool asks = menu.phase == SAVE_LIST_PHASE_CONFIRM_SAVE;
    if (!asks || *pushed == MENU_PUSH_BUTTON_CANCEL || MenuDCMsg[2]->GetMsgCursor() != 0) {
        g_save_here.waits = false;
        coop::LogLine("players: own save: player %d's save %s\n", g_menu.owner->number(), asks ? "is left, nothing saved" : "waits no more");
        return;
    }
    *pushed = talker ? 0 : MENU_PUSH_BUTTON_DECIDE;
}

bool coop::OwnSaveWaits() {
    return g_save_here.waits;
}

int CoopSeamSaveScreenShut(CSaveMenuClass &menu) {
    if (SaveScreenNow().step != SaveScreenStep::kLeft) {
        return 0;
    }
    // Closed here and on every copy at this tick. The two values a copy that never stepped it has not set as its player's has: its first
    // step (the list's read) behind it, the menu's keys on (KeyStep, at the end of the opening fade).
    menu.first_step = false;
    MenuCommonInfo->key_enable = true;
    SaveScreenTo(SaveScreenStep::kClosing);
    coop::LogLine("players: own save: the save screen closes (player %d's)\n", SaveScreenNow().player ? SaveScreenNow().player->number() : 0);
    return 1;
}

int CoopSeamSaveScreenClose() {
    if (SaveScreenNow().step != SaveScreenStep::kOpen || !SaveScreenIsOurs()) {
        return 0;
    }
    PlayerAct act;
    act.kind = ActKind::kSaved;
    g_save_here.left = AskAct(*SaveScreenNow().player, act); // (no room for the act: the screen stays, the press again leaves it)
    return 1;
}

int CoopSeamSaveScreenDraw() {
    if (SaveScreenNow().step == SaveScreenStep::kNone || SaveScreenIsOurs()) {
        return 0;
    }
    g_save_here.world = true;
    return 1;
}

void CoopSeamHeldValue(void *address, int size, const char *) {
    if (!InPass()) { // the plain game: the block's write stands
        return;
    }
    Hold(address, static_cast<std::size_t>(size));
}

void CoopSeamDngMenuOpen() {
    if (!g_menu.opening && !OpenEventMenu()) {
        return;
    }
    if (DngStatus.mode != DNG_STATUS_FIELD) { // the world left the field in the frame of the request: no menu
        CloseMenu();
        return;
    }
    g_menu.world_mode = DngStatus.mode;
    DngStatus.mode = DNG_STATUS_MENU;
}

// An own menu's open (MenuMainInit) draws random numbers, a full bag's page and the parts menu's: this copy's alone, as its keys and its draw are
// (MenuMainKey, MenuMainDraw).
static void MenuOpenRand(bool begins) {
    if (begins) {
        CoopSeamRandLocal(3); // (state RandScope kMenu)
    } else {
        CoopSeamRandLocalEnd(3);
    }
}

// LoopDungeonMain / EditLoop: 0 the dungeon's frame start; 1, 2 around MenuMainInit; 3, 4 around MenuMainKey; 5, 6 around
// MenuMainDraw; 7, 8 inside the close block (CoopSeamDngMenuClose runs it whole as the owner). The town's are these plus 10.
void CoopSeamMenuProbe(int where) {
    if (!g_menu.owner) {
        if (where == 14) { // the town's event menu ran its frame
            WorldForSaveScreen();
        }
        if (where == 1 || where == 11) { // a hero change run for a player in its pass (the trade): its body's storage
            MenuBodyStorage(&MenuArg);
        }
        return;
    }
    if (where >= 10) { // the town: 11, 12 around MenuMainInit; the rest of its frame is CoopSeamTownMenuOver's
        if (where == 11 && g_menu.opening) {
            g_menu.world_rate = mgFrameRate;
            g_menu.ticks = 0;
            if (g_menu.event_menu != 0 && (MenuArg.open_type == MENU_OPEN_SHOP || MenuArg.open_type == MENU_OPEN_SAVE)) {
                OwnMenuSong(*g_menu.owner);
            }
            MenuOpens(); // (before the part: a menu's static that a part keeps for its player is the world's here)
            BeginPart(*g_menu.owner);
            MenuBodyStorage(&MenuArg);
            OwnMenuStack(&MenuArg);
            if (g_menu.town_mode == EDIT_LOOP_EDIT_MENU) {
                MenuArg.open_type = MENU_OPEN_GEORAMA;
                MenuArg.param[0] = -1; // (as a press asks it: TownMenuRequest)
            }
            MenuOpenRand(true);
        } else if (where == 12 && g_menu.opening) {
            MenuOpenRand(false);
            EndPart();
            g_menu.opening = false;
            g_menu.opened_now = true;
            PortTownLoopMode = g_menu.world_mode; // the request's mode was the menu's own: the world's stays
        }
        return;
    }
    switch (where) {
        case 0:
            if (OwnMenuFrame()) {
                g_menu.world_mode = DngStatus.mode;
                DngStatus.mode = DNG_STATUS_MENU;
            }
            return;
        case 1:
            g_menu.world_rate = mgFrameRate;
            g_menu.world_light = mgActiveLighting(0, 0);
            mgActiveLighting(g_menu.world_light, 0);
            g_menu.ticks = 0;
            MenuOpens();
            [[fallthrough]];
        case 3:
        case 5:
            BeginPart(*g_menu.owner);
            if (where == 1) {
                GetMainScene()->fade.ResetFade(); // (the request's own line, on the player's own fade: the part holds it)
                MenuBodyStorage(&MenuArg);
                OwnMenuStack(&MenuArg);
                MenuOpenRand(true);
            }
            return;
        case 2:
        case 4:
        case 6:
            if (where == 2) {
                MenuOpenRand(false);
            }
            EndPart();
            if (where == 2) {
                g_menu.opening = false;
            }
            if (where != 4) { // after the open and after the menu's draw: the rest of the frame reads the world's mode
                DngStatus.mode = g_menu.world_mode;
            }
            return;
        default:
            return;
    }
}

namespace {
// LOCAL, lifetime: process (LoopDungeonMain hands it each frame). The loop's field frame, the game's own (DngFieldFrame).
void (*g_dng_field_frame)(int &key) = nullptr;
} // namespace

void CoopSeamDngFieldFrame(void (*once)(int &key)) {
    g_dng_field_frame = once;
}

// The world's frame beside an own menu is the loop's own field frame (DngFieldFrame): the key, then the step unless the key
// opened the menu. It was a restatement that stepped only while the mode stayed the field's: the frame whose key started an
// event (a hero's fall) stepped the world on every copy but the menu's, and the copies parted (DCO2-NEW-coop-s7-own-menu-acts-world-step).
void CoopSeamDngMenuWorld() {
    g_menu.world_drew = false;
    if (!OwnMenuFrame() || DngStatus.mode != DNG_STATUS_MENU || g_dng_field_frame == nullptr) {
        return;
    }
    g_menu.ticks += mgFrameRate; // the menu keeps its own pace; the world steps once in each of its own
    if (g_menu.ticks < g_menu.world_rate) {
        g_menu.menu_only = true;
        return;
    }
    g_menu.ticks -= g_menu.world_rate;
    if (WorldHeld()) {
        return; // a held frame (players.hpp WorldHeld): the world's frame is left out on every copy; the menu's frame is the link's
    }
    const unsigned long long work_before = g_work.watch ? WorkSum() : 0;
    const int menu_rate = mgFrameRate;
    mgFrameRate = g_menu.world_rate;
    DngStatus.mode = g_menu.world_mode; // (the world's pause flags are the world's: the menu's pad-reset bit is its own, CoopSeamMenuPadReset)
    int key = 0; // (the world's key: the menu's frame reads its own)
    g_dng_field_frame(key);
    if (g_dng_fade_step != nullptr) {
        g_dng_fade_step(); // the world's fade, once a world frame, after its mode's frame, as the loop steps it (CoopSeamDngFadeStep)
        if (OwnEvents()) {
            StepLeftFades(); // (a Spheda shot's own: shot.cpp)
        }
    }
    const int menu_light = g_menu.world_light >= 0 ? mgActiveLighting(g_menu.world_light, 0) : -1;
    DngMainDraw();
    if (g_work.watch && WorkSum() != work_before) {
        ++g_work.world_writes;
    }
    g_menu.world_drew = true;
    RetakeBackdrop();
    if (menu_light >= 0) {
        mgActiveLighting(menu_light, 0);
    }
    g_menu.world_mode = DngStatus.mode;
    DngStatus.mode = DNG_STATUS_MENU;
    mgFrameRate = menu_rate;
}

int CoopSeamDngMenuEnded(void (*close)()) {
    // (an asked close waits for a frame the world draws: a frame of the menu alone would end with nothing drawn)
    const bool over = OwnMenuFrame() && g_menu.event_menu != 0 && EventMenuNo(*g_menu.owner) != g_menu.event_menu; // (its event was called off)
    if (!OwnMenuFrame() || (g_menu.world_mode == DNG_STATUS_FIELD && !(over && g_menu.world_drew) && (!g_menu.close_asked || !g_menu.world_drew))) {
        return 0;
    }
    const int world = g_menu.world_mode;
    CloseAsOwner(FloorClose(close));
    DngStatus.mode = static_cast<decltype(DngStatus.mode)>(world);
    CloseMenu();
    g_menu.ended = true;
    return 1;
}

void CoopSeamManualStorage(mgCMemory **storage) {
    if (g_menu.owner) {
        ++g_work.manual_topics; // a row sees the movie topic start
    }
    if (!g_menu.owner || storage == nullptr || *storage == nullptr) {
        return; // the plain game, or a menu that is nobody's own: the bodies' storage, as the game gave it
    }
    OwnBlock(g_work.scratch, g_work.scratch_quadwords, (*storage)->stGetSize());
    *storage = &g_work.scratch;
}

// The manual's movie topic (recipe 1431): told at its start (playing 1) with the movie's own end; at its end (0) the game's
// own end runs here.
void CoopSeamManualMovie(void (*own)(), int playing) {
    if (playing != 0) {
        g_menu.manual_movie_end = own;
        return;
    }
    g_menu.manual_movie_end = nullptr;
    own();
}

// The game's menu exit (MenuMainExit, recipe 1410), every end of the menu: its own close, or from outside, an event or a
// world move that ends a player's own menu (CoopSeamDngMenuEnded, CoopSeamTownMenuOver, EndOwnMenuWithMode, EndOwnMenuWithFloor). What runs under the menu ends with
// it, however it ends (DC1 DCO-515: the screen closes itself as soon as the menu under it stops running it;
// DCO2-NEW-coop-s7-own-menu-outside): the manual's movie, if it still plays, by the movie's own end (an event ended the
// menu mid-movie: its sound played on the owner's copy and the movie stayed live past its page), and co-op's lobby page and
// Multiplayer row (lobby_screen.cpp MenuPagesEnded). The game's own menu ends only at its own close, where neither is left.
void CoopSeamMenuExit() {
    if (g_menu_by) { // (a hero change's menu: the open one stands, with its pages)
        return;
    }
    if (void (*const end)() = g_menu.manual_movie_end; end != nullptr) {
        g_menu.manual_movie_end = nullptr;
        coop::LogLine("players: own menu: the menu ended under the manual's movie: the movie ends with it\n");
        end();
    }
    MenuPagesEnded();
}

int CoopSeamManualParty() {
    return g_menu.owner ? 0 : 1;
}

// The manual's movie topic's music (menuop.cpp ManualMusicStop, ManualMusicPlay, ManualMusicBack, ManualBattleMusic, moved
// unchanged): the game stops the world's music for the movie (the floor's battle-music pause bit, the scene's song stopped with
// every voice of the first sound core keyed off (sndStopVoice), every port's sequences stepped, the movie's pack loaded and played as the scene's music, the ports of the
// map's sounds quiet, the battle music's volume faded) and puts it back at the topic's end. That is the world's music: the
// step reads it (the pause bit is summed, part mode, and BattleAreaBGMCtrl reads it; the scene's song and the mixer's sequences run in the world's ticks on every copy), and in a player's own
// menu it would change on this copy alone while the world runs on, and stay changed if the world's event ends the menu
// mid-movie (DCO2-NEW-coop-s7-own-menu-music; DC1 coop_audio.hpp: the state is the world's, what is heard the copy's). 1: the
// game's own lines run (its own menu, the plain game); 0 in a player's own menu: the world's music goes on as it is on every
// copy, and the owner hears the movie's own sound, which its copy's mixer plays (the movie's port, MovieStartAudio).
int CoopSeamManualMusic() {
    return g_menu.owner ? 0 : 1;
}

// The Character page's YES in a player's own menu: the page's change lines (the active hero set, the monster form's effects
// deleted, the party's storage repartitioned and its model loaded) would change the hero on this copy alone, while every
// other copy's world keeps the old one (DCO2-NEW-coop-s7-own-chr-page). The pick is the player's, as its quick-change key's is:
// its trade input (TradeSay::kAsk with the game's character), which every copy's step makes the trade's ask of the player who
// plays the person, or the player's own change that the game's quick change runs in its pass on every copy between two ticks
// (trade.hpp). Nothing of the change happens here; the menu closes by the loop's own close at its next frame the world
// draws (a quick change opens no menu: the player plays on while its ask stands), and the pick goes with that close, after
// the close's own ask that sets the hero active again (CloseMenu).
int CoopSeamChrPageChange(int chr) {
    if (g_part.open && g_menu.owner) { // (the menu's storage as the page's change would hand it: the cause's line, its ledger)
        coop::LogLine("players: own menu: Character page YES: player %d hero %d storage %s part workspaces %s\n",
                      g_menu.owner->number(), chr, MenuArg.chara_stack != nullptr ? "set" : "none",
                      MenuArg.base_chara_stack != nullptr ? "set" : "none");
    }
    if (!g_part.open || !g_menu.owner) {
        return 0; // (the plain game, the game's own menu that holds the world: the page's own change)
    }
    if (!HeroId::FromChrNo(chr)) {
        return 0;
    }
    g_menu.close_said = PlayerTradeInput{TradeSay::kAsk, chr};
    g_menu.close_asked = true;
    coop::LogLine("players: own menu: player %d's Character page asks hero %d; the menu closes\n", g_menu.owner->number(), chr);
    return 1;
}

// The Monster Transform page's transform in a player's own menu: its lines (the monster form's effects deleted, the party's
// storage repartitioned for the form, the badge's form and the player's set, the active hero set, the form's model loaded)
// would change the player on this copy alone; on a floor the repartition is handed no storage and ends the game, as the
// Character page's change did (DCO2-NEW-coop-s7-own-transform). The form picked is the player's act (players acts.cpp kForm:
// the transform's own two lines, then the player's pick of the monster form by the trade, as the Character page's pick is:
// the game's quick change loads the form in the player's pass on every copy), run by every copy's step in its pass at one
// tick. Nothing of the transform happens here; the menu closes by the loop's own close at its next frame the world draws, and
// the act goes with that close (CloseMenu: after the close's own ask that sets the hero active again, so the change comes
// after it on every copy, as the game's close follows its transform). With no room for the act (its input full) the menu
// closes with nothing asked, said.
int CoopSeamMonsterTransform(int badge, int form) {
    if (!g_part.open || !g_menu.owner) {
        return 0; // (the plain game, the game's own menu that holds the world: the page's own transform)
    }
    if (badge >= 0 && badge < MOS_SELECT_BADGE_NUM && form >= 0 && form < MONSTER_PROGRESS_LEVEL_NUM) {
        g_menu.close_act = PlayerAct{ActKind::kForm, ActPlace{ActPlaceKind::kMonster, badge, 0}, {}, {}, form};
    }
    g_menu.close_asked = true;
    coop::LogLine("players: own menu: player %d's Monster Transform asks badge %d form %d; the menu closes\n", g_menu.owner->number(),
                  badge, form);
    return 1;
}

namespace {
// That way out as its player's act (players player_table.hpp kLeave): the next loop, the map, the floor. fades: said at the menu's YES.
PlayerAct MenuWay(const std::array<int, 3> &way, bool fades) {
    return PlayerAct{ActKind::kLeave, ActPlace{ActPlaceKind::kNone, way[1] % 100, 0}, ActPlace{ActPlaceKind::kNone, way[1] / 100, 0},
                     ActPlace{ActPlaceKind::kNone, way[2] + 1, fades ? 1 : 0}, way[0]};
}
} // namespace

// A player's own menu closed on a way out of the place (the world map, the floor map's way to town, the escape item, the support
// character's return; s9-floors-apart): the close's own lines would take this copy alone to its next loop, unsaid to the others. It is
// the player's act (players leave.hpp): every copy's step hears it, the link parts the players, and the goer's copy runs those lines.
int CoopSeamMenuMove() {
    if (!g_part.open || !g_menu.owner) {
        return 0; // (the plain game, or an event's menu: the close's own lines)
    }
    const std::array<int, 3> way = {CurrentPlace() == Place::kTown ? MenuArg.result[0] : 0, std::max(0, MenuArg.result[1]), std::clamp(MenuArg.result[2], -1, 98)};
    if (!g_menu.way_ahead) {
        g_menu.close_act = MenuWay(way, false);
    } else if (*g_menu.way_ahead != way) {
        coop::LogLine("players: own menu: the way asked at the YES was another (loop %d, map %d, floor %d): that one stands\n", (*g_menu.way_ahead)[0], (*g_menu.way_ahead)[1],
                      (*g_menu.way_ahead)[2]);
    }
    coop::LogLine("players: own menu: player %d's menu closes on a way out (loop %d, map %d, floor %d)%s\n", g_menu.owner->number(), way[0], way[1], way[2],
                  g_menu.way_ahead ? ", asked at its YES" : "");
    return 1;
}

void coop::AskWayAhead(int loop, int map, int floor) {
    const std::array<int, 3> way = {loop, std::max(0, map), std::clamp(floor, -1, 98)};
    if (!g_menu.owner || g_menu.event_menu != 0 || g_menu.way_ahead || !AskAct(*g_menu.owner, MenuWay(way, true))) {
        return; // (no room among its acts: the close asks)
    }
    g_menu.way_ahead = way;
    coop::LogLine("players: own menu: player %d's way out is asked as its menu fades (loop %d, map %d, floor %d)\n", g_menu.owner->number(), way[0], way[1], way[2]);
}

bool coop::WayFades(PlayerNo player) {
    return g_menu.menu_only || (g_menu.owner == player && g_menu.way_ahead.has_value());
}

// The menu's pages at the YES that closes the menu for good on a way out, its fade begun (recipes 2930 to 2932): the support character's, the world map's (dungeon
// -1: the result stands already), and the floor map's, whose close still makes its floor a loop and a map by the game's own routine where a town's
// menu opened it (called 1: by the world map; 2: by itself). A YES that only opens the floor list is none: the list can be closed again.
void CoopSeamWayPicked(int dungeon, int called) {
    if (!g_part.open || !g_menu.owner) {
        return;
    }
    int loop = MenuArg.result[0], map = MenuArg.result[1];
    if (CurrentPlace() == Place::kDungeon) {
        if (MenuArg.end_code == MENU_END_DNG_MOVE && MenuArg.result[2] == 0 && called == 0) { // (the close's own question: dng_main.cpp:1079)
            AskWayAhead(0, map, 0);
        }
        return;
    }
    if (dungeon < 0 ? MenuArg.end_code != MENU_END_WORLD_MOVE : called == 0) {
        return;
    }
    if (dungeon >= 0) {
        loop = called == 1 ? LOOP_DUNGEON : LOOP_EDIT;
        map = called == 1 ? dungeon : map;
        CScene *const scene = GetMainScene();
        const auto    now = scene->now_map_no; // (the routine writes it for one dungeon's town: the close's to do)
        MakeDngTreeMapJumpNo(dungeon, MenuArg.result[2], &loop, &map);
        scene->now_map_no = now;
    }
    AskWayAhead(loop, map, MenuArg.result[2]);
}

bool coop::OpenPartsMenu() {
    if (g_menu.answered && !InPartsMenu(*g_menu.answered)) {
        g_menu.answered.reset(); // (its answer has run)
    }
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || g_menu.owner || g_menu.answered == view || !InPartsMenu(*view) || !OwnRow(*view).PlaysNow() ||
        PortTownControlMode != EDIT_CONTROL_PLAYER || PortTownLoopMode != EDIT_LOOP_WALK) {
        return false;
    }
    g_menu.owner = view;
    g_menu.opening = true;
    g_menu.world_mode = PortTownLoopMode;
    g_menu.town_mode = EDIT_LOOP_EDIT_MENU;
    OwnRow(*view).menu.open = true;
    coop::LogLine("players: own menu: player %d's parts menu opens\n", view->number());
    return true;
}

// TownMenuClose's parts menu branch. The game's one menu runs in its builder's pass (players taker.cpp) and its answer is that
// player's there. A builder's own menu ran on this copy alone: what it picked is the player's act, and every copy's step runs these
// lines with it, in the player's pass on one tick (players georama_own.cpp RunPartsAct).
void CoopSeamTownEditMenuClose(void (*once)()) {
    if (!g_part.open || !g_menu.owner || g_menu.town_mode != EDIT_LOOP_EDIT_MENU) {
        once();
        return;
    }
    g_menu.close_act = PartsAnswer(true);
    PortTownLoopMode = EDIT_LOOP_EDIT;
}

int CoopSeamDngMenuGone() {
    const bool gone = g_menu.ended;
    g_menu.ended = false;
    return gone ? 1 : 0;
}

namespace {
bool MayStandBy() {
    return g_work.game_stack != nullptr && MenuMayStandAside();
}
} // namespace

// Before a hero change (trade.cpp). The game has one menu, and the change runs in it: the one open here was shut for whoever's change came, so
// each time a friend got into the Ridepod or took a form, your menu closed (DCO2-NEW-coop-s7-menu-beside-change). It is shut for its own player's
// change or trade alone; for another's it stays, put by while the change runs (players menu_aside.ipp, ChangeHero). Where it cannot be put by (no
// list beside the exe, a place whose texture table has no blocks for it) it is shut as before.
void coop::EndOwnMenu(void (*close)()) {
    if (!OwnMenuFrame()) {
        return;
    }
    const std::optional<trade::Due>    due = trade::DueNow();
    const std::optional<trade::Change> change = trade::ChangeNow();
    const PlayerNo                     owner = *g_menu.owner;
    const bool                         its = (due && (due->first == owner || due->second == owner)) || (change && change->player == owner);
    if ((due || change) && !its && MayStandBy()) {
        return;
    }
    ShutOwnMenu(close);
}

namespace {

const mgCMemory *MenuOut(PlayerNo changer) {
    if (OwnMenuFrame() && (g_menu.owner == changer || !MayStandBy())) {
        ShutOwnMenu([] { MenuMainExit(); }); // (its own change after another's in one block: EndOwnMenu saw the first alone)
    }
    if (!g_menu.owner) {
        return nullptr;
    }
    const bool stands = OwnMenuFrame(); // (not: asked, the game's menu not made yet)
    g_menu_by = std::exchange(g_menu, OwnMenu{});
    return stands ? &g_work.stack : nullptr;
}

void MenuIn() {
    if (g_menu_by) {
        g_menu = *g_menu_by;
        g_menu_by.reset();
    }
}

} // namespace

void coop::OwnMenuStart() {
    SetOpenMenu(OpenMenuPart{MenuOut, MenuIn});
}

void coop::ShutOwnMenu(void (*close)()) {
    if (!OwnMenuFrame()) {
        return;
    }
    CloseAsOwner(close);
    CloseMenu();
}

// MainLoop's mode exit leaves a town with its scene's own exit alone (PreExitLoop): the town's loop, which ends a player's own
// menu by the game's exit at each of its own ends (CoopSeamTownMenuOver), does not run again, so the menu ends here the same
// way. A floor's loop runs once more there (DNG_STATUS_EXIT) and ends its own (CoopSeamDngMenuEnded).
void coop::EndOwnMenuWithMode() {
    if (!g_menu.owner || CurrentPlace() != Place::kTown) {
        return;
    }
    coop::LogLine("players: own menu: player %d's ends with its town's mode\n", g_menu.owner->number());
    if (g_menu.opening) { // (asked, the game's menu not made yet: the request is dropped, as a town's own end drops it)
        CloseMenu();
        return;
    }
    ShutOwnMenu([] { MenuMainExit(); });
}

namespace {
void EndMenuNow(const char *why) {
    if (g_menu.pauser) {
        PauseEnd();
        OwnRow(*g_menu.pauser).menu.paused = false;
        g_menu.pauser.reset();
    }
    if (!g_menu.owner) {
        return;
    }
    coop::LogLine("view: player %d's own menu ended where it stands (%s)\n", g_menu.owner->number(), why);
    if (g_menu.opening) {
        CloseMenu();
        return;
    }
    const int world = g_menu.world_mode;
    AsOwner(*g_menu.owner, [] { MenuMainExit(); });
    if (CurrentPlace() == Place::kDungeon) {
        DngStatus.mode = static_cast<decltype(DngStatus.mode)>(world);
    }
    CloseMenu();
}
} // namespace

void coop::EndOwnMenuHere() {
    EndMenuNow("another copy's state is put here");
}

// The floor's loop ends in this frame by a way out its menus' own ends never see (CoopSeamDngLeave runs after them): the menu ends here, or its
// player's row says for good that it is open, and the player stands still in the next place, no way out of it taken.
void coop::EndOwnMenuWithFloor() {
    const auto ends = DngStatus.mode; // (the loop's exit stands)
    if (OwnMenuFrame()) {
        MenuArg.end_code = MENU_END_DNG_MOVE; // (a way out, to the game's exit: MenuExitCore puts a fishing rod away, and starts no fishing)
    }
    EndMenuNow("its floor is left");
    DngStatus.mode = ends;
}

void CoopSeamDngMenuClose(void (*close)()) {
    if (!g_menu.owner) {
        close();
        return;
    }
    const bool event = g_menu.event_menu != 0;
    CloseAsOwner(FloorClose(close));
    if (event) {
        DngStatus.mode = DNG_STATUS_FIELD; // (the game's close of the floor's own menu says it itself: DngMenuClose)
    }
    CloseMenu();
}

bool coop::TakeMenuOnlyFrame() {
    const bool menu_only = g_menu.menu_only;
    g_menu.menu_only = false;
    return menu_only;
}

int coop::WorldFrameRate() {
    return g_menu.owner && g_menu.world_rate > 0 ? g_menu.world_rate : mgFrameRate;
}

// SetMenuFrameRate: the menu's own rate is the game's (1); its close puts the world's rate back as it was at the open, not
// the game's literal 2.
int CoopSeamMenuFrameRate(int value) {
    if (!g_menu.owner || g_menu.opening || value == 1 || g_menu.world_rate <= 0) {
        return 0;
    }
    mgFrameRate = g_menu.world_rate;
    return 1;
}

// M8's probe points that the real way does not need: the step on the frame a menu opens runs by itself (a request leaves the
// world's mode alone), and the frame MenuCapture ends inside the open stays the menu's (this copy's world is one frame late
// from it: the link's catch-up, stage 7). Their recipe lines go when the chain under them is next remade.
void CoopSeamDngMenuOpenStep() {}
void CoopSeamMenuCaptureFrame() {}
void CoopSeamTownMenuWorld() {}

void CoopSeamFramePad() {
    WorldForSaveScreen(); // (a floor's: its event menu ran its frame)
    QuestionsFrame();
    WindowMomentFrame();
    WindowFrame();
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view) {
        return;
    }
    const bool dungeon = CurrentPlace() == Place::kDungeon;
    KeepStepPad();
    if (g_menu.pauser) { // the pause's own frame reads the seat; the frame's check of a new pause reads a pad at rest (the
                         // key that ends this pause would start the next: the game's own pause ends between two frames)
        if (dungeon) {
            RealPadIn(*g_menu.pauser);
            OwnPauseFrame();
        }
        GamePad__2.pad[0].button = 0;
        GamePad__2.previous_pad[0].button = 0;
        PadCtrl.Update(&GamePad__2);
        return;
    }
    if (!dungeon && OwnRow(*view).menu.open) { // the town's menu block asks its player's pause itself
        g_step_pad.held = false;
        return;
    }
    RealPadIn(*view);
}

namespace {

struct GameFrameParts {
    std::chrono::steady_clock::time_point mark;
    double                                ms[static_cast<int>(GameFramePart::kCount)] = {};
};
// LOCAL, lifetime: tick (from the link's seam's end to the next frame's). The town frame's parts so far, and the last mark (view.hpp).
GameFrameParts g_game_frame_parts;

} // namespace

void coop::GameFramePartsBegin() {
    g_game_frame_parts = GameFrameParts{std::chrono::steady_clock::now(), {}};
}

void coop::GameFramePartMark(GameFramePart part) {
    const auto now = std::chrono::steady_clock::now();
    g_game_frame_parts.ms[static_cast<int>(part)] += std::chrono::duration<double, std::milli>(now - g_game_frame_parts.mark).count();
    g_game_frame_parts.mark = now;
}

const double *coop::GameFramePartsMs() {
    return g_game_frame_parts.ms;
}

void CoopSeamFramePadEnd() {
    StepPadBack();
    GameFramePartMark(GameFramePart::kControl);
}

void CoopSeamTownMenuRequest(void (*request)(int &, int &, int &, int &, int &, int &, int &, int &), int &open_menu, int &menu_mode,
                             int &change_mode, int &menu_requested, int &menu_button, int &quick_change, int &next_chara,
                             int &menu_enabled) {
    GameFramePartMark(GameFramePart::kStep);
    if (!Resident()) {
        request(open_menu, menu_mode, change_mode, menu_requested, menu_button, quick_change, next_chara, menu_enabled);
        return;
    }
    if (PortTownLoopMode != EDIT_LOOP_WALK) {
        request(open_menu, menu_mode, change_mode, menu_requested, menu_button, quick_change, next_chara, menu_enabled);
        seal::SwapsAgreed();
        trade::Step(MayChangeHero); // the trade's one deciding place, once a tick (asks end, answers count) as on the floor
        return;
    }
    CCameraControl *camera = TownControlCamera(GetMainScene());
    const int       open_before = open_menu;
    const int       mode_before = menu_mode;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            CameraIn(player, camera);
            int asked_open = open_before;
            int asked_mode = mode_before;
            {
                const BuilderPass in(player); // (a builder's press asks its parts menu: players georama_own.hpp)
                request(asked_open, asked_mode, change_mode, menu_requested, menu_button, quick_change, next_chara, menu_enabled);
            }
            if (player) {
                TickRow(*player).asked_menu = asked_open != 0; // (its turn into the Georama mode is left out: CoopSeamTownEditSwitch)
            }
            const bool asked = asked_open != open_before;
            // A quick change is the step's (the trade, as on the floor): an ask of the player who plays the hero, or the
            // player's own change, run on every copy between two ticks (CoopSeamTownHeroChange). No menu opens for it.
            const std::optional<HeroId> change = asked && player ? TownChangeAsked() : std::nullopt;
            if (!player || (asked && !change && !g_menu.owner && EveryMemberHeld(*player))) {
                // (every member in a menu or a pause: the game's own menu holds the world)
                open_menu = asked_open;
                menu_mode = asked_mode;
            } else if (change) {
                TradeRequest(*player, *change);
            } else if (asked && IsView(*player) && OwnRow(*player).PlaysNow() && !g_menu.owner) { // the menu opens where its asker is drawn
                g_menu.owner = player;
                g_menu.opening = true;
                g_menu.world_mode = PortTownLoopMode;
                OwnRow(*player).menu.open = true;
                coop::LogLine("players: own menu: player %d's opens\n", player->number());
                open_menu = asked_open;
                menu_mode = asked_mode;
            }
            CameraOut(player, camera);
        },
        [](PlayerNo) { return true; });
    CameraOfView(camera);
    if (open_menu == 0 && OpenEventMenu()) { // (a shop's page: its player's own talk asked for it)
        open_menu = 1;
        menu_mode = EDIT_LOOP_WALK_MENU;
    }
    seal::SwapsAgreed();
    trade::Step(MayChangeHero); // the trade's one deciding place, once a tick, after every member's request
}

void CoopSeamTownMenuFrameEnd(void (*own)()) {
    g_town_menu_frame_end = own;
}

// TownMenuOpen's end of a running cross-fade (so the menu's capture shows the screen, not the fade): an own menu's open on
// this copy alone ends the player's own (a fixed camera's cross-fade left running, DCO2-NEW-coop-s7-own-camera-fade; else
// none), never the world's: the world's step reads it (a town request's quick change), and the time of day's cross-fade the
// world's step starts runs on on every copy (DCO2-NEW-coop-s7-own-fade).
void CoopSeamTownMenuOpenFade(void (*open_fade)()) {
    if (!g_menu.owner || !g_menu.opening) {
        open_fade(); // (the plain game, a menu every member holds the world for, the step's own open: a hero change)
        return;
    }
    const OwnFadeSwap swap = BeginOwnFade(*g_menu.owner);
    open_fade();
    EndOwnFade(swap);
}

// The floor loop's step of the scene's fade, once a loop frame after its mode's frame. A loop frame of an own menu is a frame
// of the menu's pace: the step there is the player's own fade's (in a part's fade, own_effects.cpp), and the world's fade
// steps in the world's frame beside it (CoopSeamDngMenuWorld), once a world frame, as on every copy; at a held frame, in
// none. On main the world's fade stepped at the menu's pace on the menu's copy alone (DCO2-NEW-coop-s7-own-fade). The frame
// an own menu ends in (CoopSeamDngMenuEnded): the world's frame, if one ran, stepped the world's fade; the player's ended.
void CoopSeamDngFadeStep(void (*once)()) {
    g_dng_fade_step = once;
    for (PlayerNo player : AllPlayers()) { // (in every mode of the floor: what cuts an own event may be everyone's, whose mode the floor has from here)
        if (const int cuts = EventCuts(player); std::exchange(g_cuts_seen[player.row()], cuts) != cuts) {
            ResetOwnFade(player);
        }
    }
    if (g_menu.ended && CurrentPlace() == Place::kDungeon) {
        return;
    }
    if (!OwnMenuFrame() || CurrentPlace() != Place::kDungeon || DngStatus.mode != DNG_STATUS_MENU) {
        once();
        if (OwnEvents()) {
            StepLeftFades();
        }
        return;
    }
    const OwnFadeSwap swap = BeginOwnFade(*g_menu.owner);
    once();
    EndOwnFade(swap);
}

// EditLoop's start: non-zero when the town's frame is left out, and this copy's own menu or pause runs alone: a frame of the
// menu's own pace, or a held frame (players.hpp WorldHeld: the world's frame left out on every copy, a frame of the link's).
int CoopSeamTownMenuOnly(void (*own)(int &, CCharacter2 *, SubGameInfo *)) {
    const bool held = CurrentPlace() == Place::kTown && WorldHeld() && !WayGoesHeld();
    if (!OwnMenuFrame() || g_menu.loop_ends || CurrentPlace() != Place::kTown) {
        if (!held) {
            return 0;
        }
        HeldFrame(); // (a menu whose frame ended the loop: its end runs at the first frame the world runs)
        return 1;
    }
    g_menu.menu_rate = mgFrameRate;
    g_menu.ticks += mgFrameRate; // the menu keeps its own pace; the world's frame runs once in each of its own
    if (g_menu.world_rate <= 0 || g_menu.ticks >= g_menu.world_rate) {
        g_menu.ticks = g_menu.world_rate > 0 ? g_menu.ticks - g_menu.world_rate : 0;
        if (!held) {
            if (g_menu.world_rate > 0) {
                mgFrameRate = g_menu.world_rate;
            }
            return 0;
        }
    } else {
        g_menu.menu_only = true;
    }
    int finish = 0;
    if (held) {
        QuestionsFrame(); // (as on the floor, whose loop goes on to its pads beside an own menu)
        WindowMomentFrame();
    }
    RunTownMenu(own, finish);
    // (RunTownMenu ran the rest of the game's menu frame, the player's own fade's step and draw.)
    g_menu.loop_ends = finish != 0; // the loop's own end runs it: the next frame is the world's
    OwnPauseAlone();
    return 1;
}

// LoopDungeonMain, after its probe 0: non-zero at a held frame (players.hpp WorldHeld) on a copy whose own menu is not open:
// the floor's frame is left out on every copy, and this copy's held frame runs (HeldFrame: its own pause, or the world's draw). A copy
// with its menu open runs the menu's frame, whose world frame is left out (CoopSeamDngMenuWorld). (A menu opens only at a frame the
// world runs: its asker is not held until its input after the request says so.)
int CoopSeamDngHeldFrame() {
    if (!WorldHeld() || WayGoesHeld() || g_menu.owner || CurrentPlace() != Place::kDungeon) {
        return 0;
    }
    HeldFrame();
    return 1;
}

void CoopSeamTownMenuOver(void (*own)(int &, CCharacter2 *, SubGameInfo *), int &finish) {
    if (g_menu.loop_ends) {
        g_menu.loop_ends = false;
        finish = 1;
    }
    if (g_menu.opening) { // the game did not open it in this frame (a load runs): the request is dropped, as the game drops it
        CloseMenu();
    }
    if (g_menu.owner && g_menu.opened_now) {
        g_menu.opened_now = false;
    } else if (g_menu.owner && CurrentPlace() == Place::kTown) {
        if (g_menu.menu_rate > 0) {
            mgFrameRate = g_menu.menu_rate;
        }
        if (finish != 0 || PortTownLoopMode != EDIT_LOOP_WALK || PortTownControlMode != EDIT_CONTROL_PLAYER || g_menu.close_asked ||
            (g_menu.town_mode == EDIT_LOOP_EDIT_MENU && !InPartsMenu(*g_menu.owner)) ||
            (g_menu.event_menu != 0 && EventMenuNo(*g_menu.owner) != g_menu.event_menu)) {
            // The world left the walk (an event's scene, the loop's end), or the menu's own page asked its close
            // (CoopSeamChrPageChange), or a parts menu's builder builds no more, or its own talk was called off: the menu ends by the game's own exit.
            AsOwner(*g_menu.owner, g_menu.event_menu != 0 ? &EventMenuExit : [] { MenuMainExit(); });
            CloseMenu();
        } else {
            RetakeBackdrop();
            RunTownMenu(own, finish);
        }
    }
    OwnPauseAlone();
}

// The game's pause flag is a copy's: a player's own pause sets it on the pauser's copy alone (CoopSeamPauseOwn). A step pass
// reads the world's pause, which an own pause never is (the world pauses only when every member is held, with the game's own
// pause): inside a pass while an own pause runs the flag reads 0, so a request (TownMenuRequest's quick change) is the same
// on every copy (DCO2-NEW-coop-s6-town-trade). The pause's own frame reads it outside the passes.
int CoopSeamPauseIsOwn() {
    return InPass() && g_menu.pauser ? 1 : 0;
}

// The save's play-time count is the world's (MainLoop_PlayTimeCountFlag; linked, counted once a stepped frame: step_time.hpp). The game's
// pause stops it at its first frame and restarts it at its end (PauseFrame, PauseEnd); an own pause runs on its pauser's copy
// alone while the world goes on, so its clock lines are skipped there and the count stays the world's on every copy: the
// count stops only with the pause that holds the world, and an end restarts only a count its pause stopped
// (DCO2-NEW-coop-s7-own-commands).
void CoopSeamPauseClock(void (*own)(), int stop) {
    const bool owns = g_menu.pauser.has_value();
    if (stop != 0) {
        if (!owns) {
            own();
            g_menu.clock_stopped = true;
        }
    } else if (g_menu.clock_stopped) {
        own();
        g_menu.clock_stopped = false;
    }
}

// The pause's event skip (PauseKeys: the game's SkipEventStart, its fade out and skip of the event, a world act). A player's own
// pause runs on its pauser's copy alone: there it is the player's ask (PlayerOwnRow.skip: its next input takes it to the step,
// which runs the game's own SkipEventStart in the player's pass on every copy at one tick, asks.cpp); the game's own pause (the
// plain game, every member held unlinked) runs it as it is.
void CoopSeamPauseSkip(void (*own)()) {
    if (!g_menu.pauser || !roster::In(*g_menu.pauser)) {
        own();
        return;
    }
    OwnRow(*g_menu.pauser).skip = true;
}

// The pause's frame (PauseFrame), its hold of the sound the step reads: the BGM and event sequences' state and the voice stream
// (whose end a script's wait and the robot read). A player's own pause holds none of it: the world goes on for the other players,
// so its sound does (linked, a stream's state is the frames' on every copy, state/step_time.hpp); the pause's own fade of the
// sound core and its message sound stay (output). The game's own pause (every member held) holds it as the game does.
void CoopSeamPauseSound(void (*own)()) {
    if (g_menu.pauser) {
        return;
    }
    own();
}

int CoopSeamPauseOwn(void (*frame)(mgCTextureManager *), void (*keys)(int &)) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (CurrentPlace() == Place::kNone) {
        return 0; // (no place yet: the game's pause starts only in a floor's or the town's loop, after its place began)
    }
    if (!view) {
        // No member seated on this copy. With no member in the place (no session: the plain game) the pause is the game's own.
        // With members in it, the pause is none of theirs, and the game's pause would hold the world's sound and play-time
        // count on this copy alone while they play on: it is no pause, ended by the game's own cancel
        // (DCO2-NEW-coop-s7-own-commands).
        if (!ResidentPlayer()) {
            return 0;
        }
        PauseCancel();
        return 1;
    }
    if (EveryMemberHeld(*view)) { // every member in a pause or a menu: the game's own pause holds the world (asked each frame)
        if (g_menu.pauser) {
            OwnRow(*g_menu.pauser).menu.paused = false;
            g_menu.pauser.reset();
        }
        return 0;
    }
    g_menu.pauser = view;
    g_menu.pause_frame = frame;
    g_menu.pause_keys = keys;
    OwnRow(*view).menu.paused = true;
    return 1;
}

namespace {

// CONST. The menu pointer at rest (no hand on the screen, nothing clicked, no wheel): what the world's step reads of it.
const MenuMouseSample kMenuMouseRest{};

} // namespace

// The copy's menu pointer (the mouse in the game's menus: menu_mouse.cpp) is this copy's, as its pad's real read is: its clicks,
// hover and wheel reach the game as pad presses (MenuMouseButtons, added to every GamePad__2.Down) and as the pointer's sample
// the menus' own mouse routines read (MenuMouseTake). The world's step runs on every copy alike, so it reads none of it: inside
// the step (the players' passes and the world's code between them) the take answers the pointer at rest and the presses none,
// while the take itself runs as the game has it (its capture, its release, the copy's own pointer kept). The copy's own readers
// get the pointer as the game gives it: a player's own part (its menu's open, keys, draw and close, the quick-loadout panel,
// menu.cpp BeginPart), the frame's own pad (the pause's check and the own pause, KeepStepPad to StepPadBack), and the plain game
// or a member alone in its place unlinked, whose pointer is the one player's as in single player (EveryMemberHeld: the game's
// own menu and pause hold the world there). DCO2-NEW-coop-s7-menu-mouse.
int CoopSeamMenuMouseOwn() {
    if (!Resident() || g_part.open || g_step_pad.held) {
        return 1;
    }
    const std::optional<PlayerNo> view = ViewPlayer();
    return view && EveryMemberHeld(*view) ? 1 : 0;
}

const MenuMouseSample *CoopSeamMenuMouseRest() {
    return &kMenuMouseRest;
}

namespace {

// LOCAL, lifetime: link. Whether this copy runs unpaced to catch its group up, and the clock as it was before (a headless test
// copy's is unbounded already).
struct Pace {
    bool behind = false;
    bool was_unbounded = false;
    bool free = false; // PaceFree
    int  drawn = 0; // of its frames since it fell behind, those rendered all the same
    long long moved_us = 0; // PaceMovedUs
};
Pace g_pace;

} // namespace

void coop::PaceBehind(bool behind) {
    PaceFree(false); // (else the wait given up would be taken for the clock as it was)
    if (behind == g_pace.behind) {
        return;
    }
    g_pace.behind = behind;
    if (behind) {
        g_pace.was_unbounded = ClockUnbounded();
        g_pace.drawn = 0;
        ClockSetUnbounded(true);
    } else {
        ClockSetUnbounded(g_pace.was_unbounded);
    }
}

void coop::PaceFree(bool free) {
    if (free == g_pace.free || (free && ClockUnbounded())) {
        return;
    }
    g_pace.free = free;
    ClockSetUnbounded(free);
}

bool coop::PacedBehind() {
    return g_pace.behind;
}

void coop::PaceFrame(bool rendered) {
    g_pace.drawn += g_pace.behind && rendered ? 1 : 0;
}

int coop::PaceDrawn() {
    return g_pace.drawn;
}

bool coop::PaceOnClock() {
    return !ClockUnbounded();
}

void coop::PaceMove(long long margin_ms) {
    if (ClockUnbounded()) {
        return;
    }
    const auto from = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(margin_ms));
    g_pace.moved_us += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - from).count();
    // (the count as the frame's start pumped it: the frame's end, its start's tick + its ticks, falls due a whole frame from now)
    ClockSetTickRate(ClockTickRate());
}

long long coop::PaceMovedUs() {
    return g_pace.moved_us;
}
