// acts_view.cpp: a player's own menu's view of its acts on this copy, until every copy's step has run them (view.hpp
// AskAct, BeginActsView; plan.md a11; design-principles A3, B1, B2; DCO2-NEW-coop-s7-own-menu-acts). Jep, 2026-12-11.
// A player's own menu runs on the copy that draws it alone (own_part.cpp), and its acts on the world go to every copy's step
// as commands (players acts.cpp RunActs): AskAct puts one in the player's own row. But the menu reads each act's result at
// once (its hand, its message, its next mode), so on its copy the routine also runs where the menu runs, on the menu's own
// view of the world: the overlay. A part of the player's own begins with the world's bytes kept (the save image but the copy's
// own options, and the floor's practice record, which the item use writes) and the bytes the menu changed since its acts left
// laid over them; it ends with what it left taken as the overlay and the world's bytes put back. So the menu sees its acts at
// once and the world takes them at their tick on every copy. The overlay is this copy's alone: never summed, never read by the
// step (it lives here, in view), and dropped when the player's acts run (PlayerUserData::acts_run, every copy's) reach the
// count its menu here made (PlayerOwnRow::acts_until). Where the world's result then differs from it (the world changed in
// those frames: the item used up, a hero fallen), the world's wins: said once a time, and the menu reads it at once (its hand).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/players/house_acts.hpp"
#include "coop/players/menu_writes.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/trade.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {

namespace {

// The overlay's region, as spans of the game's memory read as one run of bytes: the save image but its config (the copy's own
// options, each player's: B2), and the floor's practice record (DNG_BATTLE_AREA::practice_actions, the item use's mark)
// and its seals (floor_status: the scroll's, ActKind::kSeal); in a town the map's point a shop's page opens to its buyer (menushop.cpp ShopBuyMarks).
struct Span {
    unsigned char *at = nullptr;
    std::size_t    size = 0;
};
std::vector<Span> Region() {
    std::vector<Span> spans;
    if (CSaveData *save = GetSaveData()) {
        auto             *base = reinterpret_cast<unsigned char *>(save);
        auto             *config = reinterpret_cast<unsigned char *>(&save->config);
        const std::size_t before = static_cast<std::size_t>(config - base);
        spans.push_back(Span{base, before});
        spans.push_back(Span{config + sizeof save->config, sizeof(CSaveData) - before - sizeof save->config});
    }
    if (PortLoopNo == LOOP_DUNGEON && BattleAreaScene != nullptr) {
        spans.push_back(Span{reinterpret_cast<unsigned char *>(&BattleAreaScene->practice_actions), sizeof BattleAreaScene->practice_actions});
        spans.push_back(Span{reinterpret_cast<unsigned char *>(&BattleAreaScene->floor_status), sizeof BattleAreaScene->floor_status});
    }
    if (CMap *const map = PortLoopNo == LOOP_EDIT && GetMainScene() != nullptr ? GetMainScene()->GetMap(GetMainScene()->active_map) : nullptr; map != nullptr) {
        if (CFuncPoint *const point = map->func_point.Search("e277"); point != nullptr) {
            spans.push_back(Span{reinterpret_cast<unsigned char *>(&point->enable), sizeof point->enable});
        }
    }
    if (CEditHouse *const house = PortLoopNo == LOOP_EDIT && MenuArg.open_type == MENU_OPEN_REMOVAL ? house::HouseAt(MenuArg.param[0]) : nullptr; house != nullptr) {
        spans.push_back(Span{reinterpret_cast<unsigned char *>(&house->npc_no[0]), sizeof house->npc_no[0]}); // (its window's: house_acts.hpp)
    }
    return spans;
}

std::vector<unsigned char> Read(const std::vector<Span> &spans) {
    std::vector<unsigned char> bytes;
    for (const Span &span : spans) {
        bytes.insert(bytes.end(), span.at, span.at + span.size);
    }
    return bytes;
}

void Write(const std::vector<Span> &spans, const std::vector<unsigned char> &bytes) {
    std::size_t at = 0;
    for (const Span &span : spans) {
        if (at + span.size > bytes.size()) {
            return;
        }
        std::memcpy(span.at, bytes.data() + at, span.size);
        at += span.size;
    }
}

// LOCAL, lifetime: session (a player's acts may be on their way across a place's change). Each player's own menu's view of
// the world on this copy while its acts are on their way: the runs of bytes of the region its menu left changed (offsets into
// the region's run), and its menu's hand as the last part left it. Never summed, never read by the step.
struct ActsView {
    struct Run {
        std::size_t                at = 0;
        std::vector<unsigned char> bytes;
    };
    std::vector<Run>           runs;
    std::size_t                region = 0; // the region's size the runs are of (a place's change makes another)
    std::vector<unsigned char> hand;       // the menu's hand as its last part left it (empty: none taken)
    int                        world_won = 0; // the times the world's result differed from this view and stood
    unsigned                   hand_home = 0; // trade::Counts::hand_home as its menu last read it
};
// LOCAL, lifetime: session. Every player's (ActsView above).
struct ActsViews {
    ActsView rows[kMaxPlayers];
};
ActsViews g_views;

// LOCAL, lifetime: tick (a part begins and ends inside one frame). The part that runs now: its player, the world's bytes.
struct ViewPart {
    std::optional<PlayerNo>    player;
    std::vector<Span>          spans;
    std::vector<unsigned char> world;
    int                        press = -1; // where in its row's acts the part's press began (-1: none told)
    bool                       refused = false; // ... and no room was left for all of it: none of it goes
};
ViewPart g_view_part;

// LOCAL, lifetime: process. Each kind of line said once (a census line names a write no act carries; a refusal names a place).
struct Said {
    std::vector<std::string> keys;
};
Said g_said;

// LOCAL, lifetime: tick (the routine begins and ends inside one call). MenuDataSwap's runs open on this copy now.
struct MenuSwapRun {
    int depth = 0;
};
MenuSwapRun g_menu_swap;

bool SayOnce(const std::string &key) {
    if (std::find(g_said.keys.begin(), g_said.keys.end(), key) != g_said.keys.end()) {
        return false;
    }
    g_said.keys.push_back(key);
    return true;
}

// Whether acts its menu here made have not all run yet (the counts wrap: their difference is read as signed).
bool Pending(PlayerNo player) {
    return static_cast<std::int32_t>(OwnRow(player).acts_until - SessionRow(player).user.acts_run) > 0;
}

// Whether its menu shows more than the world has: those acts, or a way out's price not asked yet (own_writes.cpp).
bool ShowsAhead(PlayerNo player) {
    return Pending(player) || WayPriceHeld(player);
}

// Where in the region's run an offset lies, for a line: the save image's offset, or the practice record.
std::string NameOffset(const std::vector<Span> &spans, std::size_t offset) {
    std::size_t at = 0;
    for (std::size_t i = 0; i < spans.size(); ++i) {
        if (offset < at + spans[i].size) {
            char text[64];
            if (i < 2) {
                CSaveData *save = GetSaveData();
                const auto in_save = static_cast<std::size_t>(spans[i].at + (offset - at) - reinterpret_cast<unsigned char *>(save));
                const auto user = static_cast<std::size_t>(reinterpret_cast<unsigned char *>(&save->user_data) - reinterpret_cast<unsigned char *>(save));
                if (in_save >= user && in_save < user + sizeof save->user_data) {
                    std::snprintf(text, sizeof text, "save user_data+0x%zx", in_save - user);
                } else {
                    std::snprintf(text, sizeof text, "save+0x%zx", in_save);
                }
            } else {
                std::snprintf(text, sizeof text, "%s", PortLoopNo == LOOP_EDIT ? "the shop's point or the house" : i == 2 ? "practice_actions" : "floor_status");
            }
            return text;
        }
        at += spans[i].size;
    }
    return "?";
}

// What a menu writes in the save that no act names, on purpose: put back as its part ends, and nobody loses anything by it. Any other such write is a
// player's work undone, and says so (EndActsView; test_menu_writes.py reads it).
bool PutBackIsRight(const std::vector<Span> &spans, std::size_t offset) {
    CSaveData *const save = GetSaveData();
    std::size_t      first = 0;
    for (const Span &span : spans) {
        if (offset < first + span.size) {
            const unsigned char *const at = span.at + (offset - first);
            // The menus' own memory (which page and place each was left at): one record in the save, each player's menu its own.
            const auto *const menus = reinterpret_cast<const unsigned char *>(&save->menu_system_data);
            if (at >= menus && at < menus + sizeof save->menu_system_data) {
                return true;
            }
            return writes::IsOwnMark(at); // (shown as the player's own over the world's set: players own_marks.hpp)
        }
        first += span.size;
    }
    return false;
}

// Whether the offset is a mark each player has its own of: the player's menu shows its own, never the world's byte.
bool OwnMarkAt(const std::vector<Span> &spans, std::size_t offset) {
    for (const Span &span : spans) {
        if (offset < span.size) {
            return writes::IsOwnMark(span.at + offset);
        }
        offset -= span.size;
    }
    return false;
}

CGameDataUsed *MenuHand() {
    return MenuCommonInfo != nullptr ? &MenuCommonInfo->have_item : nullptr;
}

// Every act the player's menu here made has run on this copy's step: the view is dropped. Where it differs from the world's
// result (the world changed in those frames), the world's wins: said, and the menu reads the world's hand at once.
void ViewCaughtUp(PlayerNo player, const std::vector<Span> &spans, const std::vector<unsigned char> &world) {
    ActsView &view = g_views.rows[player.row()];
    if (const unsigned home = trade::CountsOf(player).hand_home; std::exchange(view.hand_home, home) != home && view.hand.empty() && OwnRow(player).menu.open) {
        if (CGameDataUsed *hand = MenuHand()) { // (a yes to its ask put what it held in its bag, no act of its own: sync-world words.cpp)
            std::memcpy(static_cast<void *>(hand), SessionRow(player).user.hand.data(), sizeof *hand);
        }
    }
    if (view.runs.empty() && view.hand.empty()) {
        return;
    }
    std::optional<std::size_t> differs;
    if (world.size() == view.region) {
        for (const ActsView::Run &run : view.runs) {
            for (std::size_t i = 0; i < run.bytes.size() && !differs; ++i) {
                if (world[run.at + i] != run.bytes[i] && !OwnMarkAt(spans, run.at + i)) {
                    differs = run.at + i;
                }
            }
            if (differs) {
                break;
            }
        }
    }
    const PlayerUserData &record = SessionRow(player).user;
    const bool hand_differs = !view.hand.empty() && std::memcmp(view.hand.data(), record.hand.data(), record.hand.size()) != 0;
    if (differs || hand_differs) {
        coop::LogLine("own acts: player %d: the world's result differs from its menu's view (%s): the world's stands\n", player.number(),
                      differs ? NameOffset(spans, *differs).c_str() : "its hand");
        ++view.world_won;
    }
    if (hand_differs && OwnRow(player).menu.open) {
        if (CGameDataUsed *hand = MenuHand()) { // (its own was not the result: the menu reads the world's from this frame)
            std::memcpy(static_cast<void *>(hand), record.hand.data(), sizeof *hand);
        }
    }
    view.runs.clear();
    view.hand.clear();
}

} // namespace

int ActsWorldWon(PlayerNo player) {
    return g_views.rows[player.row()].world_won;
}

bool ActsPending(PlayerNo player) {
    return Pending(player);
}

// LOCAL, lifetime: process. A row's own bound on a press's acts (ActRoomForTest); the row's own room in a player's copy.
struct ActRoom {
    int most = PlayerActs::kMost;
};
static ActRoom g_act_room;

void ActRoomForTest(int most) {
    g_act_room.most = std::clamp(most, 0, PlayerActs::kMost);
}

bool AskAct(PlayerNo player, const PlayerAct &act) {
    PlayerOwnRow &own = OwnRow(player);
    const bool    in_part = g_view_part.player == player;
    if (in_part && g_view_part.refused) {
        return false;
    }
    if (own.acts.count >= g_act_room.most) {
        if (SayOnce("full")) {
            coop::LogLine("own acts: player %d: more than %d acts before its next input: %s\n", player.number(), g_act_room.most,
                          in_part ? "none of the press goes" : "the rest stay its menu's view");
        }
        if (in_part) { // (what the press told so far too: all of it goes, or none)
            const int told = g_view_part.press >= 0 ? own.acts.count - g_view_part.press : 0;
            own.acts.count -= told;
            own.acts_until -= static_cast<std::uint32_t>(told);
            g_view_part.refused = true;
        }
        return false;
    }
    PlayerAct &told = own.acts.list[static_cast<std::size_t>(own.acts.count)];
    told = act;
    PutWayPrice(player, told);
    told.seen = ActSeen{!in_part || g_view_part.press < 0, 0, 0};
    if (in_part) {
        g_view_part.press = g_view_part.press < 0 ? own.acts.count : g_view_part.press;
        CUserDataManager *const user = GetUserDataMan();
        if (const ActPlace *const from = ActTakesFrom(told); from != nullptr && user != nullptr && from->no >= 0 && from->no < PlayerUserData::kPlaces) {
            CGameDataUsed &there = user->used_data[from->no]; // (as the menu shows it: its view is in)
            told.seen.item = std::max<int>(there.item_no, 0);
            told.seen.count = there.item_no > 0 ? std::clamp(there.GetNum(), 0, 255) : 0;
        }
    }
    ++own.acts.count;
    CountAct(player);
    return true;
}

void CountAct(PlayerNo player) {
    PlayerOwnRow &own = OwnRow(player);
    if (!Pending(player)) {
        own.acts_until = SessionRow(player).user.acts_run;
    }
    ++own.acts_until;
}

void SayUnnamedAct(PlayerNo player, const char *what) {
    if (SayOnce(std::string("unnamed ") + what)) {
        coop::LogLine("own acts: player %d: its menu's %s names a place no act names: its menu's view alone\n", player.number(), what);
    }
}

void BeginActsView(PlayerNo player) {
    ActsView &view = g_views.rows[player.row()];
    BindAlbum(); // (the world's own, before it is read: no part's end takes them away)
    g_view_part = ViewPart{player, Region(), {}};
    g_view_part.world = Read(g_view_part.spans);
    if (!roster::In(player)) { // (out: no act of its reaches a step; what it asked is gone with it)
        OwnRow(player).acts_until = SessionRow(player).user.acts_run;
        view = ActsView{};
    }
    if (!ShowsAhead(player)) {
        ViewCaughtUp(player, g_view_part.spans, g_view_part.world);
        return;
    }
    if (view.region != g_view_part.world.size()) {
        view.runs.clear();
        return;
    }
    std::vector<unsigned char> laid = g_view_part.world;
    for (const ActsView::Run &run : view.runs) {
        std::memcpy(laid.data() + run.at, run.bytes.data(), run.bytes.size());
    }
    Write(g_view_part.spans, laid);
}

void EndActsView() {
    if (!g_view_part.player) {
        return;
    }
    const PlayerNo                    player = *g_view_part.player;
    ActsView                         &view = g_views.rows[player.row()];
    const std::vector<unsigned char>  now = Read(g_view_part.spans);
    const std::vector<unsigned char> &world = g_view_part.world;
    std::vector<ActsView::Run>        runs;
    for (std::size_t i = 0; i < now.size() && now.size() == world.size(); ++i) {
        if (now[i] == world[i]) {
            continue;
        }
        if (!runs.empty() && runs.back().at + runs.back().bytes.size() == i) {
            runs.back().bytes.push_back(now[i]);
        } else {
            runs.push_back(ActsView::Run{i, {now[i]}});
        }
    }
    if (g_view_part.refused) { // (none of its press goes: the menu shows what it showed before it, its hand too)
        const PlayerUserData &record = SessionRow(player).user;
        if (CGameDataUsed *hand = MenuHand()) {
            const bool before = ShowsAhead(player) && view.hand.size() == sizeof *hand;
            std::memcpy(static_cast<void *>(hand), before ? view.hand.data() : record.hand.data(), sizeof *hand);
        }
    } else if (ShowsAhead(player)) {
        view.runs = std::move(runs);
        view.region = now.size();
        if (const CGameDataUsed *hand = MenuHand()) {
            const auto *bytes = reinterpret_cast<const unsigned char *>(hand);
            view.hand.assign(bytes, bytes + sizeof *hand);
        }
    } else {
        // A write of the part no act carries (the census's: DCO2-NEW-coop-s7-own-menu-acts): its menu's view alone.
        for (const ActsView::Run &run : runs) {
            std::size_t at = run.at;
            while (at < run.at + run.bytes.size() && PutBackIsRight(g_view_part.spans, at)) {
                ++at;
            }
            if (at < run.at + run.bytes.size()) {
                if (SayOnce("write " + NameOffset(g_view_part.spans, at))) {
                    coop::LogLine("own acts: player %d: its own part wrote the world outside an act (%s, %zu runs): its menu's view alone\n",
                                  player.number(), NameOffset(g_view_part.spans, at).c_str(), runs.size());
                }
                break;
            }
        }
    }
    Write(g_view_part.spans, world);
    g_view_part = ViewPart{};
}

void MenuSwapBegin() {
    ++g_menu_swap.depth;
}

void MenuSwapEnd() {
    if (g_menu_swap.depth > 0) {
        --g_menu_swap.depth;
    }
}

bool InMenuSwap() {
    return g_menu_swap.depth > 0;
}

// The record registry's line for g_menu_swap (start.cpp): a run begins and ends inside one call, so none is open at a tick's
// start or a leave.
void ResetMenuSwap(PlayerNo) {
    g_menu_swap = MenuSwapRun{};
}

// The record registry's line for g_views (start.cpp): the player's view of its acts goes with it.
void ResetActsView(PlayerNo player) {
    g_views.rows[player.row()] = ActsView{};
}

// ... and as another copy's state is put in: the acts its menu here made in the world it left ran there alone, so the count they were to
// reach is never reached here, and its menus would show that world for good. (Its menu is shut: link link_state.ipp EndOwnMenuHere.)
void ActsViewPut(PlayerNo player) {
    ResetActsView(player);
    OwnRow(player).acts_until = SessionRow(player).user.acts_run;
}

// The record registry's line for g_view_part (start.cpp): a part begins and ends in one frame, so none runs at a tick's start
// or a leave.
void ResetViewPart(PlayerNo player) {
    if (g_view_part.player == player) {
        g_view_part = ViewPart{};
    }
}

} // namespace coop
