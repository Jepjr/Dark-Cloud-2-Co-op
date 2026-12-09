// mod_save_row.cpp: a mod of the row's own that keeps values with the save, through the one public header (state mod_door.hpp;
// test_mod_save.py). Jep, 2026-12-23.
// DC2_ROW_MOD_SAVE="<tick>:<n1>/<n2>;...": a count for each player and one for the world, both from 1 and kept with the save, and an act that
// adds to them. At each tick every player of the row says it from its menu's scope, by the call a mod makes: its number for itself, and for the
// world too. "row: mod save adds player=<n> tick=<t> taken=<0|1>"; every 10th tick "row: mod save tick=<t> own=<p1>/<p2>.. world=<n>".
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "coop/core/player_types.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/mod_door.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

struct Earned {
    std::int32_t count;
};
// Both LOCAL, lifetime: process, by our marks: a stranger's variables, which no list of ours knows (as mod_row.cpp's).
// LOCAL, lifetime: process. The count for each player.
struct RowEarned {
    std::int32_t count = 1;
};
RowEarned g_mod_earned;
// LOCAL, lifetime: process. The count for the world.
struct RowBuilt {
    std::int32_t count = 1;
};
RowBuilt g_mod_built;
// LOCAL, lifetime: process. The row's setup: nullptr, no such row.
const char *g_mod_save_row = nullptr;

void OnEarned(coop::PlayerNo, const Earned &earned) {
    if (earned.count < 0 || earned.count > 1000) {
        return;
    }
    g_mod_earned.count += earned.count;
    g_mod_built.count += earned.count;
}

} // namespace

void coop::testhooks::ModSaveRowStart() {
    g_mod_save_row = std::getenv("DC2_ROW_MOD_SAVE");
    if (g_mod_save_row == nullptr) {
        return;
    }
    const bool own = mods::Say(mods::Value("row.save:earned", g_mod_earned, mods::Whose::kPlayer, mods::Lasts::kSave));
    const bool world = mods::Say(mods::Value("row.save:built", g_mod_built, mods::Whose::kWorld, mods::Lasts::kSave));
    const bool act = mods::Say(mods::Act("row.save:earns", OnEarned));
    g_mod_save_row = own && world && act ? g_mod_save_row : nullptr;
}

void coop::testhooks::ModSaveRowFrame(long long row_tick, void (*say)(const std::string &)) {
    if (g_mod_save_row == nullptr) {
        return;
    }
    for (std::string_view left = g_mod_save_row; !left.empty();) {
        const std::size_t end = left.find(';');
        const std::string one(left.substr(0, end));
        left = end == left.npos ? std::string_view() : left.substr(end + 1);
        char       *at = nullptr;
        const bool  now = std::strtoll(one.c_str(), &at, 10) == row_tick;
        for (PlayerNo player : AllPlayers()) {
            if (!now || (*at != ':' && *at != '/')) {
                break;
            }
            const Earned earned{static_cast<std::int32_t>(std::strtol(at + 1, &at, 10))};
            if (!roster::In(player)) {
                continue;
            }
            CoopSeamRandLocal(static_cast<int>(RandScope::kMenu));
            const bool taken = mods::Do(player, "row.save:earns", earned);
            CoopSeamRandLocalEnd(static_cast<int>(RandScope::kMenu));
            say("row: mod save adds player=" + std::to_string(player.number()) + " tick=" + std::to_string(row_tick) + " taken=" + (taken ? "1" : "0"));
        }
    }
    if (row_tick % 10 != 0) {
        return;
    }
    std::string counts;
    for (PlayerNo player : AllPlayers()) {
        const unsigned char *from = swap::ValueAt(player, &g_mod_earned);
        std::int32_t         count = -1;
        if (from != nullptr) {
            __builtin_memcpy(&count, from, sizeof count);
        }
        counts += (counts.empty() ? "" : "/") + std::to_string(count);
    }
    say("row: mod save tick=" + std::to_string(row_tick) + " own=" + counts + " world=" + std::to_string(g_mod_built.count));
}
