// settings_page.cpp: the Co-op page of PC SETTINGS (mockup 7, approved by the owner 12-09, SD 119: a seventh tab, every tab's
// name at a size that fits). Jep, 2026-12-09.
// The port's PC SETTINGS (port/src/options) has six pages, fixed by its header: kPages, the tab step, and the per-page rows of
// its one state (options::g_screen, std::array<int, kPages>), which no recipe may touch or grow (plan.md 8.1 R2, R3). So:
// - the Co-op page is a real page of the port's kind (options::Page, its rows with the port's label, value and help), shown
//   in the Game page's slot of the port's state: InPage swaps it in around each run of the port's own key and draw routines
//   (options::Run, options::Draw), the way a pass swaps a player's globals in, and puts the Game page's own back after;
// - inside the swap the port's Pages answers the page set the slot shows (CoopSeamOptionsPages), so every rule of the page
//   (its cursor, its rows, its scroll, its help box, its < > marks, its count "1-3 of 3") is the port's own, run unchanged;
// - the tab strip is the one thing drawn here: the port's own tab rule (draw.cpp's tab loop, HitTest's tab test) for seven
//   tabs, COPIED below at seven (the copy's guard: debug\build\lint\copies.tsv, which refuses a pin that changes the port's
//   lines, naming this copy to redo), through the port's own Plate and Text; upstream-candidates.md holds the change that
//   would make it the port's;
// - a change on the Co-op page is co-op's (its own file, coop_settings.hpp); a host's row on a joiner's page (the Co-op rows,
//   Debug mode) is dimmed, can be selected to show who sets it, and refuses Left, Right and Cross with the game's refusal sound.
// Each player's page is its own (LOCAL): the copy's one menu is its menu owner's, and nothing here changes anything SHARED but
// through the leader's change (TakeCoopSettings). This copy's own values are its own file's (coop_settings.json beside the
// port's config.json, never the port's config), LOCAL: they reach the values in force only at the copy's start and by the
// leader's page.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "coop/core/switches.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

// CONST. The Game page's slot, which the Co-op page is shown in (not a binding page: no binding row, no Restore plate).
constexpr int kSlot = 3;
static_assert(!options::BindingPage(kSlot), "the Co-op page's slot has no bindings");
static_assert(options::kPages + 1 == kSettingsTabs, "the port's pages and Co-op");
// CONST. The Co-op page's number among the tabs (after Gamepad), and how a tab click of ours reaches SelectPage (above every
// page number the port's own L1 and R1 give: SelectPage tells them apart).
constexpr int kCoopPage = options::kPages;
constexpr int kTabClick = 1000;
// CONST. The port's tab rule at seven tabs (a COPY of draw.cpp's tab loop and HitTest's tab test, guarded by copies.tsv):
// the seven spread evenly over the span the port's six cover (kLeft to the end of its last plate: kPages steps less 3), each
// tab at kLeft plus its share rounded, each plate 3 short of the step, its words 4 in and 9 short, at the size every name fits
// in (mockup 7, frame 01: plates at 205, 328, 452, 575, 698, 821, 945 of its pixels, 116 wide; 11 for the port's 13).
constexpr int kTabSpan = options::kPages * options::kTabStep - 3;
constexpr int kTabStep = (kTabSpan + kSettingsTabs / 2) / kSettingsTabs;
constexpr int TabX(int tab) { return options::kLeft + (2 * tab * kTabSpan + kSettingsTabs) / (2 * kSettingsTabs); }
constexpr int kTabY = 91, kTabH = 23, kTabWordsY = 93, kTabSize = 11;
// CONST. A row's band (draw.cpp's selected row), which a dimmed row's shade covers.
constexpr int kRowBandX = options::kLeft - 6, kRowBandW = options::kRight - options::kLeft + 6, kRowBandH = 23;

// LOCAL, lifetime: process (the page is the copy's one menu's, its owner's own). The Co-op page's own state beside the port's.
struct CoopPage {
    bool showing = false;   // the Co-op tab is the one shown (outside the swap the port's state keeps the page it came from)
    bool was_open = false;  // the port's page was open at the last swap (a new open starts on Display, as the port's)
    int  row = 0, first = 0; // the Co-op page's cursor and first row shown (the port's own arrays hold six pages)
    bool in = false;        // inside InPage: the port's routine runs
    bool swapped = false;   // ... with the Co-op page in the Game slot
    int  leave_to = -1;     // a page the swapped run asked for (the port's own page number)
    bool counting = false;  // the page count's line runs: Pages answers seven
    bool run_answer = false; // options::Run's answer, run inside the swap
    int  game_row = 0, game_first = 0, page_before = 0; // the Game slot's own, and the port's page, while the Co-op page is in
    std::vector<options::Page> host, joiner, joiner_game, seven; // the page sets the swap answers (made once, from the port's)
    std::string host_help;                                       // the joiner's sets' help as last put in (HostHelp)
    SettingsShown shown;
};
CoopPage g_page;

// LOCAL, lifetime: process. This copy's own co-op settings as its file holds them (read at the first ask), and the whole file as read.
struct OwnFile {
    bool           read = false;
    CoopSettings   settings;
    nlohmann::json kept = nlohmann::json::object();
};
OwnFile g_own;

constexpr std::uintmax_t kFileMost = 1u << 16; // the file is a few lines: anything larger is not ours

std::filesystem::path OwnFilePath() {
    return (PathsSaveRoot() / ".." / "coop_settings.json").lexically_normal();
}

void ReadOwnFile() {
    g_own.read = true;
    std::error_code      error;
    const auto           path = OwnFilePath();
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > kFileMost) {
        return; // no file yet (the defaults), or not one of ours
    }
    std::string text(static_cast<std::size_t>(size), ' ');
    if (FilesRead(path, text.data(), text.size()) != text.size()) {
        return;
    }
    const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object()) {
        coop::LogLine("coop: coop_settings.json is not a settings file; the defaults hold\n");
        return;
    }
    g_own.kept = json;
    const auto flag = [&](const char *key, bool &value) {
        if (const auto it = json.find(key); it != json.end() && it->is_boolean()) {
            value = it->get<bool>();
        }
    };
    flag("trade_only_together", g_own.settings.trade_only_together);
    flag("revive_from_anywhere", g_own.settings.revive_anywhere);
    if (const auto it = json.find("transitions"); it != json.end() && it->is_string()) {
        g_own.settings.fast_transitions = it->get<std::string>() == "fast";
    }
    flag("aquarium_shared", g_own.settings.aquarium_shared);
}

const char *const kCoopName = "Co-op";

std::optional<PlayerNo> PagePlayer() {
    const std::optional<PlayerNo> owner = MenuOwner();
    return owner ? owner : ViewPlayer();
}

bool Joiner() {
    return !SwitchOn(TestSwitch::kJoinerSetsCoop) && !SetsCoopSettings(PagePlayer());
}

bool TabOn() {
    return !SwitchOn(TestSwitch::kCoopTabOff);
}

std::string OnOff(bool on) {
    return on ? "On" : "Off";
}

// The help of a host's row on a joiner's page: whose setting it is (the session's leader, by its shown name; mockup 7).
std::string HostHelp() {
    const std::optional<PlayerNo> leader = SessionLeader();
    return (leader ? ShownName(*leader) + "'s" : std::string("The host's")) + " setting, for everyone in this game.\nOnly the host changes it.";
}

// A Game page row that is the session's on a joiner's screen: Debug mode, and the six step settings (players SessionStepSettingOfKey:
// the session's, the leader's to change; DC1's CoopOptionRowHostSet, DCO2-NEW-coop-s7-host-settings).
bool HostsKey(const std::string &key) {
    return key == "game.debug_mode" || SessionStepSettingOfKey(key).has_value();
}

// The help rows of the joiner's sets name the leader in force (the leader can change: the lowest player in).
void NameHost() {
    const std::string help = HostHelp();
    if (g_page.host_help == help) {
        return;
    }
    g_page.host_help = help;
    for (options::Row &row : g_page.joiner[kSlot].rows) {
        row.help = help;
    }
    for (options::Row &row : g_page.joiner_game[kSlot].rows) {
        if (HostsKey(row.key)) {
            row.help = help;
        }
    }
}

// The Co-op page's rows: the port's own kind, read from the co-op settings in force. Their change is CoopSeamOptionsChange's
// (the port's step compares its Config, which these never change); the step is set so the port draws the < > marks.
options::Page MakeCoopPage(bool joiner) {
    options::Page page{.name = kCoopName, .rows = {}};
    const auto    noop = [](Config &, int) {};
    const char   *dimmed = ""; // (the host's name: HostHelp, put in as the leader changes)
    page.rows.push_back({.key = "coop.trade_only_together", .label = "Trade only together",
                         .help = joiner ? dimmed : "On: a hero trade is asked only in the same area.\nOff: trade from anywhere. The host's.",
                         .value = [](const Config &) { return OnOff(CoopSettingsInForce().trade_only_together); }, .step = noop});
    page.rows.push_back({.key = "coop.revive_from_anywhere", .label = "Revive from anywhere",
                         .help = joiner ? dimmed : "On: anyone revives a fallen player from anywhere.\nOff: only on the same floor. The host's.",
                         .value = [](const Config &) { return OnOff(CoopSettingsInForce().revive_anywhere); }, .step = noop});
    page.rows.push_back({.key = "coop.transitions", .label = "Transitions",
                         .help = joiner ? dimmed : "Fast: doors, area cards and fades as short as they\ncan be. Single player too. The host's.",
                         .value = [](const Config &) { return std::string(CoopSettingsInForce().fast_transitions ? "Fast" : "Normal"); },
                         .step = noop});
    page.rows.push_back({.key = "coop.aquarium_shared", .label = "Shared aquarium", // (mockup aquarium-setting, decision 161)
                         .help = joiner ? dimmed : "On: everyone uses one aquarium, the host's.\nOff: each player has their own. The host sets it.",
                         .value = [](const Config &) { return OnOff(CoopSettingsInForce().aquarium_shared); }, .step = noop});
    return page;
}

void MakeSets(const options::Page *pages, int count) {
    if (!g_page.seven.empty()) {
        return;
    }
    const std::vector<options::Page> port(pages, pages + count);
    g_page.host = port;
    g_page.host[kSlot] = MakeCoopPage(false);
    g_page.joiner = port;
    g_page.joiner[kSlot] = MakeCoopPage(true);
    g_page.joiner_game = port; // the Game page on a joiner's screen: Debug mode and the step settings are the host's
    for (options::Row &row : g_page.joiner_game[kSlot].rows) {
        if (HostsKey(row.key)) {
            row.help = HostHelp();
        }
    }
    g_page.seven = port;
    g_page.seven.push_back(MakeCoopPage(false));
    g_page.host_help.clear();
}

// The page set the swap answers now, or nullptr: the port's own.
const std::vector<options::Page> *Answer() {
    if (!g_page.in || !TabOn() || g_page.seven.empty()) {
        return nullptr;
    }
    if (g_page.counting) {
        return &g_page.seven;
    }
    if (Joiner()) {
        NameHost();
    }
    if (g_page.swapped) {
        return Joiner() ? &g_page.joiner : &g_page.host;
    }
    return Joiner() ? &g_page.joiner_game : nullptr;
}

// A host's row on this page: the Co-op page's every row on a joiner's; Debug mode and the step settings on a joiner's Game page.
bool HostsRow(int row) {
    if (!Joiner()) {
        return false;
    }
    if (g_page.swapped) {
        return true;
    }
    const auto pages = options::Pages();
    const options::State &screen = options::g_screen;
    return screen.page == kSlot && row >= 0 && row < static_cast<int>(pages[kSlot].rows.size()) && HostsKey(pages[kSlot].rows[row].key);
}

void Refuse() {
    ui::Sound(ui::Se::Refused);
    ++g_page.shown.refused;
    const std::optional<PlayerNo> owner = MenuOwner(), page = PagePlayer(), leader = SessionLeader();
    LogLine("settings: a change refused: page of player %d (menu of %d), the session's leader %d\n", page ? page->number() : 0, owner ? owner->number() : 0,
            leader ? leader->number() : 0);
}

// The leader's change of a step setting on its Game page, linked: the port's own row rule makes the value (its step on a copy of the
// settings in force), and it goes as the leader's command (players ChangeSessionSetting), in force on every copy from its tick; its
// own config.json takes it then. Unlinked, the port's own change (false).
bool LeaderStepRow(int direction) {
    const options::State &screen = options::g_screen;
    const auto            pages = options::Pages();
    const int             row = screen.row[screen.page];
    const std::optional<PlayerNo> player = PagePlayer();
    if (!player || !SessionSettingsByCommand() || row < 0 || row >= static_cast<int>(pages[screen.page].rows.size())) {
        return false;
    }
    const options::Row                 &shown = pages[screen.page].rows[row];
    const std::optional<SessionSetting> setting = SessionStepSettingOfKey(shown.key);
    if (!setting) {
        return false;
    }
    Config next = ConfigGet();
    if (options::StepRow(shown, next, direction) && StepSettingIn(next, *setting) != StepSettingIn(ConfigGet(), *setting)) {
        ChangeSessionSetting(*player, *setting, StepSettingIn(next, *setting));
        ui::Sound(ui::Se::Cursor); // the port's change sound (options' Change)
    }
    return true;
}

void Note() {
    SettingsShown &shown = g_page.shown;
    const options::State &screen = options::g_screen;
    shown.game_row = g_page.swapped ? g_page.game_row : screen.row[kSlot];
    shown.game_first = g_page.swapped ? g_page.game_first : screen.first[kSlot];
}

// The swap (one function, in and out around the port's own routine): with the Co-op page shown, the Game slot's page, row and
// first row are the Co-op page's for the run, and the Game page's own are put back after it (twin page-swap-kept: they stay).
template <class Fn> void InPage(Fn &&run) {
    options::State &screen = options::g_screen;
    if (screen.open && !g_page.was_open) { // a new open: the port's own state starts on Display, row 0; so does ours
        g_page.showing = false;
        g_page.row = 0;
        g_page.first = 0;
    }
    g_page.was_open = screen.open;
    g_page.showing = g_page.showing && screen.open && TabOn();
    const bool swapped = g_page.showing;
    if (swapped) {
        g_page.page_before = screen.page;
        g_page.game_row = screen.row[kSlot];
        g_page.game_first = screen.first[kSlot];
        screen.page = kSlot;
        screen.row[kSlot] = g_page.row;
        screen.first[kSlot] = g_page.first;
    }
    g_page.in = true;
    g_page.swapped = swapped;
    g_page.leave_to = -1;
    run();
    g_page.in = false;
    g_page.swapped = false;
    if (swapped) {
        g_page.row = screen.row[kSlot];
        g_page.first = screen.first[kSlot];
        if (!SwitchOn(TestSwitch::kPageSwapKept)) {
            screen.row[kSlot] = g_page.game_row;
            screen.first[kSlot] = g_page.game_first;
        }
        screen.page = g_page.leave_to >= 0 ? g_page.leave_to : g_page.page_before;
    }
    g_page.showing = g_page.showing && screen.open;
    g_page.was_open = screen.open;
    Note();
}

} // namespace

const SettingsShown &SettingsPageShown() {
    return g_page.shown;
}

const CoopSettings &OwnCoopSettings() {
    if (!g_own.read) {
        ReadOwnFile();
    }
    return g_own.settings;
}

bool SetOwnCoopSettings(const CoopSettings &settings) {
    OwnCoopSettings();
    g_own.settings = settings;
    nlohmann::json json = g_own.kept; // (the keys that are not this page's stay as the player wrote them: lobby internet.hpp's)
    json["trade_only_together"] = settings.trade_only_together;
    json["revive_from_anywhere"] = settings.revive_anywhere;
    json["transitions"] = settings.fast_transitions ? "fast" : "normal";
    json["aquarium_shared"] = settings.aquarium_shared;
    const std::string text = json.dump(2) + "\n";
    return FilesWrite(OwnFilePath(), text.data(), text.size(), true) == FilesResult::kWritten;
}

void CoopSettingsStart() {
    TakeCoopSettings(OwnCoopSettings());
}

void CoopSettingsFrame() {
    if (SwitchOn(TestSwitch::kOwnCoopSettings)) { // the twin: this copy's own file is taken as the values in force, whoever wrote it
        TakeCoopSettings(OwnCoopSettings());
    }
}

} // namespace coop

using namespace coop;

int CoopSeamOptionsRun(bool (*run)()) {
    if (g_page.in) {
        return 0;
    }
    InPage([&] { g_page.run_answer = run(); });
    return 1;
}

int CoopSeamOptionsRunAnswer() {
    return g_page.run_answer ? 1 : 0;
}

int CoopSeamOptionsDraw(void (*draw)()) {
    if (g_page.in) {
        return 0;
    }
    SettingsShown &shown = g_page.shown;
    shown.tabs = 0;
    shown.dims = 0;
    InPage([&] { draw(); });
    const options::State &screen = options::g_screen;
    if (!screen.open) {
        return 1;
    }
    ++shown.frames;
    shown.coop = g_page.showing;
    shown.lit = g_page.showing ? kCoopPage : screen.page;
    const options::Page &page = g_page.showing && !g_page.seven.empty() ? (Joiner() ? g_page.joiner : g_page.host)[kSlot]
                                : Joiner() && !g_page.joiner_game.empty() ? g_page.joiner_game[screen.page]
                                                                          : options::Pages()[screen.page];
    shown.row = g_page.showing ? g_page.row : screen.row[screen.page];
    shown.rows = static_cast<int>(page.rows.size());
    std::string help = shown.row >= 0 && shown.row < shown.rows ? page.rows[shown.row].help : "";
    std::replace(help.begin(), help.end(), '\n', '/');
    std::snprintf(shown.help, sizeof shown.help, "%s", help.c_str());
    std::snprintf(shown.number, sizeof shown.number, "%d / %d", (g_page.showing ? kCoopPage : screen.page) + 1,
                  TabOn() ? kSettingsTabs : options::kPages);
    const CoopSettings &now = CoopSettingsInForce();
    std::snprintf(shown.values, sizeof shown.values, "%s,%s,%s,%s", OnOff(now.trade_only_together).c_str(),
                  OnOff(now.revive_anywhere).c_str(), now.fast_transitions ? "Fast" : "Normal", OnOff(now.aquarium_shared).c_str());
    return 1;
}

const options::Page *CoopSeamOptionsPages(const options::Page *pages, int count) {
    if (g_page.in && TabOn() && count == options::kPages) {
        MakeSets(pages, count);
    }
    const std::vector<options::Page> *answer = Answer();
    return answer != nullptr ? answer->data() : nullptr;
}

int CoopSeamOptionsPageCount(int count) {
    const std::vector<options::Page> *answer = Answer();
    return answer != nullptr ? static_cast<int>(answer->size()) : count;
}

int CoopSeamOptionsChange(int direction) {
    if (!g_page.in || direction == 0) {
        return 0;
    }
    const options::State &screen = options::g_screen;
    if (HostsRow(screen.row[screen.page])) {
        Refuse();
        return 1;
    }
    if (!g_page.swapped) {
        return LeaderStepRow(direction) ? 1 : 0;
    }
    struct Row { // CONST. The page's rows, in their order.
        SessionSetting     setting;
        bool CoopSettings::*value;
    };
    static constexpr Row kRows[] = {{SessionSetting::kTradeOnlyTogether, &CoopSettings::trade_only_together},
                                    {SessionSetting::kReviveAnywhere, &CoopSettings::revive_anywhere},
                                    {SessionSetting::kFastTransitions, &CoopSettings::fast_transitions},
                                    {SessionSetting::kAquariumShared, &CoopSettings::aquarium_shared}};
    const int at = screen.row[kSlot];
    if (at < 0 || at >= static_cast<int>(std::size(kRows))) {
        return 1;
    }
    const Row   &row = kRows[at];
    CoopSettings next = CoopSettingsInForce(); // every row has two values: either way changes it
    next.*row.value = !(next.*row.value);
    // The changer's own file takes this row alone: the others in force may be a leader's who left (their file's, not this
    // one's; DC1: the changer's file keeps the key it changed). The twin coop-own-all: all of them, as before.
    CoopSettings own = SwitchOn(TestSwitch::kCoopOwnAll) ? next : OwnCoopSettings();
    own.*row.value = next.*row.value;
    SetOwnCoopSettings(own);
    if (const std::optional<PlayerNo> player = PagePlayer()) { // in force by its command to every copy
        ChangeSessionSetting(*player, row.setting, next.*row.value ? 1 : 0);
    } else {
        TakeCoopSettings(next); // (nobody's page: the plain game's copy, in force at once)
    }
    ui::Sound(ui::Se::Cursor); // the port's change sound (options' Change)
    return 1;
}

int CoopSeamOptionsSelectPage(options::State *state, int page) {
    if (!TabOn() || state != &options::g_screen) {
        return 0;
    }
    int target = 0;
    if (page >= kTabClick) {
        target = page - kTabClick;
    } else if (g_page.swapped) {
        target = page < kSlot ? options::kPages - 1 : 0; // L1 from Co-op: Gamepad; R1: Display (the port wraps the same way)
    } else if (page < 0 || page >= options::kPages) {
        target = kCoopPage;                              // L1 from Display, R1 from Gamepad
    } else {
        return 0;                                         // one of the port's own: its own rule
    }
    const int now = g_page.swapped || g_page.showing ? kCoopPage : state->page;
    if (target == now) {
        return 1;
    }
    if (target != kCoopPage && !g_page.swapped && !g_page.showing) {
        options::SelectPage(*state, target); // a click on one of the port's tabs: its own rule
        return 1;
    }
    state->binding = -1;
    if (target == kCoopPage) {
        g_page.showing = true; // in the Game slot from the next swap
    } else {
        g_page.showing = false;
        g_page.leave_to = target;
    }
    ui::Sound(ui::Se::Cursor); // the port's tab sound (SelectPage)
    return 1;
}

int CoopSeamOptionsTabAt(float x, float y) {
    if (!TabOn()) {
        return 0;
    }
    // The port's tab test (screen.cpp HitTest), at seven tabs: COPIED (copies.tsv).
    for (int tab = 0; tab < kSettingsTabs; ++tab) {
        if (x >= TabX(tab) && x < TabX(tab + 1) && y >= kTabY && y < kTabY + kTabH) {
            return kTabClick + tab + 1;
        }
    }
    return 0;
}

void CoopSeamOptionsTabs(void (*plate)(int, int, int, int, bool), void (*text)(std::string, int, int, int, bool, int), int hover) {
    if (!CoopSeamOptionsTab(0)) {
        return;
    }
    ui::OptionsParts(plate, text, nullptr);
    SettingsShown &shown = g_page.shown;
    const int      lit = g_page.swapped ? kCoopPage : options::g_screen.page;
    const int      under = hover >= kTabClick ? hover - kTabClick : -1;
    shown.tabs = kSettingsTabs;
    shown.tab_size = kTabSize;
    // The port's tab loop (draw.cpp), at seven tabs: COPIED (copies.tsv).
    for (int p = 0; p < kSettingsTabs; ++p) {
        const int  x = TabX(p);
        const bool selected = p == lit;
        const ui::Box box = ui::OptionsPlate(x, kTabY, kTabStep - 3, kTabH, selected || under == p);
        ui::OptionsText(g_page.seven[p].name, x + 4, kTabWordsY, kTabStep - 9, selected, kTabSize);
        shown.tab[p] = {box.x, box.y, box.w, box.h};
        std::snprintf(shown.tab_words[p], sizeof shown.tab_words[p], "%s", g_page.seven[p].name);
    }
}

int CoopSeamOptionsTab(int) {
    return g_page.in && TabOn() && !g_page.seven.empty() ? 1 : 0; // (the tabs are ours: drawn by CoopSeamOptionsTabs, after)
}

void CoopSeamOptionsPageNumber(void (*line)()) {
    if (!g_page.in || !TabOn()) {
        line();
        return;
    }
    options::State &screen = options::g_screen;
    const int       page = screen.page;
    if (g_page.swapped) {
        screen.page = kCoopPage; // the line reads the page's number alone (no per-page row): the Co-op page is the seventh
    }
    g_page.counting = true;
    line();
    g_page.counting = false;
    screen.page = page;
}

void CoopSeamOptionsRowsDrawn(void (*fill)(int, int, int, int, int, int, int, int), int first) {
    if (!g_page.in) {
        return;
    }
    ui::OptionsParts(nullptr, nullptr, fill);
    const options::State &screen = options::g_screen;
    const int             count = static_cast<int>(options::Pages()[screen.page].rows.size());
    SettingsShown        &shown = g_page.shown;
    for (int row = first; row < std::min(count, first + options::kVisibleRows); ++row) {
        if (!HostsRow(row) || shown.dims >= kSettingsRowsMost) {
            continue;
        }
        const ui::Box box = ui::OptionsDim(kRowBandX, options::kRowY + (row - first) * options::kRowStep, kRowBandW, kRowBandH);
        shown.dim[shown.dims++] = {box.x, box.y, box.w, box.h};
    }
}

// The game's own Options page: Time Speed is the session's, the leader's to change (DC1's DCO-147); Message Speed is each player's own
// (DC1's DCO-212; DCO2-NEW-coop-s7-host-settings), refused only under the twin message-speed-session, as before.
int CoopSeamOptionRefused(int row) {
    if (row != OPTION_ITEM_TIME_SPEED && (row != OPTION_ITEM_MESSAGE_SPEED || !SwitchOn(TestSwitch::kMessageSpeedSession))) {
        return 0;
    }
    if (!Joiner()) { // (nobody in: everyone sets them)
        return 0;
    }
    Refuse();
    return 1;
}
