// support.cpp: each player's own support character (support.hpp; setup-decisions 59, 156-160; DCO2-NEW-coop-s10-support-own). Jep, 2026-12-20.
// DC1 has no support characters (its answer is none); its rule for what is a player's own (the bag) is followed: a player's thing by
// its own record. The game reads the pick in one place for each of these, and here each reads every player's:
// - Adel's repair (156: the picker's bag only). RefreshNPCStatus (userdata.cpp) runs on the world's one townsfolk clock, as the
//   ask of the player whose menu refreshed it (asks.cpp), and repairs the bag in the globals for the pick in the globals; its
//   refill gives points to every townsperson not picked. The hours it counts are owed to every player in whose values were not in it: each one's own
//   run of the same routine follows in its own pass (its bag and pick in), with the clock set back by its hours and put back after,
//   and refills nothing; the world's run refills no townsperson any player picked (CoopSeamNpcPicked).
// - The weapon level point (158: Cedric, Gerald, Milane, Lin): the level-up's favour lines (moved unchanged into WeaponPickFavours,
//   recipe 2010) run for every player's pick; one that favours the weapon's kind gives the point, whoever levels it.
// - No two the same (160, the host setting of decision 59, ON by default: coop_settings.hpp support_unique): SetPartyCharaStatus, the
//   one routine every pick goes through (the talk's set_npc_party_status, a story's, the debug menu), refuses to make a townsperson
//   the support character of the player in while another player in has them (CoopSeamPartyStatus); the talk then goes on as the
//   game's own (its party menu shows the pick unchanged). A player new to the session starts with the pick in the globals unless
//   another player has it (StartBits): then with none.
// - Pau's map (159): the floor's load runs the game's three lines (recipe 2030) for the pick in the globals; here for each player who
//   comes onto the floor (bodies.cpp AwayNoMore), at its load or later, with its pick in. What the floor shows is the floor's
//   (minimap_reveal), so everyone on it sees it, and a floor nobody with Pau is on does not have it.
// - A story scene's change (160) is its starter's, though the scene runs as its hero's player (taker.cpp StoryHeld): the script's three
//   calls on the pick (recipe 2031) run with the starter's bits in, and a townsperson a script takes out of the party is nobody's pick.
// - The abilities (157): the menu tells the one used (view ability_acts.cpp) and every copy's step runs the game's own calls for it
//   (RunAbility); the four that act on both heroes run with the other hero out of reach (HeroAlone). Priest Bruno reaches the hero of every
//   player on the picker's floor (163): the game's own lines get up whoever has no life there, and a floor with nobody down refuses.
//   A fallen picker's menu is closed: the choice on its own box (view down_box.cpp; MayReviveSelf) is told as the same act.
// With nobody in every seam is the game's line.
#include "coop/players/support.hpp"

#include <algorithm>
#include <cstring>
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop::support {
namespace {

// SHARED, lifetime: tick (made by the world's refresh and used up by the owed runs that follow it in the same asks, asks.cpp
// RunWorldAsks: nothing outlives the call; sum: none). own_run: an owed run is in the routine now.
struct Support {
    int  owed[kMaxPlayers] = {};
    bool own_run = false;
};
Support g_support;

// SHARED, lifetime: tick (around one script call that runs alike on every copy). A script's call on the pick is open; swapped: with the
// event's starter's bits in the game's party, the bits that were there kept.
struct ScriptCall {
    bool                    open = false;
    std::optional<PlayerNo> starter;
    unsigned                kept = 0;
};
ScriptCall g_script;

bool AnyIn() {
    return roster::LowestIn().has_value();
}

// CONST: the game's file-static lines, moved whole into routines (recipes 2030, 2032) and handed in by their file: Pau's three at each
// floor's load, before anyone stands on it; the four abilities' on both heroes every frame by the frame loop's step (used: whether they did
// anything, as the menu's). The same functions every time and on every copy of a build.
struct Handed {
    void (*reveal)(DNG_BATTLE_AREA *area) = nullptr;
    void (*cure)(int &used) = nullptr;
    void (*heal)(int &used) = nullptr;
    void (*revive)(int &used) = nullptr;
    void (*power)(int &used) = nullptr;
};
Handed g_handed;

// The player's bits now, also inside a script's call.
unsigned BitsOf(PlayerNo player) {
    if (g_script.starter) {
        return *g_script.starter == player ? swap::LivePartyBits() : swap::Live(player) ? g_script.kept : swap::PartyBitsOf(player);
    }
    return swap::PartyBitsOf(player);
}

void PutBitsOf(PlayerNo player, unsigned bits) {
    if (g_script.starter && *g_script.starter == player) {
        swap::PutLivePartyBits(bits);
    } else if (g_script.starter && swap::Live(player)) {
        g_script.kept = bits;
    } else {
        swap::SetPartyBits(player, bits);
    }
}

// The player whose pick the globals hold now.
bool PickIn(PlayerNo player) {
    return g_script.starter ? *g_script.starter == player : swap::Live(player);
}

// Whether the ability of the player's support character npc reaches the person: the player's own hero, and for Priest Bruno the hero of
// every player on its floor (163).
bool Reaches(PlayerNo player, int npc, int person) {
    for (PlayerNo reached : AllPlayers()) {
        const bool friends = npc == PARTY_NPC_PRIEST_BRUNO && roster::In(reached) && !SwitchOn(TestSwitch::kBrunoOwnOnly) &&
                             (InPlace(reached) || SwitchOn(TestSwitch::kBrunoAnyFloor));
        const std::optional<HeroId> hero = reached == player || friends ? roster::PersonOf(reached) : std::nullopt;
        if (hero && hero->chr_no() == person) {
            return true;
        }
    }
    return false;
}

bool Unique() {
    return SupportUnique() && !SwitchOn(TestSwitch::kSupportSameAllowed);
}

// The player who has that townsperson beside the one whose pick is in; nothing: nobody.
std::optional<PlayerNo> HolderBeside(int chara) {
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player) && !PickIn(player) && (BitsOf(player) & (1u << (chara - 1))) != 0) {
            return player;
        }
    }
    return std::nullopt;
}

} // namespace

int PickOf(PlayerNo player) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return -1;
    }
    const unsigned live = swap::LivePartyBits();
    swap::PutLivePartyBits(swap::PartyBitsOf(player));
    const int pick = user->NowPartyCharaID(); // (the game's own)
    swap::PutLivePartyBits(live);
    return pick;
}

bool TakenByAnother(int npc) {
    CUserDataManager *user = GetUserDataMan();
    if (!AnyIn() || !Unique() || user == nullptr || npc < 1 || npc > 32) {
        return false;
    }
    CoopSeamScriptPick(1); // (whose pick it is, as the script's own calls on the pick read and set it)
    const bool taken = user->NowPartyCharaID() != PARTY_NPC_LIN && HolderBeside(npc).has_value();
    CoopSeamScriptPick(0);
    return taken;
}

bool Owed(PlayerNo player) {
    return g_support.owed[player.row()] > 0;
}

void RunOwedRefresh(PlayerNo player) {
    int &hours = g_support.owed[player.row()];
    CUserDataManager *user = GetUserDataMan();
    CSaveData        *save = GetSaveData();
    if (hours <= 0 || user == nullptr || save == nullptr || SwitchOn(TestSwitch::kSupportAskerOnly)) {
        hours = 0;
        return;
    }
    const int   day = user->npc_refresh_day;
    const float hour = user->npc_refresh_hour;
    const auto  unk = user->unk_44dc8;
    // The clock set back by the hours owed and half an hour, so the routine's whole hours are exactly the owed ones.
    int   back_day = save->day;
    float back = save->now_time - (static_cast<float>(hours) + 0.5f);
    while (back < 0.0f) {
        back += 24.0f;
        --back_day;
    }
    user->npc_refresh_day = back_day;
    user->npc_refresh_hour = back;
    g_support.own_run = true;
    user->RefreshNPCStatus(0); // the game's own, with the player's bag and pick in
    g_support.own_run = false;
    user->npc_refresh_day = day;
    user->npc_refresh_hour = hour;
    user->unk_44dc8 = unk;
    hours = 0;
}

unsigned StartBits(PlayerNo player, unsigned live) {
    if (!Unique()) {
        return live;
    }
    for (PlayerNo holder_of_pick : AllPlayers()) {
        if (holder_of_pick != player && roster::In(holder_of_pick) && (swap::PartyBitsOf(holder_of_pick) & live) != 0) {
            return 0;
        }
    }
    return live;
}

void FloorReveals(PlayerNo player) {
    CBattleCharaInfo *info = GetBattleCharaInfo();
    if (DngMainScene == nullptr || info == nullptr || g_handed.reveal == nullptr || SwitchOn(TestSwitch::kSupportMapLoader)) {
        return;
    }
    const s16 kept = info->now_npc;
    info->now_npc = static_cast<s16>(PickOf(player));
    g_handed.reveal(&DngMainScene->battle_area); // the game's own three lines
    info->now_npc = kept;
}

bool MayReviveSelf(PlayerNo player) {
    CUserDataManager           *user = GetUserDataMan();
    const std::optional<HeroId> hero = roster::PersonOf(player);
    if (user == nullptr || !hero || BattleAreaScene == nullptr || SwitchOn(TestSwitch::kBrunoNoChoice)) {
        return false;
    }
    return PickOf(player) == PARTY_NPC_PRIEST_BRUNO && (BattleAreaScene->floor_status & DNG_FLOOR_DISABLE_ITEMS) == 0 && // (the page's boss floor)
           user->GetHp(hero->chr_no()) < 1.0f && // (whom his lines get up; a form's hero turned to stone they do not)
           (user->UseNpcAbility(PARTY_NPC_PRIEST_BRUNO, kReviveCommand, 0) != 0 || SwitchOn(TestSwitch::kBrunoGaugeAny));
}

HeroAlone::HeroAlone(PlayerNo player, int npc) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !roster::In(player) || SwitchOn(TestSwitch::kSupportAbilityParty)) {
        return;
    }
    for (int person = 0; person < kPersons; ++person) {
        if (Reaches(player, npc, person)) {
            continue;
        }
        CHARA_DATA &data = user->chara_data[person];
        Kept       &kept = kept_[person];
        kept.kept = true;
        kept.life = data.hp.now;
        kept.conditions = data.status_attr;
        std::copy(std::begin(data.status_time), std::end(data.status_time), kept.times);
        data.hp.now = npc == PARTY_NPC_OLIVIE ? 0.0f : data.hp.max;
        data.status_attr = 0;
    }
}

HeroAlone::~HeroAlone() {
    CUserDataManager *user = GetUserDataMan();
    for (int person = 0; user != nullptr && person < kPersons; ++person) {
        const Kept &kept = kept_[person];
        if (kept.kept) {
            CHARA_DATA &data = user->chara_data[person];
            data.hp.now = kept.life;
            data.status_attr = kept.conditions;
            std::copy(std::begin(kept.times), std::end(kept.times), data.status_time);
        }
    }
}

void RunAbility(PlayerNo player, const PlayerAct &act, CGameDataUsed *item) {
    CUserDataManager *user = GetUserDataMan();
    const int         npc = act.quantity, command = act.b.no;
    if (user == nullptr || command < 0 || command > 2 || PickOf(player) != npc || user->UseNpcAbility(npc, command, 0) == 0) {
        LogLine("players: player %d's support character %d uses nothing: not its pick, or too few points", player.number(), npc);
        return; // (not as the menu saw it: the world's stands)
    }
    AbilityNote note;
    std::memcpy(&note, act.note.data(), sizeof note);
    int used = 1;
    switch (npc) { // (each case the game's own call or lines, menuchr.cpp CHR_CNG_ACTION_USE_ABILITY)
        case PARTY_NPC_CEDRIC:
            if (command == 2) {
                user->robo_data.AddPoint(999.0f);
            } else if (item != nullptr) {
                item->Repair(999);
            }
            break;
        case PARTY_NPC_JULIA:
            if (ActiveMonster != nullptr) {
                ActiveMonster->SetNearAreaPiyori(350.0f);
            }
            break;
        case PARTY_NPC_DR_DELL:
        case PARTY_NPC_MINA:
        case PARTY_NPC_PRIEST_BRUNO:
        case PARTY_NPC_OLIVIE: {
            const HeroAlone alone(player, npc);
            used = npc == PARTY_NPC_DR_DELL || npc == PARTY_NPC_MINA ? 1 : 0; // (as the menu: these two act once it has seen a hero who needs it, the others say it themselves)
            if (void (*const lines)(int &) = npc == PARTY_NPC_DR_DELL ? g_handed.cure : npc == PARTY_NPC_MINA ? g_handed.heal :
                                             npc == PARTY_NPC_PRIEST_BRUNO ? g_handed.revive : g_handed.power) {
                lines(used);
            }
            break;
        }
        case PARTY_NPC_FERDINAND:
        case PARTY_NPC_AUNT_POLLY:
        case PARTY_NPC_ERIK:
        case PARTY_NPC_FABIO:
        case PARTY_NPC_GRANNY_ROSA: user->GetItem(note.item, note.count); break;
        default: break; // (Parn's: the way out is the menu's close's, ActKind::kLeave)
    }
    if (used != 0) {
        user->UseNpcAbility(npc, command, 1);
    }
    LogLine("players: player %d's support character %d, ability %d: %s", player.number(), npc, command, used != 0 ? "used" : "nothing to do");
}

void ResetScript(PlayerNo player) {
    if (g_script.starter && *g_script.starter == player) {
        swap::PutLivePartyBits(g_script.kept);
        g_script = {};
    }
}

void ResetSupport(PlayerNo player) {
    g_support.owed[player.row()] = 0;
}

} // namespace coop::support

using namespace coop;

void CoopSeamNpcRefreshHours(int hours) {
    if (support::AnyIn() && !support::g_support.own_run && hours > 0) {
        for (PlayerNo player : AllPlayers()) {
            if (roster::In(player) && !swap::Live(player)) {
                support::g_support.owed[player.row()] += hours;
            }
        }
    }
}

int CoopSeamNpcPicked(int chara) {
    if (support::g_support.own_run) {
        return 1; // (the refill is the world's run's alone)
    }
    if (!support::AnyIn() || chara < 1 || chara > 32) {
        return 0;
    }
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player) && ((swap::PartyBitsOf(player) >> (chara - 1)) & 1u) != 0) {
            return 1;
        }
    }
    return 0;
}

void CoopSeamWeaponPickFavours(void (*favours)(int &, int, int), int *favoured, int pick, int item_type) {
    favours(*favoured, pick, item_type); // (the game's line: the pick in the globals)
    if (!support::AnyIn() || SwitchOn(TestSwitch::kSupportLevelOwn)) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player) && !swap::Live(player)) {
            int one = 0;
            favours(one, support::PickOf(player), item_type);
            *favoured = *favoured != 0 || one != 0 ? 1 : 0;
        }
    }
}

int CoopSeamPartyStatus(int chara, int status) {
    if (!support::AnyIn() || chara < 1 || chara > 32) {
        return 0;
    }
    const unsigned bit = 1u << (chara - 1);
    if ((status & PARTY_CHARA_STATUS_IN_PARTY) == 0) {
        for (PlayerNo player : AllPlayers()) { // (a script sends a townsperson home, or away for good: nobody's pick any more)
            if (support::g_script.open && status != PARTY_CHARA_STATUS_JOIN && roster::In(player) && !support::PickIn(player) &&
                (support::BitsOf(player) & bit) != 0) {
                support::PutBitsOf(player, support::BitsOf(player) & ~bit);
            }
        }
        return 0;
    }
    if (!support::Unique()) {
        return 0;
    }
    if (const std::optional<PlayerNo> holder = support::HolderBeside(chara)) {
        LogLine("players: townsperson %d is player %d's support character: not a second player's (decision 160)", chara, holder->number());
        return 1;
    }
    return 0;
}

void CoopSeamScriptPick(int open) {
    support::ScriptCall &call = support::g_script;
    if (open != 0) {
        const std::optional<PlayerNo> starter = support::AnyIn() ? EventStarterNow() : std::nullopt;
        call = {};
        call.open = support::AnyIn();
        if (starter && !swap::Live(*starter) && !SwitchOn(TestSwitch::kSupportStoryHero)) {
            const unsigned bits = swap::PartyBitsOf(*starter);
            call.kept = swap::LivePartyBits();
            call.starter = starter;
            swap::PutLivePartyBits(bits);
        }
        return;
    }
    if (call.starter) {
        const unsigned bits = swap::LivePartyBits();
        const PlayerNo starter = *call.starter;
        swap::PutLivePartyBits(call.kept);
        call = {};
        swap::SetPartyBits(starter, bits);
    }
    call = {};
}

void CoopSeamFloorPickReveal(void (*reveal)(DNG_BATTLE_AREA *), DNG_BATTLE_AREA *area) {
    support::g_handed.reveal = reveal;
    if (!support::AnyIn() || SwitchOn(TestSwitch::kSupportMapLoader)) {
        reveal(area); // (the game's line; with players in, each one's as it comes onto the floor: FloorReveals)
    }
}

void CoopSeamAbilities(void (*cure)(int &used), void (*heal)(int &used), void (*revive)(int &used), void (*power)(int &used)) {
    support::g_handed.cure = cure;
    support::g_handed.heal = heal;
    support::g_handed.revive = revive;
    support::g_handed.power = power;
}
