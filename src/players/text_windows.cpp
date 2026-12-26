// text_windows.cpp: the message windows the step reads, the same on every copy whatever its language (coop_seam.hpp: the message
// window seams; players.hpp HandShown, HearShown, TextWindowsNow; DCO2-NEW-coop-s7-pal-lang). Jep, 2026-12-13.
// DC1's answer, ported (DCO-946 part 3, src\coop\coop_mestext.cpp): two linked copies on PAL data may run in different languages
// (each player's own, picked at the PAL boot's select). A message window lays its text out by its language: how many pages, where
// each ends and when the reveal reaches the end differ, and the step reads them (an event script waits for a page's end or the
// whole text shown, a press turns the page or ends the talk: _CHECK_MES_COMPLETE, _CHECK_MES_WAIT, _CHECK_MES, _GET_MES_STATUS,
// _MES_NEXTPAGE; the town's book, the fishing catch's window). So two copies in different languages stepped the story apart.
// (The Georama menu's geostone panel reads its window's state too, StepDownLoadAnaunce: the Georama is not co-op's yet, its
// menu's own or shared undecided, plan.md 8; its stage takes the seam, as a window made in a copy's own part must not touch the
// shared table here.) Here a window the step makes gets a serial, the same on every copy (CoopSeamMesMade); the player it is said to
// (the player whose pass made it: the event's taker, the fisher; else who answers what is nobody's, SayerOf) has its copy say where its own window
// stands as it reaches a page's end and its end (a command, kShown, with the player's input: HandShown), and every copy's step
// reads that, on one tick (HearShown): the script turns its pages and closes the window as the game does in that player's
// language. Every copy shows, reveals and pages its own window in its own language: the sayer's turns with the script, every
// other copy's also by its own player's press.
// DC2 differs from DC1: no message file is padded (part 2: DC2 carries no raw memory, its anchor is the save document, which
// holds no language: a join keeps each copy's own); a state put in at a return ends what this copy said of its windows, as its apply does
// (ApplyAfter; ForgetTextWords): the group never heard it. The step's reads swap the step's view
// into the window around the game's own State() (CoopSeamMesStepView, CoopSeamMesOwnView), as a player's values are swapped in
// around the game's own routines; a copy may seat several players (any of its own players' press turns a window not its own).
// All of it on any linked copy, whatever its data's languages (DCO2-NEW-coop-s7-host-settings: each player's Message Speed is its
// own, DC1's DCO-212, so even two copies in one language reveal a window at their own players' speeds, and the step reads the
// sayer's word: the sayer's own speed paces its talk on every copy); a game alone runs as the game does (and the twin
// mes-window-own: the step reads each copy's own window, as before).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

constexpr int           kOwn = 8 + 4 * kMaxPlayers; // windows a place makes the step read (the event's four, the book's, the catch's; four of each own event)
constexpr int           kSaid = 2 * kOwn;         // windows a place keeps the words of (a serial's slot: serial % kSaid; DC1's kMade)
constexpr std::uint32_t kSerials = 1u << 24;      // a serial is 1 to kSerials - 1 (the session's kShownSerials)
constexpr int           kRevealing = 0, kPageEnd = 1, kReadToEnd = 2;

// A window the step reads: its serial, the player it is said to, and where that player's copy said it stands (TextWindows).
struct SaidWindow {
    std::uint32_t serial = 0;
    int           player = 0;
    int           state = kRevealing;
};

// SHARED, lifetime: floor. The windows the step reads, by serial: each given at its make, at the same point of the step on every
// copy (CoopSeamMesMade), with the player it is said to (its number; 0: nobody's, SayerOf names who says it) and where that
// player's copy said its own window stands (kRevealing, kPageEnd, kReadToEnd), as every copy's step heard it, on one tick
// (HearShown). A window said to a player no longer in the place is nobody's (SayerOf): the leave needs no line.
// Set to {} at each place's start (ResetTextWindows). Summed: the world part "text windows"; sum: carried.
struct TextWindows {
    std::uint32_t                 serial = 0; // the last given
    std::array<SaidWindow, kSaid> said{};
};
TextWindows g_text;

// A window object and the serial it holds (WindowIds). A player's own event has the event's windows in its slot, at the same address
// (event_slot.hpp): owner says whose these are (its player's number; 0: the place's).
struct HeldWindow {
    const ClsMes *mes = nullptr;
    std::uint32_t serial = 0;
    int           owner = 0;
};

// SHARED, lifetime: floor. Which window object holds which serial, and the window and message a make began with
// (CoopSeamMesMaking, to its CoopSeamMesMade): set at the same point of the step on every copy, the same windows (the game's
// own objects: the event's four, the book's, the catch's) in the same slots. Summed with the windows' words
// (TextPart): each slot's serial and the next slot; the objects' addresses are never summed. Set to {} at each place's start
// (ResetTextWindows), as the words. sum: carried (the state set puts the whole block, the addresses as the giver has them).
struct WindowIds {
    std::array<HeldWindow, kOwn> windows{};
    int                          next = 0; // the slot a window not yet held takes (the oldest)
    const ClsMes                *making = nullptr;
    int                          making_no = -1;
};
WindowIds g_ids;

// What this copy said last of a window (OwnSide).
struct OwnSaid {
    int what = -1;
    int player = 0; // the player it was said for: another who says the window now has said nothing of it yet
};

// LOCAL, lifetime: floor. This copy's own side: what this copy said last of each window (by its slot in g_ids: state | page
// << 2, -1 nothing yet; only the sayer's copy says), the window's own fields while the step's view is in
// (CoopSeamMesStepView to CoopSeamMesOwnView), and its own players' last press (its own windows' pages, OwnPressNew). Set to
// {} at each place's start, and as a state is put in (ForgetTextWords). Nothing of it reaches the step but as a player's kShown command (CoopSeamMesRevealed).
struct OwnSide {
    std::array<OwnSaid, kOwn> said{};
    ClsMes               *viewed = nullptr; // the window the step's view is in, and its own fields
    int                   own_page_wait = 0, own_scroll_wait = 0, own_reveal_num = 0, own_char_num = 0;
    float                 own_fade = 0.0f;
    std::uint32_t         press_tick = 0; // the world's tick count the press below is of
    bool                  press = false;  // a new press of confirm or cancel by one of this copy's own players
};
OwnSide g_own;

template <class... Args> void Say(const char *format, Args... args) {
    coop::LogLine(format, args...);
}

// The step reads the sayers' words: linked, on any data (the twin mes-window-own: each copy's own window).
bool Neutral() {
    return LockstepInputsOn() && !SwitchOn(TestSwitch::kMesWindowOwn);
}

SaidWindow *Find(std::uint32_t serial) {
    SaidWindow &w = g_text.said[serial % kSaid];
    return serial != 0 && w.serial == serial ? &w : nullptr;
}

// A window's text's mark, for the log and the rows (nothing of the step reads it): its laid-out characters' codes, FNV-1a.
std::uint32_t TextMark(const ClsMes &mes) {
    state::Sum text;
    for (int i = 0; i < mes.char_num && i < MES_WIN_TBL_MAX; ++i) {
        text.Bytes(&mes.tbl[i].code, sizeof mes.tbl[i].code);
    }
    return static_cast<std::uint32_t>(text.value());
}

// Whose windows the globals hold now.
int OwnerNow() {
    const std::optional<PlayerNo> player = EventScriptOf();
    return player ? player->number() : 0;
}

// The slot of g_ids holding the window, or -1.
int SlotOf(const ClsMes *mes) {
    const int owner = OwnerNow();
    for (int slot = 0; slot < kOwn; ++slot) {
        if (mes != nullptr && g_ids.windows[static_cast<std::size_t>(slot)].mes == mes && g_ids.windows[static_cast<std::size_t>(slot)].owner == owner) {
            return slot;
        }
    }
    return -1;
}

// The window's serial, or 0: made while the step read each copy's own (or before this place), or gone.
std::uint32_t SerialOf(const ClsMes *mes) {
    const int slot = SlotOf(mes);
    const std::uint32_t serial = slot >= 0 ? g_ids.windows[static_cast<std::size_t>(slot)].serial : 0;
    return Find(serial) != nullptr ? serial : 0;
}

// The player a window is said to as it is made: the player whose pass makes it (an event's loop runs in its taker's pass; the
// fishing sub game in the fisher's), else the place's event taker, its sub game's; 0: nobody's, and SayerOf names who says it, each time it is
// asked: kept as the resident of the make, a copy cut off waited for the words of one who was apart (DCO2-NEW-coop-s14-old-list-floor).
int SayerAtMake() {
    std::optional<PlayerNo> who = InPass() ? PassingPlayer() : std::nullopt;
    who = who ? who : EventTakerNow();
    who = who ? who : SubGameTakerNow();
    return who ? who->number() : 0;
}

// The player whose copy says the window: the one it is said to while it is in the place, else the one whose pad answers it, as whatever is
// nobody's (pads.hpp OutsidePlayer: the resident, who holds the globals, or one of this copy's group where that one is apart). The same on
// every copy of the group (SHARED rows).
std::optional<PlayerNo> SayerOf(const SaidWindow &w) {
    if (const std::optional<PlayerNo> player = PlayerNo::FromNumber(w.player); player && InPlace(*player)) {
        return player;
    }
    const std::optional<PlayerNo> outside = OutsidePlayer();
    return outside ? outside : ResidentPlayer(); // (nobody holds the globals yet: the resident)
}

const char *StateName(int state) {
    return state == kReadToEnd ? "read to its end" : state == kPageEnd ? "at a page's end" : "revealing";
}

// A new press of confirm or cancel (the event's buttons off Japanese: _CHECK_BUTTON's PAD_CROSS and PAD_CIRCLE) by one of this
// copy's own players at this tick, read once a tick (its tick row's pad: a copy's own players' input, used here for its own
// windows alone).
bool OwnPressNew() {
    const std::uint32_t tick = static_cast<std::uint32_t>(WorldSteps());
    if (tick != g_own.press_tick) {
        g_own.press_tick = tick;
        g_own.press = false;
        for (PlayerNo player : AllPlayers()) {
            const PlayerInput &pad = TickRow(player).pad;
            const int          down = pad.buttons & ~pad.previous;
            g_own.press = g_own.press || (OwnRow(player).PlaysNow() && pad.read && (down & (PAD_CROSS | PAD_CIRCLE)) != 0);
        }
    }
    return g_own.press;
}

// The step turns the window's page: what it reads goes back to revealing (its sayer's copy says where its own window stands
// next); the page turn itself is each copy's own window's, the game's call after this.
void StepPageTurn(const ClsMes *mes) {
    if (SaidWindow *w = Find(SerialOf(mes)); w != nullptr && w->state == kPageEnd) {
        w->state = kRevealing;
    }
}

void TextPart(state::Fields &fields) {
    fields.Field("serial", &g_text.serial, sizeof g_text.serial);
    for (const SaidWindow &w : g_text.said) {
        fields.Field("said", &w, sizeof w);
    }
    for (const HeldWindow &held : g_ids.windows) {
        fields.Field("held", &held.serial, sizeof held.serial);
        fields.Field("owner", &held.owner, sizeof held.owner);
    }
    fields.Field("next", &g_ids.next, sizeof g_ids.next);
}

} // namespace

void HandShown(PlayerShowns &from, PlayerShowns &to) {
    int taken = 0;
    for (; taken < from.count && to.count < PlayerShowns::kMost; ++taken) {
        to.list[static_cast<std::size_t>(to.count++)] = from.list[static_cast<std::size_t>(taken)];
    }
    for (int i = taken; i < from.count; ++i) { // (what found no room waits for the next tick's)
        from.list[static_cast<std::size_t>(i - taken)] = from.list[static_cast<std::size_t>(i)];
    }
    from.count -= taken;
}

void KeepShown(PlayerShowns &kept, const PlayerShowns &words) {
    for (int i = 0; i < words.count; ++i) {
        const PlayerShown &word = words.list[static_cast<std::size_t>(i)];
        PlayerShown       *same = nullptr;
        for (int k = 0; k < kept.count; ++k) {
            if (kept.list[static_cast<std::size_t>(k)].serial == word.serial) {
                same = &kept.list[static_cast<std::size_t>(k)];
            }
        }
        if (same != nullptr) { // (a window's last word: one step hears them at once, and none after its end, as HearShown reads them)
            if (same->state != kReadToEnd) {
                *same = word;
            }
        } else if (kept.count < PlayerShowns::kMost) {
            kept.list[static_cast<std::size_t>(kept.count++)] = word;
        } else {
            coop::LogLine("players: text window %u: a word with %d windows' words not heard yet: dropped\n",
                          static_cast<unsigned>(word.serial), kept.count);
        }
    }
}

void HearShown(PlayerNo player, const PlayerShowns &shown) {
    for (int i = 0; i < shown.count; ++i) {
        const PlayerShown &word = shown.list[static_cast<std::size_t>(i)];
        SaidWindow        *w = Find(word.serial);
        const auto         sayer = w != nullptr ? SayerOf(*w) : std::nullopt;
        if (w == nullptr || w->state == kReadToEnd || sayer != player) { // (gone, read to its end, or no longer its to say)
            continue;
        }
        w->state = word.state;
        if (word.state == kReadToEnd) {
            Say("players: text window %u read to its end on player %d's copy (page %d), the step reads it from tick %lld",
                static_cast<unsigned>(word.serial), player.number(), word.page, static_cast<long long>(WorldSteps()));
        }
    }
}

std::vector<TextWindowNow> TextWindowsNow() {
    std::vector<TextWindowNow> now;
    for (const HeldWindow &held : g_ids.windows) {
        const SaidWindow *w = held.mes != nullptr ? Find(held.serial) : nullptr;
        if (w == nullptr || held.owner != OwnerNow()) {
            continue;
        }
        auto      *mes = const_cast<ClsMes *>(held.mes);
        const auto sayer = SayerOf(*w);
        now.push_back(TextWindowNow{held.serial, sayer ? sayer->number() : 0, w->state, mes->State(), mes->page, mes->page_num, mes->char_num,
                                    TextMark(*mes)});
    }
    return now;
}

int TextLanguage() {
    return LanguageCode;
}

void TextWindowsToPlace(PlayerNo player) {
    const auto its = [&](const HeldWindow &held) { return held.mes != nullptr && held.owner == player.number(); };
    for (HeldWindow &held : g_ids.windows) {
        if (held.owner == 0 && std::ranges::any_of(g_ids.windows, [&](const HeldWindow &own) { return its(own) && own.mes == held.mes; })) {
            held = HeldWindow{}; // (the place's window the event's takes the place of)
        }
    }
    for (HeldWindow &held : g_ids.windows) {
        held.owner = its(held) ? 0 : held.owner;
    }
}

void ResetTextWindows() {
    g_text = TextWindows{};
    g_ids = WindowIds{};
    g_own = OwnSide{};
}

void WindowsHandedOn(PlayerNo from) {
    for (SaidWindow &w : g_text.said) {
        w.player = w.player == from.number() ? 0 : w.player;
    }
}

void ForgetTextWords() {
    g_own = OwnSide{};
    for (PlayerNo player : AllPlayers()) {
        OwnRow(player).shown = PlayerShowns{}; // (said in the last frame alone and not sent yet: of that world's windows, whose numbers may be others' here)
    }
}

void TextWindowsStart() {
    state::AddWorldPart("text windows", TextPart);
}

} // namespace coop

using namespace coop;

void CoopSeamMesMaking(ClsMes *mes) {
    g_ids.making = mes;
    g_ids.making_no = mes != nullptr ? mes->mes_no : -1;
}

void CoopSeamMesMade(ClsMes *mes) {
    if (mes == nullptr) {
        return;
    }
    // A make of the message the window holds is no new window: the game turned its page (MakeMesWin: pages that do not turn by
    // themselves), as the step's page turn does.
    const bool same = g_ids.making == mes && g_ids.making_no >= 0 && mes->mes_no == g_ids.making_no;
    g_ids.making = nullptr;
    int slot = SlotOf(mes);
    if (!Neutral()) {
        if (slot >= 0) {
            g_ids.windows[static_cast<std::size_t>(slot)] = HeldWindow{}; // (made while each copy reads its own: the step reads this one's own too)
        }
        return;
    }
    if (same && SerialOf(mes) != 0) {
        if (mes->GetPageAutoFlg() == 0) {
            StepPageTurn(mes);
        }
        return;
    }
    const std::uint32_t serial = g_text.serial = g_text.serial % (kSerials - 1) + 1;
    g_text.said[serial % kSaid] = SaidWindow{serial, SayerAtMake(), kRevealing};
    if (slot < 0) {
        slot = g_ids.next;
        g_ids.next = (g_ids.next + 1) % kOwn;
    }
    g_ids.windows[static_cast<std::size_t>(slot)] = HeldWindow{mes, serial, OwnerNow()};
    g_own.said[static_cast<std::size_t>(slot)] = OwnSaid{}; // (this copy's: said by the sayer's alone)
    const std::optional<PlayerNo> sayer = SayerOf(g_text.said[serial % kSaid]);
    Say("players: text window %u made (message %d, said to player %d, language %d, %d characters, %d pages, text %08x)",
        static_cast<unsigned>(serial), mes->mes_no, sayer ? sayer->number() : 0, LanguageCode, mes->char_num, mes->page_num,
        static_cast<unsigned>(TextMark(*mes)));
}

void CoopSeamMesStepView(ClsMes *mes) {
    const std::uint32_t serial = Neutral() ? SerialOf(mes) : 0;
    const bool          ends = TalkEnds(); // (nobody reads it: its last page is up, all of it shown, whatever its fade)
    if ((serial == 0 && !ends) || g_own.viewed != nullptr) {
        return;
    }
    const SaidWindow *w = ends ? nullptr : Find(serial);
    g_own.viewed = mes;
    g_own.own_fade = mes->fade;
    g_own.own_page_wait = mes->page_wait;
    g_own.own_scroll_wait = mes->scroll_wait;
    g_own.own_reveal_num = mes->reveal_num;
    g_own.own_char_num = mes->char_num;
    // The step's view: at a page's end, all of it shown, or revealing, as its sayer's copy said (its fade is the window's own:
    // the script opens and closes it alike on every copy).
    mes->page_wait = !ends && w->state == kPageEnd ? 1 : 0;
    mes->scroll_wait = 0;
    mes->char_num = 1;
    mes->reveal_num = ends || w->state == kReadToEnd ? 1 : 0;
    mes->fade = ends ? 1.0f : mes->fade;
}

void CoopSeamMesOwnView(ClsMes *mes) {
    if (mes == nullptr || g_own.viewed != mes) {
        return;
    }
    mes->page_wait = g_own.own_page_wait;
    mes->scroll_wait = g_own.own_scroll_wait;
    mes->reveal_num = g_own.own_reveal_num;
    mes->char_num = g_own.own_char_num;
    mes->fade = g_own.own_fade;
    g_own.viewed = nullptr;
}

void CoopSeamMesStepPageTurn(ClsMes *mes) {
    if (Neutral()) {
        StepPageTurn(mes);
    }
}

void CoopSeamMesRevealed(ClsMes *mes) {
    const std::uint32_t serial = Neutral() ? SerialOf(mes) : 0;
    if (serial == 0) {
        return;
    }
    OwnSaid                      &own = g_own.said[static_cast<std::size_t>(SlotOf(mes))];
    const SaidWindow             &w = *Find(serial);
    const std::optional<PlayerNo> sayer = SayerOf(w);
    const bool                    says = sayer && OwnRow(*sayer).PlaysNow();
    // A window not this copy's player's turns its pages by this copy's own players' press (its sayer's turns with the script).
    if (!says && mes->page_wait != 0 && mes->scroll_wait == 0 && OwnPressNew()) {
        mes->GoNextPage();
    }
    const int now = sayer ? sayer->number() : 0;
    if (own.player != now) { // (noted whoever's copy this is: a word on its way as the sayer changes is heard by nobody, HearShown)
        own = OwnSaid{-1, now};
    }
    if (!says || w.state == kReadToEnd) {
        return;
    }
    const int local = mes->State();
    const int state = local == CLSMES_SHOWN ? kReadToEnd : local == CLSMES_PAGE_WAIT ? kPageEnd : kRevealing;
    const int what = state | mes->page << 2;
    if (what == own.what || (own.what < 0 && state == kRevealing)) {
        return;
    }
    PlayerShowns &queue = OwnRow(*sayer).shown;
    if (queue.count >= PlayerShowns::kMost) {
        return; // (said at the next frame's step, once the tick took the queue)
    }
    queue.list[static_cast<std::size_t>(queue.count++)] = PlayerShown{serial, state, mes->page};
    own.what = what;
    Say("players: text window %u %s on this copy (language %d, page %d of %d): said for player %d", static_cast<unsigned>(serial),
        StateName(state), LanguageCode, mes->page + 1, mes->page_num, sayer->number());
}
