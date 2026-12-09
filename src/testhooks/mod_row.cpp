// mod_row.cpp: a mod of the row's own, through the one public header (state mod_door.hpp; test_mod_door.py). Jep, 2026-12-21.
// DC2_ROW_MOD=<c>:<f>[:save[:<n>]]: registered at the copy's start, as a mod's own start would: a count for each player and one for the world, both for
// the session (":save": kept with the save), and an act that adds to them. From its menu's scope, by the call a mod makes, each copy's first player says acts at:
//   - the group's frame <f>, with everyone together: copy c's player 5 for itself and for the world
//   - copy c's first frame cut off (DC2_ROW_CABLE): copy c's player 7 for itself and for the world; the copy it was cut from, as it holds
//     that player: its own player 100 for itself alone
//   - with <n>, a copy that is not c, at its link's first frame here (a friend who comes to c's world): its player <n> for itself alone
// "row: mod says copy=<c> frame=<f> own=<n> world=<n> taken=<0|1>"; each copy as they change "row: mod frame=<f> own=<p1>/<p2>.. world=<n>";
// and once "row: mod step taken=<0|1>": the call made outside every scope of the copy's own, as a mod's step code would make it.
// Unlinked with nobody in (DC2_LINK_ROW and DC2_LOCAL_PLAYERS unset): "row: mod alone says taken=<0|1>", "row: mod alone tick=<t> own=<n> world=<n>".
// DC2_ROW_FORM_ALONE=<badge>: the badge mod's shot (players form_shot.hpp) in the plain game, with nobody in: from the first row tick on it is on,
// the save has Monica and that badge, and the pads do the rest as a player's would (L3 to Monica, R3 to the monster). Each tick the body is one:
// "row: form alone tick=<t> monster=<id> prog=<p> effects=<how many of the forms' run>".
// DC2_ROW_MOD_PACE=<f>:<p>:<n>[:<d>]: a mod that uses the named numbers (players mod_numbers.hpp): at the group's frame <f> the session's
// leader, from its menu's scope, says the act that sets player <p>'s own walk speed to <n> thousandths, and the damage it takes to <d>. Each
// copy, as they change: "row: mod walk frame=<f> <p1's>/<p2's>/..", "row: mod hurt frame=<f> .." the damage's, and "row: mod lock frame=<f>
// .." whose body is locked on to a monster (1; -: no body here).
#include <cstdio>
#include <cstdlib>
#include <string>

#include "coop/core/player_types.hpp"
#include "coop/link/link.hpp"
#include "coop/players/form_shot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/mod_numbers.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/mod_door.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

struct Adds {
    std::int32_t own;
    std::int32_t world;
};
// Both LOCAL, lifetime: process, by our marks: a stranger's variables, which no list of ours knows. The door alone makes them the
// session's: exchanged, summed, carried and reset.
// LOCAL, lifetime: process. The count for each player.
struct RowOwn {
    std::int32_t count = 1;
};
RowOwn g_mod_own;
// LOCAL, lifetime: process. The same, of the place.
struct RowStay {
    std::int32_t count = 1;
};
RowStay g_mod_place;
// LOCAL, lifetime: process. The count for the world.
struct RowWorld {
    std::int32_t count = 1;
};
RowWorld g_mod_world;

// LOCAL, lifetime: process. The row's setup and what it did.
struct ModRow {
    int         copy = 0;
    long long   frame = 0;
    int         comes = 0; // <n>
    bool        together = false, apart = false, step = false;
    std::string said;
};
ModRow g_mod_row;

struct Pace {
    std::int32_t player;
    std::int32_t walk;
    std::int32_t hurt; // (0: none of its own)
};
// LOCAL, lifetime: process. The numbers' row: its setup and what it did.
struct PaceRow {
    long long   frame = -1; // (-1: none)
    Pace        pace{};
    bool        said = false;
    std::string walk, hurt, lock;
};
PaceRow g_pace_row;

void OnPace(coop::PlayerNo player, const Pace &pace) {
    const auto whose = coop::PlayerNo::FromNumber(pace.player);
    if (whose && coop::mods::Leads(player)) { // (a setting one person picks is the host's)
        coop::mods::SetNumber(*whose, coop::mods::Number::kWalkSpeed, pace.walk);
        coop::mods::SetNumber(*whose, coop::mods::Number::kDamageTaken, pace.hurt);
    }
}

void PaceRowStart() {
    const char *row = std::getenv("DC2_ROW_MOD_PACE");
    if (row == nullptr || std::sscanf(row, "%lld:%d:%d:%d", &g_pace_row.frame, &g_pace_row.pace.player, &g_pace_row.pace.walk, &g_pace_row.pace.hurt) < 3) {
        g_pace_row.frame = -1;
        return;
    }
    coop::mods::UseNumbers();
    if (!coop::mods::Say(coop::mods::Act("row.mod:pace", OnPace))) {
        g_pace_row.frame = -1;
    }
}

void PaceRowFrame(void (*say)(const std::string &), coop::PlayerNo own, long long frame) {
    if (g_pace_row.frame < 0) {
        return;
    }
    if (!g_pace_row.said && frame >= g_pace_row.frame) {
        g_pace_row.said = true;
        if (coop::mods::Leads(own)) {
            CoopSeamRandLocal(static_cast<int>(coop::RandScope::kMenu));
            const bool taken = coop::mods::Do(own, "row.mod:pace", g_pace_row.pace);
            CoopSeamRandLocalEnd(static_cast<int>(coop::RandScope::kMenu));
            say("row: mod pace said frame=" + std::to_string(frame) + " taken=" + (taken ? "1" : "0"));
        }
    }
    const auto each = [&](const char *what, std::string &last, auto of) {
        std::string all;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            all += (all.empty() ? "" : "/") + of(player);
        }
        if (all != last) {
            last = all;
            say(std::string("row: mod ") + what + " frame=" + std::to_string(frame) + " " + all);
        }
    };
    each("walk", g_pace_row.walk, [](coop::PlayerNo player) { return std::to_string(coop::mods::NumberOf(player, coop::mods::Number::kWalkSpeed)); });
    each("hurt", g_pace_row.hurt, [](coop::PlayerNo player) { return std::to_string(coop::mods::NumberOf(player, coop::mods::Number::kDamageTaken)); });
    each("lock", g_pace_row.lock, [](coop::PlayerNo player) {
        const CActionChara *const body = coop::BodyOf(player);
        return std::string(body == nullptr ? "-" : body->lock_on != 0 ? "1" : "0");
    });
}

void OnAdds(coop::PlayerNo, const Adds &adds) {
    if (adds.own < 0 || adds.own > 1000 || adds.world < 0 || adds.world > 1000) {
        return;
    }
    g_mod_own.count += adds.own;
    g_mod_place.count += adds.own;
    g_mod_world.count += adds.world;
}

} // namespace

void coop::testhooks::ModRowStart() {
    PaceRowStart();
    const char *row = std::getenv("DC2_ROW_MOD");
    char        kept[8] = "";
    if (row == nullptr || std::sscanf(row, "%d:%lld:%7[a-z]:%d", &g_mod_row.copy, &g_mod_row.frame, kept, &g_mod_row.comes) < 2) {
        g_mod_row.copy = 0;
        return;
    }
    const mods::Lasts lasts = std::string(kept) == "save" ? mods::Lasts::kSave : mods::Lasts::kSession;
    const bool own = mods::Say(mods::Value("row.mod:own", g_mod_own, mods::Whose::kPlayer, lasts));
    const bool world = mods::Say(mods::Value("row.mod:world", g_mod_world, mods::Whose::kWorld, lasts));
    const bool act = mods::Say(mods::Act("row.mod:adds", OnAdds));
    const bool place = mods::Say(mods::Value("row.mod:place", g_mod_place, mods::Whose::kPlayer, mods::Lasts::kPlace));
    g_mod_row.copy = own && world && act && place ? g_mod_row.copy : 0;
}

// The lines of a game with nobody in go to the row log by its own name: the players' row opens it only when it seats someone, and its lines go to
// the console until then, which no row reads. Opened and closed for each line, as heap_count.cpp's: nothing held.
static void SayAlone(const std::string &line) {
    const char *path = std::getenv("DC2_ROW_LOG");
    std::FILE  *log = path != nullptr ? std::fopen(path, "a") : nullptr;
    std::fprintf(log != nullptr ? log : stderr, "%s\n", line.c_str());
    if (log != nullptr) {
        std::fclose(log);
    }
}

void coop::testhooks::FormRowAlone(long long row_tick) {
    const char       *badge = std::getenv("DC2_ROW_FORM_ALONE");
    CUserDataManager *user = GetUserDataMan();
    if (badge == nullptr || row_tick < 1 || roster::LowestIn() || link::Status().linked || user == nullptr) {
        return;
    }
    if (!FormShotAlone()) {
        SetFormShotAlone(true);
        DebugFlag = 0; // (a moment reached by a jump keeps it on, and R3 then opens the debug menu: dng_main.cpp:3489; as DC2_ROW_DEBUG_OFF)
        user->JoinPartyMember(USER_CHARA_MONICA);
        user->JoinPartyMember(USER_CHARA_MONSTER);
        user->GetItemNotOver(ITEM_ID_BADGE_BOX, 1); // (first: the game's pickup of a box empties it, userdata.cpp:4074)
        user->monster_box.EnableChange(std::atoi(badge));
        user->monster_box.AllCure();
        user->monster_id = user->monster_box.GetMonsterBajjiData(std::atoi(badge))->monster_id;
        user->EnableCharaChange(USER_CHARA_MONICA);
        user->EnableCharaChange(USER_CHARA_MONSTER);
    }
    if (MainChara__2 == nullptr || MainChara__2->move_type != ACTION_MOVE_MONSTER) {
        return;
    }
    int effects = 0;
    for (const _EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr; effect = effect->next) {
        effects += effect->texb == kFormEffectBlock ? 1 : 0;
    }
    SayAlone("row: form alone tick=" + std::to_string(row_tick) + " monster=" + std::to_string(static_cast<int>(user->monster_id)) +
             " prog=" + std::to_string(static_cast<int>(MainChara__2->prog)) + " effects=" + std::to_string(effects));
}

// With no link and nobody in, the plain game: the act said at row tick <f>, by the one who plays.
void coop::testhooks::ModRowAlone(long long row_tick) {
    ModRow &row = g_mod_row;
    if (row.copy == 0 || row_tick < row.frame || roster::LowestIn() || link::Status().linked) {
        return;
    }
    if (!row.together) {
        row.together = true;
        CoopSeamRandLocal(static_cast<int>(RandScope::kMenu));
        const bool taken = mods::Do(*PlayerNo::FromNumber(1), "row.mod:adds", Adds{5, 5});
        CoopSeamRandLocalEnd(static_cast<int>(RandScope::kMenu));
        SayAlone(std::string("row: mod alone says taken=") + (taken ? "1" : "0"));
    }
    if (const std::string counts = std::to_string(g_mod_own.count) + " world=" + std::to_string(g_mod_world.count); counts != row.said) {
        row.said = counts;
        SayAlone("row: mod alone tick=" + std::to_string(row_tick) + " own=" + counts);
    }
}

void coop::testhooks::ModRowFrame(void (*say)(const std::string &)) {
    ModRow                       &row = g_mod_row;
    const link::Now               now = link::Status();
    const std::optional<PlayerNo> own = FirstHere();
    if (own && now.linked) {
        PaceRowFrame(say, *own, now.next - 1);
    }
    if (row.copy == 0 || !own || !now.linked) {
        return;
    }
    const auto says = [&](Adds adds) {
        CoopSeamRandLocal(static_cast<int>(RandScope::kMenu));
        const bool taken = mods::Do(*own, "row.mod:adds", adds);
        CoopSeamRandLocalEnd(static_cast<int>(RandScope::kMenu));
        say("row: mod says copy=" + std::to_string(ThisCopy()) + " frame=" + std::to_string(now.next - 1) + " own=" + std::to_string(adds.own) +
            " world=" + std::to_string(adds.world) + " taken=" + (taken ? "1" : "0"));
    };
    const bool its = ThisCopy() == row.copy;
    if (!row.step && now.next > 1) {
        row.step = true;
        say(std::string("row: mod step taken=") + (mods::Do(*own, "row.mod:adds", Adds{1000, 1000}) ? "1" : "0"));
    }
    if (its && !row.together && !now.arriving && now.next - 1 >= row.frame) {
        row.together = true;
        says(Adds{5, 5});
    }
    if (!its && !row.together && row.comes > 0) { // (before the counts' line below, which so has them as they came)
        row.together = true;
        says(Adds{row.comes, 0});
    }
    if (!row.apart && row.comes == 0 && now.next - 1 > row.frame && (its ? now.cut_off : now.counts.silence_holds > 0)) {
        row.apart = true;
        says(its ? Adds{7, 7} : Adds{100, 0});
    }
    std::string counts, places;
    for (PlayerNo player : AllPlayers()) {
        const auto held = [&](const void *variable) {
            const unsigned char *from = swap::ValueAt(player, variable);
            std::int32_t         count = -1;
            if (from != nullptr) {
                __builtin_memcpy(&count, from, sizeof count);
            }
            return std::to_string(count);
        };
        counts += (counts.empty() ? "" : "/") + held(&g_mod_own);
        places += (places.empty() ? "" : "/") + held(&g_mod_place);
    }
    counts += " world=" + std::to_string(g_mod_world.count) + " place=" + places;
    if (counts != row.said) {
        row.said = counts;
        say("row: mod frame=" + std::to_string(now.next - 1) + " own=" + counts);
    }
}
