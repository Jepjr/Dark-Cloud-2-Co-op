// friends_have.cpp: the game's make board (the Georama's "Do you wish to make" and the inventions page's, one board: menudraw.cpp
// CommonBoardDraw) says in each row its maker is short of how many the friends hold together (mockup 1228 3; decision 54). Jep, 2026-12-28.
// It only tells: nothing leaves a friend's bag. DC1's answer: none (no materials, no such line). The count is the game's own
// (GetUserItemHaveNum), run on each friend's bag as the board runs it on its maker's, each menu frame: it follows the bags and the number of
// parts. Every player's bag is on every copy, whatever place its player is in (items_between.hpp).
#include <array>
#include <optional>
#include <string>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/friends_rule.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// CONST. The one heading (Jep, 12-28: no names), and the quieter colour of the mockup.
constexpr char      kHeading[] = "Friends";
constexpr PlayerRgb kQuiet{206, 190, 164};
// CONST. From a row's top: the words' line in it (menudraw.cpp CalcCommonBrdDrawInfo's), and the heading over the first; the heading's middle from
// where the row's number ends.
constexpr float kWordsY = 5.0f, kHeadingY = -20.0f, kHeadingMiddle = 77.0f;
// CONST. Where a row's name begins from the board's left (the same routine's).
constexpr float kNameX = 38.0f;

struct Row {
    int   item_no = 0;
    int   number = 0; // the friends' (0: none shown)
    float name_w = 0.0f;
    float right = 0.0f, top = 0.0f, red = 0.0f; // as the board's draw had them
};
struct Board {
    std::array<Row, friends::kRows> row;
    std::string                     said;
};
// LOCAL, lifetime: process. The one make board of this copy: written by its menu frame and its draw, read by the draw. Never read by the step.
Board g_board;

Row *RowAt(int row) {
    return row >= 0 && row < friends::kRows ? &g_board.row[static_cast<std::size_t>(row)] : nullptr;
}

int Holds(PlayerNo player, int item_no) {
    if (keys::OneForAll(item_no)) { // (one list, everyone's: the maker has what they have)
        return 0;
    }
    struct Count {
        int item_no, held;
    } count{item_no, 0};
    WithBagInGame(player, [](void *arg) {
        auto &asked = *static_cast<Count *>(arg);
        asked.held = GetUserItemHaveNum(asked.item_no);
    }, &count);
    return count.held;
}

} // namespace
} // namespace coop

using namespace coop;

void CoopSeamMakeBoardItem(int row, int item_no) {
    if (Row *const at = RowAt(row)) {
        at->item_no = item_no;
    }
}

void CoopSeamMakeBoard(const MENUFORM_MAKEBRD_INFO *info, const int *name_widths) {
    const std::optional<PlayerNo>            maker = MenuOwner();
    std::array<friends::Need, friends::kRows> needs;
    for (int i = 0; i < friends::kRows; ++i) {
        const auto at = static_cast<std::size_t>(i);
        needs[at] = {info->line[i].kind != 0 ? g_board.row[at].item_no : 0, info->line[i].sub_num};
        g_board.row[at].name_w = static_cast<float>(name_widths[i]);
    }
    const std::array<int, friends::kRows> numbers = maker ? friends::Numbers(*maker, needs, roster::In, Holds) : std::array<int, friends::kRows>{};
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        g_board.row[i].number = numbers[i];
    }
}

void CoopSeamMakeBoardRow(int row, int right, int top, int red) {
    if (Row *const at = RowAt(row)) {
        at->right = static_cast<float>(right);
        at->top = static_cast<float>(top);
        at->red = static_cast<float>(red);
    }
}

void CoopSeamMakeBoardDrawn(float left) {
    std::string said;
    for (int i = 0; i < friends::kRows; ++i) {
        const Row &row = g_board.row[static_cast<std::size_t>(i)];
        if (row.number <= 0) {
            continue;
        }
        const std::string number = std::to_string(row.number);
        const float       name_end = left + kNameX + row.name_w;
        const auto        x = friends::PlaceOf(ui::TextWidth(number.c_str(), ui::TextSize::Board), name_end, row.red, row.right);
        if (!x) {
            said += " " + std::to_string(i + 1) + ":" + number + "=no-room";
            continue;
        }
        const ui::Box box = ui::Text(*x, row.top + kWordsY, number.c_str(), kQuiet, ui::TextSize::Board);
        said += " " + std::to_string(i + 1) + ":" + number + "=" + std::to_string(static_cast<int>(box.x)) + "+" + std::to_string(static_cast<int>(box.w)) +
                "(" + std::to_string(static_cast<int>(name_end)) + ".." + std::to_string(static_cast<int>(row.red)) + ")";
    }
    if (said.find('+') != std::string::npos) { // (a number was drawn)
        const Row &first = g_board.row.front();
        ui::Text(first.right - kHeadingMiddle - ui::TextWidth(kHeading, ui::TextSize::BoardHeading) / 2.0f, first.top + kHeadingY, kHeading, kQuiet,
                 ui::TextSize::BoardHeading);
    }
    if (said != g_board.said) { // (row:number=its left+its width(the name's end..the red number's left))
        g_board.said = said;
        LogLine("view: friends have:%s", said.empty() ? " none" : said.c_str());
    }
}
