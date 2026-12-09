// name_code.cpp: a join code on the game's name entry screen (s7-friend-code-ui; mockup 9 frame 15; DC1 coop_lobby_connection.ipp
// CodeClean, CodeShow, PasteCode). Jep, 2026-12-15. The screen's own grid and the port's typed letters (nameregi.cpp Type) put the
// characters in; while the entry is a code's (title_rows.cpp Join > Code, lobby_screen.cpp the friend's) two things are added:
// Ctrl+V puts the clipboard's text in the place of what was typed, and after every key step the text is put in a code's form:
// its letters raised, the look-alikes a code never has read as the digits they look like (O 0, I and L 1, S 5, Z 2, B 8), all else
// dropped, ten at most, hyphened 4-4 up to eight and 5-5 past them. The caret stays by the letter it was by.
#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <utility>

#include "coop/lobby/lobby.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr const char *kCodeLetters = "0123456789ACDEFGHJKMNPQRTUVWXY"; // CONST. session\join_code's alphabet (DC1 kCodeLetters)
constexpr std::size_t kMost = 10;                                      // CONST.

// LOCAL, lifetime: process. Whether the name entry open is a code's; its text and caret as last put in form; Ctrl+V held; a test's
// clipboard.
struct CodeEntry {
    bool                       open = false;
    std::string                text;
    int                        caret = 0;
    bool                       held = false;
    std::optional<std::string> clipboard;
};
CodeEntry g_entry;

std::string Clean(const std::string &text) {
    std::string out;
    for (const char raw : text) {
        char c = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 'a' + 'A') : raw;
        c = c == 'O' ? '0' : c == 'I' || c == 'L' ? '1' : c == 'S' ? '5' : c == 'Z' ? '2' : c == 'B' ? '8' : c;
        if (c != 0 && std::strchr(kCodeLetters, c) != nullptr && out.size() < kMost) {
            out += c;
        }
    }
    return out;
}

std::size_t CutOf(std::size_t letters) {
    return letters > 8 ? 5 : 4;
}

std::string Shown(const std::string &code) {
    const std::size_t cut = CutOf(code.size());
    return code.size() > cut ? code.substr(0, cut) + "-" + code.substr(cut) : code;
}

void Put(CNameRegiMenu &menu, const std::string &text, int caret) {
    std::memset(menu.name, 0, sizeof menu.name);
    std::memcpy(menu.name, text.data(), text.size());
    menu.name_pos = caret;
    menu.caret_cnt = 0x28; // (as the screen's own keys leave it: the caret lit)
    g_entry.text = text;
    g_entry.caret = caret;
}

std::string Clipboard() {
    if (g_entry.clipboard) {
        return *g_entry.clipboard;
    }
    std::string text;
    if (char *held = SDL_GetClipboardText(); held != nullptr) {
        text = held;
        SDL_free(held);
    }
    return text;
}

} // namespace

void CodeEntryOpened(bool code) {
    const std::optional<std::string> clipboard = g_entry.clipboard;
    g_entry = CodeEntry{};
    g_entry.clipboard = clipboard;
    g_entry.open = code;
}

void CodeEntryForm(CNameRegiMenu *menu) {
    if (!g_entry.open || menu == nullptr || menu->mode != NAMEREGI_MODE_INPUT) {
        return;
    }
    const std::string raw(menu->name, strnlen(menu->name, sizeof menu->name));
    if (raw == g_entry.text) {
        g_entry.caret = menu->name_pos;
        return;
    }
    const std::string code = Clean(raw);
    const std::string before = Clean(raw.substr(0, static_cast<std::size_t>(std::max(menu->name_pos, 0))));
    const std::size_t letters = std::min(before.size(), code.size()), cut = CutOf(code.size());
    // Beside the hyphen the caret stays on the side it came from: Del. took the hyphen from its left, BS. from its right.
    const bool past = letters > cut || (letters == cut && code.size() > cut && g_entry.caret <= static_cast<int>(cut));
    Put(*menu, Shown(code), static_cast<int>(letters) + (past ? 1 : 0));
}

CodeEntryNow CodeEntryShown() {
    CodeEntryNow now;
    if (g_entry.open && NameRegiMenuPtr != nullptr) {
        now.open = true;
        now.asks = NameRegiMenuPtr->mode == NAMEREGI_MODE_MESSAGE;
        now.takes = NameRegiMenuPtr->mode == NAMEREGI_MODE_INPUT;
        now.text = std::string(NameRegiMenuPtr->name, strnlen(NameRegiMenuPtr->name, sizeof NameRegiMenuPtr->name));
        now.caret = NameRegiMenuPtr->name_pos;
    }
    return now;
}

void SetClipboardChoice(std::optional<std::string> text) {
    g_entry.clipboard = std::move(text);
}

} // namespace coop

void CoopSeamNameTyping(CNameRegiMenu *menu) {
    using namespace coop;
    if (!g_entry.open || menu == nullptr) {
        return;
    }
    const bool ctrl = InputBindSourceHeld("Left Ctrl") || InputBindSourceHeld("Right Ctrl");
    const bool paste = ctrl && InputBindSourceHeld("V");
    if (ctrl) {
        InputTakeText(); // (Ctrl held: its V is no letter)
    }
    if (paste && !g_entry.held) {
        const std::string code = Clean(Clipboard());
        const std::string shown = Shown(code);
        Put(*menu, shown, static_cast<int>(shown.size()));
        ui::Sound(ui::Se::Cursor);
        lobby::SessionLine("code entry: pasted, " + std::to_string(code.size()) + " letters"); // (never the code: outside_door.hpp)
    }
    g_entry.held = paste;
}
