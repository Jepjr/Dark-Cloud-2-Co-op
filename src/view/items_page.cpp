// items_page.cpp: a player's bag for each page of the game's Items page, and what goes between two bags (s10-items-pages; decision 166; mockup
// debug\notes\mockups\send-items, A). Jep, 2026-12-21. DC1's answer: coop_inventory.cpp (DCO-183, 184: Send, its words, its refusals).
// The game's page turns from hero to hero with L1 and R1 (menusys.cpp LRCheck) over one bag, the menu's player's. In a session a hero another
// player plays is that player's page: its board is that player's bag as it is now, read anew each frame into this copy's own board, which
// the page's pointers (MenuUserParam.used_data, MenuDrawItemInfo) name while the page is up. Nothing on it is written: every press there is
// taken here first (CoopSeamItemPagePush) and becomes an act (players items_between.hpp), run by every copy; so the game's own item
// commands never see another player's bag. The way out of the page, and the held item's way back, stay the game's.
// A profile the save knows that nobody in the session plays has a page too (s10-items-away; decision 167; mockup A2-get): its weapons, taken at
// once by an act, nobody asked. If its player comes while the page is up, the page is that player's from then on.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/items_between.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

using Clock = std::chrono::steady_clock;

// CONST. The question's pointer; how long an act of this copy's own is waited for before it is asked again, and an answer that could not
// be run yet before its question is up again (in 60ths, as mgFrameRate counts); an icon's colour, and one that never goes.
constexpr int           kYes = 0, kNo = 1;
constexpr int           kAskAgain = 90;
constexpr unsigned char kPlain = 0x80, kDim = 0x38;

// LOCAL, lifetime: session. Each seated player's side of what goes between it and the others on this copy: the ask and the give it waits
// the end of, the line its help window says of the last one, the landing last told, and the question it is asked.
struct Between {
    struct Waiting {
        std::uint32_t           id = 0;
        std::optional<PlayerNo> with;
        std::uint32_t           away = 0; // of a profile that is away (bags.hpp AwayBag), whose name was this
        std::string             name;
        std::string             item; // its name, in the game's quotation marks
        between::End            end = between::End::kNone;
    };
    Waiting                 ask, give, take;
    std::string             line; // (it goes as the pointer moves)
    std::optional<PlayerNo> line_with;
    std::uint32_t           line_away = 0;
    int                     line_at = -1; // where the pointer was as it was first shown (-1: not shown yet)
    bool                    known = false;
    std::uint32_t           landed = 0;
    std::uint32_t           asked = 0; // the landing or the way back this copy last asked, and how long ago
    int                     asked_age = 0;
    std::uint32_t           question = 0, answered = 0; // the ask that is up, the one answered here
    int                     answered_age = 0;
    int                     age = 0;
    int                     choice = kNo;
    std::string             text;
};
Between g_items[kMaxPlayers];

// LOCAL, lifetime: session. The Items page on this copy: whose bag it shows, a player's or an away profile's (neither: the menu's player's
// own, the game's), that bag.
struct Page {
    std::optional<PlayerNo> of;
    std::uint32_t           away = 0;
    std::string             away_name;
    bool                    own_in = false; // the page's pointers name the menu's player's own bag for the rest of this press
    bool                    dimmed = false;
    CGameDataUsed           board[PlayerUserData::kPlaces];
    std::array<bool, PlayerUserData::kPlaces> may{};
    std::string             told; // the help window's words last said to the log

    bool Shows() const { return of.has_value() || away != 0; }
    void Own() {
        of.reset();
        away = 0;
    }
};
Page g_item_page;
// LOCAL, lifetime: process. The ids this copy makes: each once (its clock's start, then one more each time).
std::uint32_t g_item_ids = 0;
// LOCAL, lifetime: process. What the last frame drew (the rows' numbers).
ItemsShown g_items_shown;

std::uint32_t NewId(PlayerNo player) {
    if (g_item_ids == 0) {
        g_item_ids = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() / 50);
    }
    return (++g_item_ids * static_cast<std::uint32_t>(kMaxPlayers) + static_cast<std::uint32_t>(player.row())) % between::kIdMost + 1;
}

std::string Quoted(const CGameDataUsed &item) {
    CGameDataUsed copy = item;
    const char   *name = copy.GetName(ITEM_NAME_TYPE_QUOTED);
    return name != nullptr ? name : "";
}
std::string Counted(int count, const std::string &name) { // (more than one: the number before the name)
    return count > 1 ? std::to_string(count) + " " + name : name;
}

// The words with each line that is wider than the window broken at a space, as the game's own texts break theirs.
std::string Fitted(std::string words) {
    for (std::size_t from = 0; from < words.size();) {
        const std::size_t end = std::min(words.find('\n', from), words.size());
        std::size_t       cut = end;
        while (ui::MenuHelpWidth(words.substr(from, cut - from).c_str()) > ui::kMenuHelpRoom) {
            const std::size_t space = words.rfind(' ', cut - 1);
            if (space == std::string::npos || space <= from) {
                break;
            }
            cut = space;
        }
        if (cut < end) {
            words[cut] = '\n';
        }
        from = cut + 1;
    }
    return words;
}

// ---- the page's bag

void PointTo(CGameDataUsed *board) {
    MenuUserParam.used_data = board;
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        MenuDrawItemInfo[i] = &board[i];
    }
}
CGameDataUsed *OwnBoard() {
    return GetUserDataMan()->used_data;
}
void MayGoRun(void *arg) {
    auto &may = *static_cast<std::array<bool, PlayerUserData::kPlaces> *>(arg);
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        may[static_cast<std::size_t>(i)] = between::MayGo(&OwnBoard()[i]);
    }
}
void MayTakeRun(void *arg) {
    auto &may = *static_cast<std::array<bool, PlayerUserData::kPlaces> *>(arg);
    for (int i = 0; i < PlayerUserData::kPlaces; ++i) {
        may[static_cast<std::size_t>(i)] = between::MayTake(&OwnBoard()[i]);
    }
}
std::optional<AwayBag> AwayOf(std::uint32_t key) {
    for (const AwayBag &bag : AwayBags()) {
        if (bag.key == key) {
            return bag;
        }
    }
    return std::nullopt;
}
void ReadBoard() {
    if (g_item_page.away != 0) {
        if (const std::optional<AwayBag> away = AwayOf(g_item_page.away)) {
            std::memcpy(static_cast<void *>(g_item_page.board), away->board, sizeof g_item_page.board);
        }
        g_item_page.may.fill(false);
        WithAwayBagInGame(g_item_page.away, MayTakeRun, &g_item_page.may);
        return;
    }
    const std::optional<LiveBag> bag = LiveBagOf(*g_item_page.of);
    if (bag) {
        std::memcpy(static_cast<void *>(g_item_page.board), bag->board, sizeof g_item_page.board);
    }
    g_item_page.may.fill(false);
    WithBagInGame(*g_item_page.of, MayGoRun, &g_item_page.may);
}

// What never goes is drawn dim: the bag's places by its own rule, what the hero wears or has ready always. The way back lights them again.
void Colour(MENUFORMPARTS_TYPE *part, unsigned char bright) {
    if (part != nullptr) {
        std::fill(part->rgba, part->rgba + 3, bright);
    }
}
void Dims(MENUFORMPARTS_TYPE *icons, bool dims) {
    if (!dims && !g_item_page.dimmed) {
        return;
    }
    g_item_page.dimmed = dims;
    for (int i = 0; icons != nullptr && i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
        Colour(&icons[i], dims && !g_item_page.may[static_cast<std::size_t>(i)] ? kDim : kPlain);
        if (dims) { // (the marks of use are the menu's player's own needs, not this bag's)
            icons[i].item_flag = CheckBuildUp(&g_item_page.board[i], nullptr, nullptr, nullptr) != 0 ? MENU_ITEM_ICON_BUILD_UP : 0;
        }
    }
    const int chr = class_menu_item_info.sub_view;
    for (int i = 0; i < 2; ++i) {
        for (MENUFORMPARTS_TYPE *part : class_menu_item_info.item_parts[i]) {
            Colour(part, dims && i == chr ? kDim : kPlain);
        }
        for (const int icon : {8, 14}) { // (the two weapons' icons, the fifth of each one's six parts from 4: MenuItemCharaActWepInfoDraw)
            if (dims && i == chr) {
                Colour(class_menu_item_info.wep_parts[i][icon], kDim); // (the game lights them itself each frame)
            }
        }
    }
}

// The page is the menu's player's own again.
void Close(MENUFORMPARTS_TYPE *icons) {
    if (!g_item_page.Shows()) {
        return;
    }
    LogLine("view: items page: own again\n");
    g_item_page.Own();
    g_item_page.own_in = false;
    if (MenuUserParam.used_data == g_item_page.board) {
        PointTo(OwnBoard());
    }
    Dims(icons, false);
}

// A menu opened anew starts on the game's own page (CMENU_USERPARAM::AttachInfo).
void Settle() {
    if (g_item_page.Shows() && !g_item_page.own_in && MenuUserParam.used_data != g_item_page.board) {
        g_item_page.Own();
        g_item_page.dimmed = false;
    }
}

// ---- the list of pages

struct ItemPage {
    int                     view = 0, chara = 0, arg = 0; // the game's three numbers of a page (LRCheck)
    std::optional<PlayerNo> of;                          // whose bag, when not the menu's player's
    std::uint32_t           away = 0;                    // the profile's that is away
    std::string             name;                        // and its name
};
int ViewOf(Character character) { // (a badge's: Monica's page, as its body is hers in the plain game)
    return character.OwnBody().GamesPerson() == HeroId(HeroId::Kind::Max) ? MENU_ITEM_VIEW_MAX : MENU_ITEM_VIEW_MONICA;
}
int CharaOf(int view) {
    return view == MENU_ITEM_VIEW_MAX ? USER_CHARA_MAX : USER_CHARA_MONICA;
}
// The menu's player; every other player of the session, in player order; every profile that is away, with the hero it played last (not known:
// Max); then what the game's list still has: the Ridepod or the monster form, a hero nobody plays.
std::vector<ItemPage> Pages(PlayerNo owner, const std::vector<ItemPage> &game) {
    std::vector<ItemPage> pages;
    const auto            take = [&](int view) {
        for (const ItemPage &page : game) {
            if (page.view == view) {
                pages.push_back(page);
            }
        }
    };
    const std::optional<Character> hero = roster::CharacterOf(owner);
    std::vector<int>            played;
    if (hero) {
        take(ViewOf(*hero));
        played.push_back(ViewOf(*hero));
    }
    for (PlayerNo player : AllPlayers()) {
        const std::optional<Character> theirs = roster::CharacterOf(player);
        if (player == owner || !roster::In(player) || !theirs) {
            continue;
        }
        const int view = ViewOf(*theirs);
        pages.push_back(ItemPage{view, CharaOf(view), ITEM_MENU_PANEL_CHARA, player, 0, {}});
        played.push_back(view);
    }
    for (const AwayBag &bag : AwayBags()) {
        const int view = ViewOf(bag.hero.value_or(Character::Max()));
        pages.push_back(ItemPage{view, CharaOf(view), ITEM_MENU_PANEL_CHARA, std::nullopt, bag.key, bag.name});
    }
    for (const ItemPage &page : game) {
        if (std::find(played.begin(), played.end(), page.view) == played.end()) {
            pages.push_back(page);
        }
    }
    return pages;
}
bool HasCompany(PlayerNo owner) { // another player, or a bag that is away
    for (const PlayerNo player : AllPlayers()) {
        if (player != owner && roster::In(player)) {
            return true;
        }
    }
    return !AwayBags().empty();
}

// LOCAL, lifetime: tick. The page the turn that runs now goes to (LRCheck begins and ends in one call).
struct Turn {
    std::optional<ItemPage> to;
};
Turn g_item_turn;

void TurnTo(const ItemPage &page) {
    g_item_page.of = page.of;
    g_item_page.away = page.away;
    g_item_page.away_name = page.name;
    if (page.away != 0) {
        LogLine("view: items page player=%d shows away=%08x %s chara=%d\n", MenuOwner() ? MenuOwner()->number() : 0, page.away, page.name.c_str(), page.chara);
        ReadBoard();
        PointTo(g_item_page.board);
    } else if (page.of) {
        LogLine("view: items page player=%d shows=%d\n", MenuOwner() ? MenuOwner()->number() : 0, page.of->number());
        ReadBoard();
        PointTo(g_item_page.board);
    } else {
        LogLine("view: items page: own again\n");
        PointTo(OwnBoard());
    }
}

// ---- the menu's player's words

int PointerAt() { // where the pointer is: the panel and the place in it
    return class_menu_item_info.key_arg_no * 1000 + MenuCommonInfo->cursor;
}

bool OnBag() {
    return class_menu_item_info.key_arg_no == ITEM_MENU_PANEL_BAG;
}
bool PutsHere() { // where a held item is put down for the page's player: its bag, or its hero
    return OnBag() || class_menu_item_info.key_arg_no == ITEM_MENU_PANEL_CHARA;
}
int Pointed() { // the bag's place pointed at, or -1
    const int place = OnBag() ? MenuCommonInfo->cursor : -1;
    return place >= 0 && place < GetNowBagMax(ITEM_BOARD_ALL) && g_item_page.board[place].item_no > 0 ? place : -1;
}

int AskedOf(CGameDataUsed &item, bool pile) { // how many an ask is for: one, or the whole pile (an act's word holds 255)
    return pile ? std::min(item.GetNum(), 255) : 1;
}

// Whether the held item is a Resurrection Powder and the page's player lies down where a friend's reaches it (players downs.hpp): put down there, it is
// used on that player, whatever the pointer is on (a fallen player can use none it is given).
bool UsesOn(const CGameDataUsed &hand) {
    return hand.item_no == ITEM_ID_RESURRECTION_POWDER && g_item_page.of && RevivedFromAnywhere(*g_item_page.of) && PutsHere();
}

// The help window's words on this page (nothing: the game's own stand). The game's texts write the button that decides (O) and the one that
// takes back (X), as on the Japanese disc, and its font draws them as Cross and Circle on ours (font.cpp DrawGaiji_sub); (#) is Square.
std::string Words(PlayerNo owner) {
    Between &mine = g_items[owner.row()];
    if (!mine.line.empty() && mine.line_with == g_item_page.of && mine.line_away == g_item_page.away) {
        if (mine.line_at < 0) {
            mine.line_at = PointerAt();
        }
        if (mine.line_at == PointerAt()) {
            return mine.line;
        }
        mine.line.clear();
    }
    const bool        away = g_item_page.away != 0;
    const std::string name = away ? g_item_page.away_name : ShownName(*g_item_page.of);
    if (const std::optional<between::Ask> ask = between::AskOf(owner); ask && ask->of == g_item_page.of) {
        return mine.ask.item + "\nWaiting for " + name + "\n(X) Take it back";
    }
    CGameDataUsed &hand = MenuCommonInfo->have_item;
    if (hand.item_no > 0) {
        if (UsesOn(hand)) {
            return Quoted(hand) + "\n(O) Use it on " + name + "\n(X) Keep it";
        }
        return Quoted(hand) + (!between::MayGo(&hand) ? "" : PutsHere() && !away ? "\n(O) Give it to " + name + "\n(X) Keep it" : "\n(X) Keep it");
    }
    const int place = Pointed();
    if (place >= 0) {
        CGameDataUsed    &there = g_item_page.board[place];
        const std::string item = Quoted(there);
        if (!g_item_page.may[static_cast<std::size_t>(place)]) {
            return item;
        }
        if (away) {
            return item + "\n(O) Take it\n" + name + " is away: it comes at once.";
        }
        const int all = AskedOf(there, true);
        return item + "\n(O) Ask " + name + " for it" + (all > 1 ? "\n(#) Ask for all " + std::to_string(all) : "");
    }
    if (const CGameDataUsed *worn = OnBag() ? nullptr : class_menu_item_info.SearchNowPosItemExist(); worn != nullptr && worn->item_no > 0) {
        return Quoted(*worn);
    }
    return "";
}

// One powder of the hand's goes to the fallen player; what is left of the pile stays in the hand.
void Revive(PlayerNo owner, PlayerNo fallen, std::uint32_t id) {
    CGameDataUsed &hand = MenuCommonInfo->have_item;
    if (!between::MayGo(&hand) || !AskAct(owner, between::ReviveAct(fallen, id))) {
        ui::Sound(ui::Se::Refused);
        return;
    }
    g_items[owner.row()].give = Between::Waiting{id, fallen, 0, {}, Quoted(hand), between::End::kNone};
    LogLine("view: items revive player=%d of=%d\n", owner.number(), fallen.number());
    const bool more = hand.GetNum() > 1; // (the menu's own view of the act, as Give's)
    if (more) {
        hand.AddNum(-1, 1);
    } else {
        hand.Init();
    }
    MenuCommonInfo->SetHaveItemInfo(more ? 1 : 0, 1);
    ui::Sound(ui::Se::Decide);
}

void Give(PlayerNo owner) {
    CGameDataUsed &hand = MenuCommonInfo->have_item;
    Between       &mine = g_items[owner.row()];
    const PlayerNo to = *g_item_page.of;
    const std::uint32_t id = NewId(owner);
    if (UsesOn(hand)) {
        Revive(owner, to, id);
        return;
    }
    if (!PutsHere() || !between::MayGo(&hand) || !AskAct(owner, between::GiveAct(to, OnBag() ? MenuCommonInfo->cursor : 0, 0, id))) {
        ui::Sound(ui::Se::Refused);
        return;
    }
    mine.give = Between::Waiting{id, to, 0, {}, Quoted(hand), between::End::kNone};
    LogLine("view: items give player=%d to=%d item=%d count=%d\n", owner.number(), to.number(), hand.item_no, hand.GetNum());
    hand.Init(); // (the menu's own view of the act until every copy has run it: acts_view.cpp; the place it came from stays known)
    MenuCommonInfo->SetHaveItemInfo(0, 1);
    ui::Sound(ui::Se::PutDown);
}

void AskFor(PlayerNo owner, bool pile) {
    Between       &mine = g_items[owner.row()];
    const PlayerNo of = *g_item_page.of;
    const int      place = Pointed();
    if (place < 0 || !g_item_page.may[static_cast<std::size_t>(place)] || between::AskOf(owner)) {
        ui::Sound(ui::Se::Refused);
        return;
    }
    CGameDataUsed      &item = g_item_page.board[place];
    const int           count = AskedOf(item, pile);
    const std::uint32_t id = NewId(owner);
    if (!AskAct(owner, between::AskAct(of, place, item, count, id))) {
        ui::Sound(ui::Se::Refused);
        return;
    }
    mine.ask = Between::Waiting{id, of, 0, {}, Quoted(item), between::End::kNone};
    LogLine("view: items ask player=%d of=%d item=%d count=%d\n", owner.number(), of.number(), item.item_no, count);
    ui::Sound(ui::Se::Decide);
}

void TakeFrom(PlayerNo owner) { // (the weapon comes with the tick that runs the act, or the few after it that carry it from another group)
    Between  &mine = g_items[owner.row()];
    const int place = Pointed();
    if (place < 0 || !g_item_page.may[static_cast<std::size_t>(place)] || between::Takes(owner)) {
        ui::Sound(ui::Se::Refused);
        return;
    }
    CGameDataUsed      &item = g_item_page.board[place];
    const std::uint32_t id = NewId(owner);
    if (!AskAct(owner, between::TakeAct(g_item_page.away, place, item, id))) {
        ui::Sound(ui::Se::Refused);
        return;
    }
    mine.take = Between::Waiting{id, std::nullopt, g_item_page.away, g_item_page.away_name, Quoted(item), between::End::kNone};
    LogLine("view: items take player=%d away=%08x item=%d\n", owner.number(), g_item_page.away, item.item_no);
    ui::Sound(ui::Se::Decide);
}

// ---- the ends of what a player here gave or asked, and what is on its way to it

void SayLine(PlayerNo player, const Between::Waiting &of, const std::string &line, const char *why) {
    Between &mine = g_items[player.row()];
    LogLine("view: items line player=%d with=%d why=%s: %s\n", player.number(), of.with ? of.with->number() : 0, why, line.c_str());
    mine.line = line;
    mine.line_with = of.with;
    mine.line_away = of.away;
    mine.line_at = -1;
    if (IsView(player)) {
        ui::Sound(ui::Se::Refused);
    }
}

void Ends(PlayerNo player) {
    Between &mine = g_items[player.row()];
    if (const between::Ended ended = between::AskEnded(player); mine.ask.with && ended.id == mine.ask.id && ended.id != 0 && ended.end != mine.ask.end) {
        mine.ask.end = ended.end;
        const std::string name = ShownName(*mine.ask.with);
        if (ended.end == between::End::kKept) {
            SayLine(player, mine.ask, name + " kept the " + mine.ask.item + ".", "no");
        } else if (ended.end == between::End::kGone) {
            SayLine(player, mine.ask, name + " no longer has the " + mine.ask.item + ".", "gone");
        } else if (ended.end == between::End::kFull) {
            SayLine(player, mine.ask, "Your bag is full.", "full");
        }
    }
    if (const between::Ended ended = between::GiveEnded(player); mine.give.with && ended.id == mine.give.id && ended.id != 0 && ended.end != mine.give.end) {
        mine.give.end = ended.end;
        if (ended.end == between::End::kFull) {
            SayLine(player, mine.give, ShownName(*mine.give.with) + "'s bag is full.", "their-full");
        } else if (ended.end == between::End::kUp) {
            SayLine(player, mine.give, ShownName(*mine.give.with) + " no longer needs the " + mine.give.item + ".", "up");
        } else if ((ended.end == between::End::kBusy || ended.end == between::End::kKept) && IsView(player)) {
            ui::Sound(ui::Se::Refused); // (four are on their way, or the game's rule holds it back by now: in the hand still, no words, as the game has none: items_between.cpp says which)
        }
    }
    if (const between::Ended ended = between::TakeEnded(player); mine.take.away != 0 && ended.id == mine.take.id && ended.id != 0 && ended.end != mine.take.end) {
        mine.take.end = ended.end;
        if (ended.end == between::End::kGone) {
            SayLine(player, mine.take, mine.take.name + " no longer has the " + mine.take.item + ".", "gone");
        } else if (ended.end == between::End::kFull) {
            SayLine(player, mine.take, "Your bag is full.", "full");
        }
    }
    const between::Landed landed = between::LastLanded(player);
    if (mine.known && landed.id != 0 && landed.id != mine.landed && landed.from && landed.item.size() == between::kCells) {
        CGameDataUsed item;
        std::memcpy(static_cast<void *>(&item), landed.item.data(), sizeof item);
        const std::string counted = item.GetNum() > 1 ? "Sent You " + Counted(item.GetNum(), Quoted(item)) : "Sent You the " + Quoted(item);
        LogLine("view: items notice player=%d from=%d: %s\n", player.number(), landed.from->number(), counted.c_str());
        if (IsView(player)) {
            ShowPlayerNotice(*landed.from, ShownName(*landed.from) + ": " + counted, counted.c_str()); // (the sentence is the log's)
        }
    }
    mine.landed = landed.id;
    mine.known = true;
}

void Asks(PlayerNo player) { // the landings and the ways back are asked by their player's own copy
    Between &mine = g_items[player.row()];
    mine.asked_age = std::min(mine.asked_age + mgFrameRate, kAskAgain);
    const std::optional<PlayerAct> act = between::ActToAsk(player);
    if (!act) {
        mine.asked = 0;
        return;
    }
    const std::uint32_t id = between::IdOf(*act);
    if (id == mine.asked && mine.asked_age < kAskAgain) {
        return;
    }
    if (AskAct(player, *act)) {
        mine.asked = id;
        mine.asked_age = 0;
    }
}

// ---- the question

bool Busy(PlayerNo player) { // its menu, its pause, a scene, lying down, another question of ours: it waits unseen
    const PlayerOwnRow &own = OwnRow(player);
    return own.menu.open || own.menu.paused || EventRuns() || HasEvent(player) || LiesDown(player) || own.ready.up || own.trade.question || own.along.up || own.down.up ||
           own.revive.up;
}

void Question(PlayerNo player) {
    Between                         &mine = g_items[player.row()];
    PlayerAlongBox                  &own = OwnRow(player).give;
    const int                        presses = std::exchange(own.presses, 0);
    const std::optional<between::Ask> ask = between::AskTo(player);
    mine.answered_age = std::min(mine.answered_age + mgFrameRate, kAskAgain);
    const std::optional<between::Found> found = ask ? between::Find(*ask) : std::nullopt;
    const std::optional<LiveBag>        bag = LiveBagOf(player);
    const bool                          said = ask && ask->id == mine.answered && mine.answered_age < kAskAgain;
    const bool                          was = own.up;
    own.up = ask && found && bag && !said && !Busy(player);
    if (!own.up) {
        if (was) {
            LogLine("view: items question player=%d closes%s\n", player.number(), ask ? "" : " over");
        }
        return;
    }
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), bag->board + static_cast<std::size_t>(found->place) * sizeof item, sizeof item);
    const std::string asker = ShownName(ask->asker);
    mine.text = "Do you wish to give " + asker + (found->count > 1 ? " " + Counted(found->count, Quoted(item)) : " the " + Quoted(item)) + "?";
    if (!was || mine.question != ask->id) { // (it comes up, its pointer on NO)
        mine.question = ask->id;
        mine.age = 0;
        mine.choice = kNo;
        own.over = false;
        LogLine("view: items question player=%d from=%d: %s\n", player.number(), ask->asker.number(), mine.text.c_str());
        if (IsView(player)) {
            ui::Sound(ui::Se::Window);
        }
        return;
    }
    const int pad = mine.age >= kAnswerGrace && !own.over ? presses : 0;
    mine.age += mgFrameRate;
    const int before = mine.choice;
    mine.choice = (pad & PAD_LEFT) != 0 ? kYes : (pad & PAD_RIGHT) != 0 ? kNo : mine.choice;
    const bool takes = (pad & PAD_CROSS) != 0, circle = (pad & PAD_CIRCLE) != 0;
    if (IsView(player) && (takes || circle || mine.choice != before)) {
        ui::Sound(circle ? ui::Se::Cancel : takes ? ui::Se::Decide : ui::Se::Cursor);
    }
    if ((takes || circle) && AskAct(player, between::AnswerAct(ask->asker, ask->id, takes && mine.choice == kYes))) {
        LogLine("view: items answered player=%d %s\n", player.number(), takes && mine.choice == kYes ? "yes" : "no");
        own.over = true; // (its word goes with its next input: held until then, as a trade's)
        mine.answered = ask->id;
        mine.answered_age = 0;
    }
}

} // namespace

void ResetItemsBetween(PlayerNo player) {
    g_items[player.row()] = Between{};
    OwnRow(player).give = PlayerAlongBox{};
}

void ItemsBetweenPut(PlayerNo player) {
    g_items[player.row()].known = false;
}

void ResetItemPage() {
    g_item_page.Own();
    g_item_page.own_in = false;
}

const ItemsShown &ItemsBetweenShown() {
    return g_items_shown;
}

void ItemsBetweenFrame() {
    for (PlayerNo player : AllPlayers()) {
        if (!OwnRow(player).PlaysNow() || !roster::In(player)) {
            OwnRow(player).give = PlayerAlongBox{};
            continue;
        }
        Ends(player);
        Asks(player);
        Question(player);
    }
}

void ItemsBetweenDraw(bool shown) {
    g_items_shown.question = false;
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || !shown || !OwnRow(*view).give.up) {
        return;
    }
    const Between &mine = g_items[view->row()];
    ui::Question(mine.text.c_str(), mine.choice, kQuestionTop);
    g_items_shown.question = true;
    g_items_shown.text = mine.text;
}

} // namespace coop

using namespace coop;

void CoopSeamItemPages(int *view, int *chara, int *arg, int *num, int view_mode, int dir) {
    const std::optional<PlayerNo> owner = MenuOwner();
    g_item_turn = Turn{};
    Settle();
    if (!owner || !HasCompany(*owner)) {
        return;
    }
    std::vector<ItemPage> game;
    for (int i = 0; i < *num; ++i) {
        game.push_back(ItemPage{view[i], chara[i], arg[i], std::nullopt, 0, {}});
    }
    const std::vector<ItemPage> pages = Pages(*owner, game);
    const auto                  now = std::ranges::find_if(pages, [&](const ItemPage &page) { return page.view == view_mode && page.of == g_item_page.of && page.away == g_item_page.away; });
    const int                   count = static_cast<int>(pages.size());
    const int                   at = now != pages.end() ? static_cast<int>(now - pages.begin()) : 0;
    const ItemPage             &to = pages[static_cast<std::size_t>((at + dir + count) % count)];
    // The game's list as it reads it on: the page it is on, and the one it turns to, whichever way.
    view[0] = view_mode;
    view[1] = to.view;
    chara[1] = to.chara;
    arg[1] = to.arg;
    *num = 2;
    g_item_turn.to = to;
    // The game turns only where the hero changes (LRCheck). To another bag of the hero it shows already, its turn runs as from the other hero's
    // page: the same slide, load and pointer. It writes the page's hero anew itself.
    const bool turns = to.of != g_item_page.of || to.away != g_item_page.away;
    if (turns && to.view == view_mode) {
        class_menu_item_info.view_mode = view_mode == MENU_ITEM_VIEW_MAX ? MENU_ITEM_VIEW_MONICA : MENU_ITEM_VIEW_MAX;
    }
}

void CoopSeamItemPageHeld(int *held_type) {
    if (!g_item_turn.to) {
        return;
    }
    // The game keeps a weapon or clothes from another hero's page, whose hero could not wear them: to and from a player's bag they go along.
    if (g_item_turn.to->of || g_item_turn.to->away != 0 || g_item_page.Shows()) {
        *held_type = -1;
        TurnTo(*g_item_turn.to);
    }
}

int CoopSeamItemPagePush(int trigger) {
    Settle();
    const std::optional<PlayerNo> owner = MenuOwner();
    if (!g_item_page.Shows() || !owner || trigger == 0) {
        return 0;
    }
    const bool held = MenuCommonInfo->have_item.item_no > 0;
    if (trigger == MENU_PUSH_BUTTON_CANCEL) {
        if (const std::optional<between::Ask> ask = between::AskOf(*owner); !held && ask && ask->of == g_item_page.of) {
            LogLine("view: items take back player=%d\n", owner->number());
            AskAct(*owner, between::TakeBackAct(ask->id));
            ui::Sound(ui::Se::Cancel);
            return 1;
        }
        g_item_page.own_in = true; // (the held item back where it was, or the way out: the game's own, over the player's own bag)
        PointTo(OwnBoard());
        return 0;
    }
    if (g_item_page.away != 0) {
        if (held || trigger != MENU_PUSH_BUTTON_DECIDE) {
            ui::Sound(ui::Se::Refused);
        } else {
            TakeFrom(*owner);
        }
    } else if (held) {
        Give(*owner);
    } else if (trigger == MENU_PUSH_BUTTON_DECIDE || trigger == MENU_PUSH_BUTTON_TRIANGLE) {
        AskFor(*owner, false);
    } else if (trigger == MENU_PUSH_BUTTON_SQUARE) {
        AskFor(*owner, true);
    } else {
        ui::Sound(ui::Se::Refused);
    }
    return 1;
}

void CoopSeamItemPageFrame(MENUFORMPARTS_TYPE *icons) {
    const std::optional<PlayerNo> owner = MenuOwner();
    Settle();
    if (!owner) {
        return;
    }
    const between::End gave = g_items[owner->row()].give.end;
    if (CGameDataUsed &hand = MenuCommonInfo->have_item; hand.item_no > 0 && gave != between::End::kNone && gave != between::End::kGiven &&
                                                         MenuCommonInfo->have_icon->draw_flag == 0 && !MenuMoveItemPtr->move_on) {
        MenuCommonInfo->SetHaveItemInfo(1, 1); // (a give that did not go: the item is in the hand again)
    }
    if (!g_item_page.Shows()) {
        Dims(icons, false);
        return;
    }
    if (const std::optional<PlayerNo> came = g_item_page.away != 0 ? PlayerOfProfile(g_item_page.away) : std::nullopt; came && *came != *owner) {
        LogLine("view: items page player=%d shows=%d: came\n", owner->number(), came->number());
        g_item_page.away = 0;
        g_item_page.of = came;
    }
    std::optional<Character> hero;
    if (g_item_page.of) {
        hero = roster::In(*g_item_page.of) ? roster::CharacterOf(*g_item_page.of) : std::nullopt;
    } else if (const std::optional<AwayBag> away = AwayOf(g_item_page.away)) {
        hero = away->hero.value_or(Character::Max());
    }
    if (!hero || class_menu_item_info.view_mode != ViewOf(*hero)) {
        Close(icons); // (the game went back to its first page, or the page's player left or changed hero)
        return;
    }
    if (class_menu_item_info.mode == MENU_ASK_MODE_CLOSE) { // (the page slides out as it is; what comes after it reads the player's own bag)
        MenuUserParam.used_data = OwnBoard();
        g_item_page.Own();
        return;
    }
    g_item_page.own_in = false;
    ReadBoard();
    PointTo(g_item_page.board);
    Dims(icons, true);
    const std::string words = Fitted(Words(*owner));
    if (!words.empty()) {
        ui::MenuHelp(words.c_str());
    }
    if (words != g_item_page.told) {
        g_item_page.told = words;
        std::string line = words;
        std::ranges::replace(line, '\n', '|');
        LogLine("view: items help player=%d page=%d: %s\n", owner->number(), g_item_page.of ? g_item_page.of->number() : 0, line.c_str());
    }
}

void CoopSeamItemPageDraw() {
    const std::optional<PlayerNo> owner = MenuOwner();
    if (!owner || !HasCompany(*owner) || class_menu_item_info.mode == MENU_ASK_MODE_CLOSE) {
        return;
    }
    const std::optional<Character> hero = roster::CharacterOf(*owner);
    if (!g_item_page.Shows() && (!hero || class_menu_item_info.view_mode != ViewOf(*hero))) {
        return; // (the Ridepod, the monster form, a hero nobody plays: no player's page)
    }
    const std::string name = g_item_page.away != 0 ? g_item_page.away_name + ": away" : ShownName(g_item_page.of.value_or(*owner));
    ui::NamePlate(name.c_str());
}
