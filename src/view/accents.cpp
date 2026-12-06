// accents.cpp: an accented letter on an English copy (discs-names, 2026-12-21). Jep.
// The game's name screen offers the letters 0xBA to 0xFD in every European language, English too, and a friend's name comes from a
// copy in any of them; the English font page has none of them, so the game's font took such a byte for the first half of a two-byte
// letter: the accent was gone and the letter after it with it (at a line's end in a window, the whole window's text). Mended where every
// drawer and every window's layout asks for a letter, the font's own lookups (font.cpp, recipe 2140), so no caller can get it wrong:
// on an English copy each of the European page's letters (ALPHABETICAL_CHARA_NUM of them) has a font number of its own past the last
// page (the English table holds Japanese letters too and fills page after page). The port's outline letters draw it as the letter itself, in the
// English page's size; with the port's text font on "original" the English bitmap has no such letter, and its cell is the plain
// letter's. Which byte, or "[UNI00e9]" tag, is which letter is asked of the game's own lookups, as a European copy asks them.
// Draw-only and each copy's own: a name is kept, sent and compared as it was typed.
// The other half of it, on every copy: the port's bounded text copy (text/bounded.hpp Fit) takes the bytes 0xE0 to 0xFC for the first
// half of a Japanese letter whatever the language, so a text was cut off at an accented letter that ends it or stands before a space:
// "Zoé" typed was kept as "Zo", and "Zoé wants to start" was the window "Zo". A recipe may not touch that header, so the copies a
// player's text goes through (recipes 2140 to 2146) are followed by CoopSeamTextWhole. StartsTwoByteLetter is the one place that says
// whether a byte begins a two-byte letter, for the font and for the copies.
#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"

namespace coop {
namespace {

// CONST. The first of our numbers: past the four pages GetRectFontTex knows, more than a table can hold, and under a window's codes (0xF200 on)
constexpr int kFirst = 4 * FONT_TEX_PAGE_CHARS;
static_assert(kFirst >= static_cast<int>(sizeof(FONT_TBL_BIN::yoyaku_tbl) / 2));

// The game's own lookup as a European copy runs it (its tables answer nothing in English).
template <class Lookup>
int AsEuropean(Lookup lookup) {
    const auto held = std::exchange(LanguageCode, LANG_FRENCH);
    const int  font_no = lookup();
    LanguageCode = held;
    return font_no;
}

bool English() {
    return LanguageCode == LANG_ENGLISH && !SwitchOn(TestSwitch::kAccentLost);
}

// Which of the European page's letters one of our numbers is, or nothing.
std::optional<int> LetterOf(int font_no) {
    return font_no >= kFirst && font_no < kFirst + ALPHABETICAL_CHARA_NUM ? std::optional<int>(font_no - kFirst) : std::nullopt;
}

char32_t CharacterOf(int letter) {
    return dc2::font::Character(LANG_FRENCH, FONT_NO_ALPHABETICAL_TOP + letter, {});
}

// The plain letter that stands for it where only the English bitmap is drawn.
char PlainOf(char32_t ch) {
    constexpr std::pair<std::u32string_view, char> kPlain[] = { // CONST
        {U"\u00C0\u00C1\u00C2\u00C3\u00C4\u00C5\u00C6", 'A'}, {U"\u00C7", 'C'}, {U"\u00C8\u00C9\u00CA\u00CB", 'E'},
        {U"\u00CC\u00CD\u00CE\u00CF", 'I'}, {U"\u00D1", 'N'}, {U"\u00D2\u00D3\u00D4\u00D5\u00D6\u0152", 'O'},
        {U"\u00D9\u00DA\u00DB\u00DC", 'U'}, {U"\u00DD", 'Y'}, {U"\u00DF", 's'}, {U"\u00E0\u00E1\u00E2\u00E3\u00E4\u00E5\u00E6\u00AA", 'a'},
        {U"\u00E7", 'c'}, {U"\u00E8\u00E9\u00EA\u00EB", 'e'}, {U"\u00EC\u00ED\u00EE\u00EF", 'i'}, {U"\u00F1", 'n'},
        {U"\u00F2\u00F3\u00F4\u00F5\u00F6\u0153\u00B0\u00BA", 'o'}, {U"\u00F9\u00FA\u00FB\u00FC", 'u'}, {U"\u00FD\u00FF", 'y'}, {U"\u00A1", '!'},
        {U"\u00BF", '?'},
    };
    for (const auto &[letters, plain] : kPlain) {
        if (letters.find(ch) != std::u32string_view::npos) {
            return plain;
        }
    }
    return '?';
}

int PlainNo(int letter) {
    return GetHalfFontNo(PlainOf(CharacterOf(letter)));
}

// Our number for the font number a European copy has for a letter (0: it has none).
int NumberOf(int european) {
    if (european < FONT_NO_ALPHABETICAL_TOP || european >= FONT_NO_ALPHABETICAL_TOP + ALPHABETICAL_CHARA_NUM) {
        return 0;
    }
    return kFirst + european - FONT_NO_ALPHABETICAL_TOP;
}

int EuropeanOf(unsigned char byte) {
    return AsEuropean([byte] { return static_cast<int>(GetAlphabeticalFontNo_uc(byte)); });
}

// Whether a byte begins a two-byte letter on this copy: by its language; in a European one, English too, a byte of the name screen's
// letters never does. (The English table has a few Japanese letters that begin with the bytes of â and ã: no European text has them.)
bool StartsTwoByteLetter(unsigned char byte) {
    if (byte < 0x80) {
        return false;
    }
    return CheckNowEurope() == 0 ? dc2::text::IsShiftJisLead(byte) : EuropeanOf(byte) == 0;
}

// The longest head of the text in `most` bytes that ends between two letters and inside no "[...]" tag.
std::size_t HeadThatFits(std::string_view text, std::size_t most) {
    std::size_t length = 0, open = std::string_view::npos;
    while (length < text.size()) {
        const std::size_t width = StartsTwoByteLetter(static_cast<unsigned char>(text[length])) ? 2 : 1;
        if (length + width > std::min(most, text.size())) {
            break;
        }
        open = width == 1 && text[length] == '[' ? length : width == 1 && text[length] == ']' ? std::string_view::npos : open;
        length += width;
    }
    return length < text.size() && open != std::string_view::npos ? open : length;
}

// How much of a text a copy of at most `most` bytes keeps, when the port's own copy kept the first `kept` of it. A cut at a byte it took
// for a first half, or at a "[" it took back with one, is mended; a cut for want of room stands. The one rule for every reader of a name.
std::size_t KeptOf(std::string_view text, std::size_t kept, std::size_t most) {
    const bool mended = CheckNowEurope() != 0 && kept < text.size() &&
                        (text[kept] == '[' || dc2::text::IsShiftJisLead(static_cast<unsigned char>(text[kept])));
    return mended ? HeadThatFits(text, most) : kept;
}

} // namespace
} // namespace coop

int CoopSeamFontAccent(unsigned char byte) {
    return coop::English() && byte >= 0x80 && !coop::StartsTwoByteLetter(byte) ? coop::NumberOf(coop::EuropeanOf(byte)) : 0;
}

void CoopSeamTextWhole(char *field, std::size_t size, const char *text) {
    if (field == nullptr || size == 0 || text == nullptr || coop::SwitchOn(coop::TestSwitch::kAccentCut)) {
        return;
    }
    const std::string_view whole = dc2::text::View(text);
    const std::size_t      kept = dc2::text::View(field, size).size();
    if (const std::size_t length = coop::KeptOf(whole, kept, size - 1); length != kept) {
        std::memmove(field, whole.data(), length);
        field[length] = '\0';
    }
}

void CoopSeamNameWhole(std::string *kept, std::size_t most, const char *name) {
    if (kept == nullptr || name == nullptr || coop::SwitchOn(coop::TestSwitch::kAccentCode)) {
        return;
    }
    const std::string_view whole = dc2::text::View(name);
    kept->assign(whole.substr(0, coop::KeptOf(whole, kept->size(), most)));
}

int CoopSeamFontAccentTag(std::string_view text) {
    if (!text.starts_with("[UNI0") || !coop::English()) {
        return 0;
    }
    return coop::NumberOf(coop::AsEuropean([text] { return static_cast<int>(dc2::font::AlphabeticalCode(text)); }));
}

int CoopSeamFontHalf(int font_no) {
    return coop::English() && coop::LetterOf(font_no) ? 1 : 0;
}

int CoopSeamFontCell(int font_no, int *tex_no, int *x, int *y, int *width, int *height) {
    const std::optional<int> letter = coop::English() ? coop::LetterOf(font_no) : std::nullopt;
    if (!letter) {
        return 0;
    }
    // (no page has this cell: the painter reads the number back from it and draws the letter's outline)
    *tex_no = 0;
    RECT cell = {font_no % FONT_TEX_COLUMNS * FONT_TEX_CHAR_W, font_no / FONT_TEX_COLUMNS * FONT_TEX_CHAR_H, FONT_TEX_CHAR_W, FONT_TEX_CHAR_H};
    if (!dc2::font::Proportional()) {
        cell = GetRectFontTex(coop::PlainNo(*letter), tex_no);
    }
    *x = cell.x;
    *y = cell.y;
    *width = cell.width;
    *height = cell.height;
    return 1;
}

char32_t CoopSeamFontCharacter(int language, int font_no) {
    const std::optional<int> letter = language == LANG_ENGLISH && coop::English() ? coop::LetterOf(font_no) : std::nullopt;
    return letter ? coop::CharacterOf(*letter) : U'\0';
}
