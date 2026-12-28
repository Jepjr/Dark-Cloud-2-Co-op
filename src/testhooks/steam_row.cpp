// steam_row.cpp: the row of a join through a Steam friend (debug\test\tests\test_steam_join.py; s7-steam-join). Jep, 2026-12-26.
// Test hook only: with DC2_LOBBY_STEAM unset nothing here runs, and a row's copy has no Steam at all (transport MayUseSteam).
//   DC2_LOBBY_STEAM=<python>|<script>  Steam's helper is that script (debug\test\steam_stub.py: the pipe as dc2steam.exe speaks it, the
//                            other copy its friend), set up and running; the copy runs on the real-time clock from the first frame
//                            its friends list or its Steam row is on (the helper and the punch live in real time)
// Line (DC2_ROW_LOG), when what it says changes: "row: lobby steam frame=<f> ready=<0|1 set up and running> invites=<off|opening|
// setup|open-steam|waiting|on|full> stage=<none|joining|code|refused> friends=<name|...; - none> shut=<the title's dim rows, 0|1|...>".
#include <cstdio>
#include <cstdlib>
#include <string>

#include "coop/link/steam_link.hpp"
#include "coop/lobby/steam.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/view/view.hpp"

namespace {

// LOCAL, lifetime: process. The row's own bookkeeping.
struct SteamRow {
    bool        configured = false;
    bool        on = false;
    bool        paced = false;
    std::string said;
    std::FILE  *log = stderr;
};
SteamRow g_steam_row;

void Configure() {
    g_steam_row.configured = true;
    const char       *text = std::getenv("DC2_LOBBY_STEAM");
    const std::string helper = text != nullptr ? text : "";
    const std::size_t bar = helper.find('|');
    if (bar == std::string::npos) {
        return;
    }
    g_steam_row.on = true;
    coop::transport::SteamDoorOptions options;
    options.helper.helper = helper.substr(0, bar);
    options.helper.script = helper.substr(bar + 1);
    options.helper.api = options.helper.script; // (a file that is there; the stub loads none)
    options.running = true;
    coop::link::SetSteamDoorChoice(options);
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_steam_row.log = file;
        }
    }
}

} // namespace

namespace coop::testhooks {

void SteamRowFrame(long long frame) {
    SteamRow &r = g_steam_row;
    if (!r.configured) {
        Configure();
    }
    if (!r.on) {
        return;
    }
    const TitleShown &title = TitleRowsShown();
    if (!r.paced && (title.level == TitleLevel::kFriends || lobby::SteamInvitesWanted())) {
        r.paced = true;
        ClockSetUnbounded(false);
    }
    constexpr const char *kInvites[] = {"off", "opening", "setup", "open-steam", "waiting", "on", "full"};
    constexpr const char *kStages[] = {"none", "joining", "code", "refused"};
    const SteamDoorNow   &now = lobby::Steam();
    std::string           friends, shut;
    for (const SteamFriend &f : now.friends) {
        friends += (friends.empty() ? "" : "|") + f.name;
    }
    for (int row = 0; row < title.rows && row < kTitleRowsMost; ++row) {
        shut += std::string(row ? "|" : "") + (title.dim[row] ? "1" : "0");
    }
    const std::string words = "ready=" + std::to_string(now.set_up && now.running ? 1 : 0) + " invites=" + kInvites[static_cast<int>(now.invites)] +
                              " stage=" + kStages[static_cast<int>(now.stage)] + " friends=" + (friends.empty() ? "-" : friends) + " shut=" + shut;
    if (words != r.said) {
        r.said = words;
        std::fprintf(r.log, "row: lobby steam frame=%lld %s\n", frame, words.c_str());
        std::fflush(r.log);
    }
}

} // namespace coop::testhooks
