// boot_row.cpp: the opening cards' row (debug\test\tests\test_boot_cards.py; s7-skip-cards). Jep, 2026-12-13. Test hook only:
// with DC2_BOOT_ROW unset nothing here runs.
// Lines (DC2_ROW_LOG, else stderr), each when what it says changes, at a frame's end: "row: boot mode frame=<f> loop=<PortLoopNo>
// title=<TitleInfo's mode once the title has made it, else -1>" (title 4: the copyright mode, the Level-5 movie; 1: the title
// screen), and "row: boot cards frame=<f> first=<f> last=<f> pressed=<f> taken=<0|1>" (view's BootCards: the frames the Sony
// text first and last asked for a press at, the frame a skip was pressed at, -1 none; taken: the title's copyright step left
// the movie out). Until the title screen first shows: then the row's lines are over.
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "coop/seam/coop_seam.hpp"

#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/view/view.hpp"

namespace {

// LOCAL, lifetime: process. The row's own bookkeeping: what it read of its environment and the lines it said last.
struct BootRow {
    bool        configured = false;
    bool        on = false;
    bool        done = false;
    std::string mode, cards;
    std::FILE  *log = stderr;
};
BootRow g_boot_row;

void Say(std::string &last, const char *kind, long long frame, const std::string &words) {
    if (words == last) {
        return;
    }
    last = words;
    std::fprintf(g_boot_row.log, "row: boot %s frame=%lld %s\n", kind, frame, words.c_str());
    std::fflush(g_boot_row.log);
}

} // namespace

namespace coop::testhooks {

void BootRowFrame(long long frame) {
    if (!g_boot_row.configured) {
        g_boot_row.configured = true;
        const char *row = std::getenv("DC2_BOOT_ROW");
        g_boot_row.on = row != nullptr && *row != 0 && *row != '0';
        if (const char *log = std::getenv("DC2_ROW_LOG"); g_boot_row.on && log != nullptr && *log) {
            if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
                g_boot_row.log = file;
            }
        }
    }
    if (!g_boot_row.on || g_boot_row.done) {
        return;
    }
    // (TitleInfo is the title's own block, made by its init: read only on the title's loop, and only until its screen shows)
    const int title = PortLoopNo == LOOP_TITLE && TitleInfo != nullptr ? TitleInfo->mode : -1;
    Say(g_boot_row.mode, "mode", frame, "loop=" + std::to_string(PortLoopNo) + " title=" + std::to_string(title));
    const BootCardsShown cards = BootCards();
    Say(g_boot_row.cards, "cards", frame,
        "first=" + std::to_string(cards.first_frame) + " last=" + std::to_string(cards.last_frame) + " pressed=" +
            std::to_string(cards.pressed_frame) + " taken=" + std::to_string(cards.taken ? 1 : 0));
    g_boot_row.done = title == TITLE_MODE_TITLE;
}

} // namespace coop::testhooks

// The event table --jump event: resolves its target in (recipe 2130, test_hooks.cpp ReadEventTable), read as the game reads it,
// so a datapack's file serves it: a USA copy's view_pal.txt is in our overlay pack, not in its disc's archive. The port's
// --jump is a developer's switch, so this needs no switch of a row's (discs-lobby, 2026-12-21).
bool CoopSeamEventTable(std::vector<std::uint8_t> *bytes) {
    const auto file = DataReadFind("event/view_pal.txt");
    return file && vfs::Read(*file, *bytes, std::numeric_limits<int>::max()) && !bytes->empty();
}
