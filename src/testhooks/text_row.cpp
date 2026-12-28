// text_row.cpp: a copy's language and the message windows the step reads, for the rows (debug\test\tests\test_link.py;
// DCO2-NEW-coop-s7-pal-lang). Jep, 2026-12-13. Test hook only: with DC2_ROW_LANGUAGE unset no copy's language changes, and the
// lines below are said only in a link row's or a lobby row's log (link_row.cpp LinkLines).
//   DC2_ROW_LANGUAGE=<c>:<code>[,<c>:<code>...]  copy c plays in that language (the game's LanguageCode: 1 English, 2 French,
//                           3 German, 4 Italian, 5 Spanish), set at its start by the game's own LanguageChange, as the PAL boot's
//                           select sets it (title.cpp), before any moment's anchor or join (a copy with a moment boots past the
//                           select: GameHasJump starts it in English)
// Lines: "row: language copy=<c> code=<n> tick=<t>" at its first frame and as it changes; for each
// message window the step reads by its sayer's word (players.hpp TextWindowsNow; the place's and each own event's), as anything of it changes, "row: text window
// tick=<t> serial=<s> sayer=<n> said=<0 revealing|1 a page's end|2 read to its end> own=<this copy's own State()> page=<p>/<n>
// chars=<c> text=<its text's mark, hex> says=<0|1>".
//   DC2_ROW_TEXT_CUT=1      once, "row: text cut <code>=<n>,...": how many bytes of each of kCut's texts a message's name has in Japanese (0),
//                           English (1) and French (2), put there by the game's own CDC2Mes::SetMsgItemNo (view accents.cpp; discs-names);
//                           and "row: accents drawn=<n>/<m> japanese=<codes>": of the bytes a European page has a letter for, how many the
//                           cell this copy draws for them stands for the letter itself; and its table's two-byte letters that begin so;
//                           " plain=<n>" of them with the port's Text font on Original: how many have a cell of the bitmap's page
//                           Once a name entry is open and waits: "row: names <what>=<bytes>,... code=<taken|refused>" (NamesLine): what is
//                           kept of "Zo\xE9" given on the game's own entry to a fish, an item, the Ridepod and a Spheda round, the fish's own
//                           password typed back there, and the game's own words made with such a name
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/players/event_slot.hpp"
#include "coop/players/players.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// LOCAL, lifetime: process. What the row said last: the language, and each window's line (its serial and its words).
struct TextRow {
    int                                            language = -1;
    bool                                           cut_said = false;
    bool                                           names_said = false;
    std::vector<std::pair<std::uint32_t, std::string>> said;
};
TextRow g_text_row;

// Whether this copy seats the window's sayer: its copy says where the window stands.
bool Says(int sayer) {
    const std::optional<coop::PlayerNo> player = coop::PlayerNo::FromNumber(sayer);
    return player && coop::OwnRow(*player).seat.has_value();
}

// CONST. A lone accented letter; one at a name's end; one before a space; a two-byte letter there is no whole room for.
// (a name has 50 bytes, its end's zero one of them)
constexpr const char *kCut[] = {"\xE9", "Zo\xE9", "Zo\xE9 a", "123456789 123456789 123456789 123456789 12345678\x82\x50"};

std::string CutLine() {
    std::string line = "row: text cut";
    const auto  held = LanguageCode;
    for (const int language : {0, 1, 2}) {
        LanguageCode = language;
        for (const char *text : kCut) {
            auto        mes = std::make_unique<CDC2Mes>();
            std::string words = text;
            char       *names[] = {words.data()};
            mes->SetMsgItemNo(names, 1);
            line += (text == kCut[0] ? " " + std::to_string(language) + "=" : ",") + std::to_string(dc2::text::View(mes->name[0]).size());
        }
    }
    LanguageCode = held;
    return line;
}

// With the port's Text font on Original: how many of the letters a European page has get the cell of a letter on the English bitmap's page.
int PlainLetters() {
    const Config held = ConfigGet();
    Config       original = held;
    original.font_sharp = false;
    ConfigChange(original);
    int plain = 0;
    for (int byte = 0xA1; byte <= 0xFF; ++byte) {
        if (const int font_no = GetHalfFontNo(static_cast<char>(byte)); font_no >= GetYoyakuTblNum()) {
            int        page = -1;
            const RECT cell = GetRectFontTex(font_no, &page);
            const int  drawn = cell.y / FONT_TEX_CHAR_H * FONT_TEX_COLUMNS + cell.x / FONT_TEX_CHAR_W;
            plain += page == 0 && cell.width > 0 && drawn > GetHalfFontNo(' ') && drawn < GetHalfFontNum() ? 1 : 0;
        }
    }
    ConfigChange(held);
    return plain;
}

std::string AccentsLine() {    const auto  held = LanguageCode;
    int         drawn = 0, letters = 0;
    std::string japanese;
    for (int byte = 0xA1; byte <= 0xFF; ++byte) {
        LanguageCode = LANG_FRENCH;
        const int european = GetAlphabeticalFontNo_uc(static_cast<unsigned char>(byte));
        LanguageCode = held;
        if (european == 0) {
            continue;
        }
        ++letters;
        int        page = 0;
        const RECT cell = GetRectFontTex(GetHalfFontNo(static_cast<char>(byte)), &page);
        const int  font_no = cell.y / FONT_TEX_CHAR_H * FONT_TEX_COLUMNS + cell.x / FONT_TEX_CHAR_W; // (as the painter reads it, font.cpp Place)
        const char32_t own = cell.width > 0 ? dc2::font::Character(LanguageCode, font_no, {}) : U'\0';
        drawn += own != 0 && own == dc2::font::Character(LANG_FRENCH, european, {}) ? 1 : 0;
        for (int no = 0; no < GetYoyakuTblNum(); ++no) {
            if (const unsigned char *code = GetYoyakuTblTop() + no * 2; code[0] == byte) {
                char hex[8];
                std::snprintf(hex, sizeof hex, " %02x%02x", code[0], code[1]);
                japanese += hex;
            }
        }
    }
    return "row: accents drawn=" + std::to_string(drawn) + "/" + std::to_string(letters) + " plain=" + std::to_string(PlainLetters()) + " japanese=" + japanese;
}

constexpr const char *kOwnName = "Zo\xE9"; // CONST. What each is named
constexpr int         kEntryOk = 11;       // CONST. The entry's OK button (nameregi.cpp KeyStep, command_table)

std::string Size(const char *text) {
    return std::to_string(dc2::text::View(text).size());
}

// The open entry's own step, once with Cross newly pressed.
void PressEntry(CNameRegiMenu &menu) {
    const PAD_STATUS now = GamePad__2.pad[0], before = GamePad__2.previous_pad[0];
    GamePad__2.pad[0].button = PAD_CROSS;
    GamePad__2.previous_pad[0].button = 0;
    menu.KeyStep();
    GamePad__2.pad[0] = now;
    GamePad__2.previous_pad[0] = before;
}

// A text in the open entry, for the target it names now, answered with OK; and Yes to the question that makes.
void EnterText(CNameRegiMenu &menu, const char *text, bool yes) {
    std::memset(menu.name, 0, sizeof menu.name);
    std::memcpy(menu.name, text, std::min(std::strlen(text), sizeof menu.name - 1));
    std::memset(menu.old_name, 0, sizeof menu.old_name);
    menu.mode = NAMEREGI_MODE_INPUT;
    menu.key_arg_no = 0;
    menu.command_pos = kEntryOk;
    PressEntry(menu);
    if (yes && menu.mode == NAMEREGI_MODE_MESSAGE && menu.message_type == 0) {
        MenuDCMsg[7]->SetMsgCursor(0);
        PressEntry(menu);
    }
}

// Every name a player gives, through the game's own entry (open now, and left as it was) and its own readers of one.
std::string NamesLine(CNameRegiMenu &menu) {
    const CNameRegiMenu        held = menu;
    const NAMEREGI_TARGET_INFO target = Nameregi_Target;
    const MENU_INIT_ARG        arg = MenuArg;
    const s16                  most = NameRegistMax;
    std::string                own = kOwnName;
    std::string                robo(dc2::text::View(GetUserDataMan()->GetRoboName()));
    std::string                line = "row: names";

    CGameDataUsed fish{};
    fish.CopyDataFish(0x140); // (the fish the entry itself makes, nameregi.cpp 0x3E8)
    menu.password_input = 0;
    Nameregi_Target.target = NAMEREGI_TARGET_FISH;
    Nameregi_Target.item = &fish;
    EnterText(menu, kOwnName, true);
    line += " fish=" + Size(fish.GetName(ITEM_NAME_TYPE_PLAIN)) + "," + Size(MenuDCMsg[6]->name[0]);

    // (its password as the fish's own menu makes it, menusys.cpp ITEM_MENU_COMMAND_SHOW_FISH_CODE; the entry waits for one now)
    std::array<std::uint8_t, 16> bytes{};
    fish.CheckParamLimmit();
    fish.TransToPassword(reinterpret_cast<char *>(bytes.data()), 14);
    const auto code = dc2::password::Encode(bytes, dc2::password::KeyFromText(dc2::text::View(fish.GetName(ITEM_NAME_TYPE_PLAIN))));
    const bool asked = menu.password_input != 0;
    EnterText(menu, code ? code->c_str() : "", false);
    const bool taken = asked && code && menu.mode == NAMEREGI_MODE_MESSAGE && menu.message_type == 0x28;
    const std::string trip = taken ? "taken," + Size(fish.GetName(ITEM_NAME_TYPE_PLAIN)) + "," + Size(MenuDCMsg[7]->name[0]) : "refused";

    menu.password_input = 0;
    NameRegistMax = most;
    CGameDataUsed item{};
    item.CopyDataFish(0x140);
    Nameregi_Target.target = NAMEREGI_TARGET_ITEM;
    Nameregi_Target.item = &item;
    EnterText(menu, kOwnName, true);
    line += " item=" + Size(item.GetName(ITEM_NAME_TYPE_PLAIN)) + " quoted=" + Size(item.GetName(ITEM_NAME_TYPE_QUOTED));

    Nameregi_Target.target = NAMEREGI_TARGET_ROBO;
    Nameregi_Target.item = nullptr;
    EnterText(menu, kOwnName, true);
    line += " robo=" + Size(GetUserDataMan()->GetRoboName());
    GetUserDataMan()->SetRoboName(robo.data());

    Nameregi_Target.target = NAMEREGI_TARGET_SPHIDA;
    EnterText(menu, kOwnName, true);
    line += " round=" + Size(Nameregi_Target.keyword);
    auto round = std::make_unique<CSphidaData>();
    round->InitPlay();
    std::memcpy(round->player_name, own.c_str(), own.size() + 1); // (as the Spheda menu hands it on, menumap.cpp; the score table copies it)
    round->EnterScore();
    line += "," + Size(round->GetPlayerData(0)->name);

    SetEventKeyword(own.data(), nullptr, 0);
    line += " keyword=" + Size(Nameregi_Target.keyword);

    CGameDataUsed attach{};
    attach.used_type = USED_ITEM_TYPE_ATTACH;
    attach.item_no = ITEM_ID_SPECTOL;
    attach.data.attach.spectol_type = SPECTOL_TYPE_WEAPON;
    attach.SetName(own.data());
    char *message = nullptr, *extra = nullptr;
    int   values[2] = {};
    attach.GetMsgAddInfo(&message, &extra, values);
    line += " part=" + Size(message);
    item.Boiled();
    line += " grilled=" + Size(item.data.boiled.name) + " code=" + trip;

    Nameregi_Target = target;
    MenuArg = arg;
    NameRegistMax = most;
    menu = held;
    menu.ChangeFontSelectMode(menu.GetActiveFontMode());
    return line;
}

void WindowLines(long long row_tick, const std::vector<coop::TextWindowNow> &windows, void (*say)(const std::string &)) {
    for (const coop::TextWindowNow &w : windows) {
        char words[160];
        std::snprintf(words, sizeof words, "serial=%u sayer=%d said=%d own=%d page=%d/%d chars=%d text=%08x says=%d",
                      static_cast<unsigned>(w.serial), w.sayer, w.said, w.own, w.page + 1, w.pages, w.chars, static_cast<unsigned>(w.text),
                      Says(w.sayer) ? 1 : 0);
        auto it = g_text_row.said.begin();
        while (it != g_text_row.said.end() && it->first != w.serial) {
            ++it;
        }
        if (it != g_text_row.said.end() && it->second == words) {
            continue;
        }
        if (it == g_text_row.said.end()) {
            g_text_row.said.emplace_back(w.serial, words);
        } else {
            it->second = words;
        }
        say("row: text window tick=" + std::to_string(row_tick) + " " + words);
    }
}

} // namespace

void coop::testhooks::RowLanguageAtStart() {
    const char *list = std::getenv("DC2_ROW_LANGUAGE");
    if (list == nullptr) {
        return;
    }
    const int copy = ThisCopy();
    for (const char *at = list; *at != '\0';) {
        char     *end = nullptr;
        const int c = static_cast<int>(std::strtol(at, &end, 10));
        if (end == at || *end != ':') {
            return;
        }
        const char *code_at = end + 1;
        const int   code = static_cast<int>(std::strtol(code_at, &end, 10));
        if (end == code_at) {
            return;
        }
        if (c == copy && code != LanguageCode) {
            std::fprintf(stderr, "testhooks: copy %d plays in language %d (DC2_ROW_LANGUAGE; it was %d)\n", copy, code, LanguageCode);
            LanguageChange(code, read_buffer); // the game's own, as the PAL boot's select calls it
        }
        at = *end == ',' ? end + 1 : end;
    }
}

void coop::testhooks::TextLines(long long row_tick, void (*say)(const std::string &)) {
    if (const int language = coop::TextLanguage(); language != g_text_row.language) {
        g_text_row.language = language;
        say("row: language copy=" + std::to_string(ThisCopy()) + " code=" + std::to_string(language) + " tick=" + std::to_string(row_tick));
    }
    static const bool cut = [] { const char *asks = std::getenv("DC2_ROW_TEXT_CUT"); return asks != nullptr && *asks == '1'; }(); // CONST. The row's own ask
    if (cut && !g_text_row.cut_said && coop::TextLanguage() != 0 && GetYoyakuTblNum() > 0) { // (once its font table is read)
        g_text_row.cut_said = true;
        say(CutLine());
        say(AccentsLine());
    }
    if (cut && !g_text_row.names_said && NameRegiMenuPtr != nullptr && NameRegiMenuPtr->mode == NAMEREGI_MODE_INPUT) {
        g_text_row.names_said = true;
        say(NamesLine(*NameRegiMenuPtr));
    }
    WindowLines(row_tick, coop::TextWindowsNow(), say);
    for (coop::PlayerNo player : coop::AllPlayers()) { // (a player's own event has windows of its own: a talk's in its slot, a floor's in the game's places for its tick and draw alone)
        WindowLines(row_tick, coop::TextWindowsOf(player), say);
        if (PortLoopNo == LOOP_DUNGEON && coop::EventViewIn(player)) {
            WindowLines(row_tick, coop::TextWindowsNow(), say);
            coop::EventViewOut();
        }
    }
}
