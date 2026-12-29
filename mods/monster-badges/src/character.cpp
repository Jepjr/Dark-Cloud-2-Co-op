// character.cpp: a badge is a character of its own: its health is the badge's own gauge, it has no time limit, and it needs nobody else to be
// there. From the restarted project's mod; its changed lines are hooks here. Jep, 2026-12-28.
#include <algorithm>
#include <span>
#include <string>

#include "dng_main.hpp"
#include "mainloop.hpp"
#include "menuchr.hpp"
#include "mods/monster-badges/hooks.hpp"
#include "nd_meswin.hpp"
#include "userdata.hpp"

namespace {

constexpr int kStarters[] = {1, 4}; // the badges a game begins with, by their numbers in the box

std::span<MOS_CHANGE_PARAM> Badges(CUserDataManager &user) {
    return std::span(user.monster_box.monster).first(MOS_SELECT_BADGE_KIND_NUM);
}

bool MonicaIsHere(CUserDataManager &user) {
    return (user.GetNowPartyMember() & (1 << USER_CHARA_MONICA)) != 0;
}

bool MonicaCanPlay(CUserDataManager &user) {
    return MonicaIsHere(user) && user.chara_data[USER_CHARA_MONICA].hp.now > 0.0f;
}

// A badge cannot be given more health, so each may always have the average of what Max and Monica may have.
void GrowWithHeroes(CUserDataManager &user) {
    const float most = (user.chara_data[USER_CHARA_MAX].hp.max + user.chara_data[USER_CHARA_MONICA].hp.max) / 2.0f;
    for (MOS_CHANGE_PARAM &badge : Badges(user)) {
        COMMON_GAGE &hp = badge.hp;
        if (hp.max != most) {
            hp.now = hp.now >= hp.max ? most : std::min(hp.now, most);
            hp.max = most;
        }
    }
}

bool AnyHeld(CUserDataManager &user) {
    return std::ranges::any_of(Badges(user), [](const MOS_CHANGE_PARAM &badge) { return badge.enable != 0; });
}

MOS_CHANGE_PARAM *FirstAlive(CUserDataManager &user) {
    const std::span<MOS_CHANGE_PARAM> badges = Badges(user);
    const auto found = std::ranges::find_if(badges, [](const MOS_CHANGE_PARAM &badge) { return badge.enable != 0 && badge.hp.now > 0.0f; });
    return found != badges.end() ? &*found : nullptr;
}

// A hero's record with that life in it, for a game's line that reads the life there and nothing else. Filled before each such line.
CHARA_DATA *Standing(const COMMON_GAGE &life) {
    static CHARA_DATA standing;
    standing.hp = life;
    return &standing;
}

// While Monica is away or fallen, a badge takes her place in Max's two quick changes. -1: the game's own answer stands.
int TakesPlace(int change) {
    CUserDataManager *const user = GetUserDataMan();
    if (MonicaCanPlay(*user)) {
        return -1;
    }
    const int from = user->active_chr_no;
    const int to = from == USER_CHARA_MONSTER ? USER_CHARA_MAX : from == USER_CHARA_MAX && change == DNG_CHANGE_UNIT_PARTNER ? USER_CHARA_MONSTER : -1;
    return to >= 0 && user->CheckQuickChange(to, nullptr) != 0 ? to : -1;
}

} // namespace

void HookBadgesOwned(CUserDataManager *user) {
    if (!AnyHeld(*user)) {
        for (const int badge : kStarters) {
            user->monster_box.EnableChange(badge);
        }
        user->monster_id = user->monster_box.GetMonsterBajjiData(kStarters[0])->monster_id;
    }
    GrowWithHeroes(*user);
}

void HookBadgesGrow(CUserDataManager *user) {
    GrowWithHeroes(*user);
}

bool HookBadgesHeld(const MOS_CHANGE_PARAM *badge) {
    return badge != nullptr && badge->enable != 0;
}

// The badge box empties itself when it is found; here badges may be held before it is.
void HookBadgesKeepBox(CUserDataManager *user, CMonsterBox **box) {
    if (AnyHeld(*user)) {
        *box = nullptr;
    }
}

bool HookBadgesOwnLife(int chara_no) {
    return chara_no == USER_CHARA_MONSTER;
}

COMMON_GAGE *HookBadgesHealth(CUserDataManager *user) {
    MOS_CHANGE_PARAM *const badge = user->GetMonsterBajjiDataPtrMosId(user->monster_id);
    return badge != nullptr ? &badge->hp : &user->chara_data[USER_CHARA_MONICA].hp;
}

void HookBadgesFighterLife(CUserDataManager *user, COMMON_GAGE **life) {
    *life = HookBadgesHealth(user);
}

void HookBadgesLifeAs(CUserDataManager *user, CHARA_DATA **hero) {
    *hero = Standing(*HookBadgesHealth(user));
}

void HookBadgesLifeBack(CUserDataManager *user, const CHARA_DATA *hero) {
    *HookBadgesHealth(user) = hero->hp;
}

void HookBadgesShownAs(const MOS_CHANGE_PARAM *badge, CHARA_DATA **hero) {
    *hero = Standing(badge->hp);
}

// The page lets a badge be picked by Monica's life: while a badge is picked that is the life of one that stands, or an empty one.
void HookBadgesPageLife(CUserDataManager *user, int select, COMMON_GAGE **life) {
    static COMMON_GAGE none{0.0f, 0.0f};
    MOS_CHANGE_PARAM *const alive = FirstAlive(*user);
    *life = select != USER_CHARA_MONSTER ? &user->chara_data[USER_CHARA_MONICA].hp : alive != nullptr ? &alive->hp : &none;
}

void HookBadgesNoTimeLimit(COMMON_GAGE **gauge) {
    static COMMON_GAGE full{64.0f, 64.0f}; // (the game only reads it: its drain is 0)
    *gauge = &full;
}

void HookBadgesRefresh(CUserDataManager *user, float *drain) {
    GrowWithHeroes(*user);
    *drain = 0.0f;
}

void HookBadgesParty(CUserDataManager *user, int *party) {
    if (AnyHeld(*user)) {
        *party |= 1 << USER_CHARA_MONSTER;
    }
}

void HookBadgesAlive(CUserDataManager *user, int chara_no, int *alive) {
    if (chara_no == USER_CHARA_MONSTER) {
        *alive = FirstAlive(*user) != nullptr;
    }
}

// The game asks only whether the item is there.
void HookBadgesNoBoxNeeded(CUserDataManager *user, CGameDataUsed **box_item) {
    if (*box_item == nullptr && AnyHeld(*user)) {
        *box_item = user->GetUsedDataPtr(0);
    }
}

void HookBadgesMayChange(int party, int allowed, int *mask) {
    if ((party & allowed & (1 << USER_CHARA_MONSTER)) != 0) {
        *mask |= 1 << USER_CHARA_MONSTER;
    }
}

bool HookBadgesTakesPlace(int change) {
    return TakesPlace(change) >= 0;
}

int HookBadgesQuickChange(int change) {
    return TakesPlace(change);
}

void HookBadgesLeaveDungeon(CUserDataManager *user) {
    if (user->active_chr_no == USER_CHARA_MONSTER && !MonicaIsHere(*user)) {
        user->SetActiveChrNo(USER_CHARA_MAX);
    }
}

// The game says "Monica was incapacitated." of a monster. Only the English words are known here.
bool HookBadgesFell(ClsMes *mes, int message) {
    constexpr int           kFallen = 60;
    CUserDataManager *const user = GetUserDataMan();
    if (message != kFallen + USER_CHARA_MONICA || user->active_chr_no != USER_CHARA_MONSTER || HookBadgesHealth(user)->now > 0.0f ||
        LanguageCode != LANG_ENGLISH) {
        return false;
    }
    const char *const name = GetMonsterName(user->monster_id);
    if (name == nullptr) {
        return false;
    }
    mes->MakeMesWin((std::string(name) + " was incapacitated.").c_str(), 1, 1);
    return true;
}
