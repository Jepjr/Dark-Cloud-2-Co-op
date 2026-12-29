// own_life.cpp: own_life.hpp. Jep, 2026-12-28.
#include "coop/players/own_life.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <utility>

#include "coop/players/bodies.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {

namespace {
// That monster's life where the game keeps it apart from every hero's, or nullptr.
COMMON_GAGE *LifeApart(CUserDataManager &user, s16 monster) {
    const s16          kept = std::exchange(user.monster_id, monster);
    COMMON_GAGE *const life = user.GetCharaHpGage(USER_CHARA_MONSTER);
    user.monster_id = kept;
    const bool a_heros = std::ranges::any_of(user.chara_data, [&](const CHARA_DATA &data) { return &data.hp == life; });
    return a_heros ? nullptr : life;
}
} // namespace

COMMON_GAGE *life::OwnOf(PlayerNo player) {
    CUserDataManager *const        user = GetUserDataMan();
    const std::optional<Character> plays = roster::CharacterOf(player);
    if (user == nullptr || !plays || plays->Person()) {
        return nullptr;
    }
    return LifeApart(*user, MonsterToLoad(player, *user));
}

std::optional<int> life::RecordOf(PlayerNo player) {
    if (const std::optional<HeroId> person = roster::PersonOf(player)) {
        return person->chr_no();
    }
    return OwnOf(player) != nullptr ? std::optional<int>(roster::CharacterOf(player)->OwnBody().GamesPerson().chr_no()) : std::nullopt;
}

bool life::GameLets(Character character) {
    CUserDataManager *const user = GetUserDataMan();
    CScene *const           scene = GetMainScene();
    const int               kind = character.number() - Character::kHeroes; // (its place in the box)
    if (user == nullptr || character.Person() || user->monster_box.IsChange(kind + 1) == 0) {
        return false;
    }
    MOS_CHANGE_PARAM &record = *user->monster_box.GetMonsterBajjiData(kind + 1);
    if (!LifeApart(*user, record.monster_id)) { // (the plain game's monster is Monica changed, on her life: she is who is played)
        return false;
    }
    const auto        life = record.hp;
    const auto        party = std::exchange(user->party_member, decltype(user->party_member){0});
    const auto        active = std::exchange(user->active_chr_no, static_cast<decltype(user->active_chr_no)>(USER_CHARA_MONSTER));
    const auto        monster = std::exchange(user->monster_id, record.monster_id);
    const auto        change = user->chara_change;
    const auto        change_mask = user->chara_change_mask;
    const auto        floor = scene != nullptr ? std::exchange(scene->battle_area.floor_status, decltype(scene->battle_area.floor_status){0}) : 0;
    record.hp.SetFillRate(1.0f); // (one that is hurt or down now is somebody's to play all the same)
    SetEnvUserDataMan(USER_DATA_ENV_DUNGEON); // (in a town the game lets nobody change into a monster: what counts is a floor)
    constexpr int kMay = QUICK_CHANGE_STATE_IN_PARTY | QUICK_CHANGE_STATE_ENABLED;
    const bool    lets = (user->CheckQuickChange(USER_CHARA_MONSTER, nullptr) & kMay) == kMay;
    record.hp = life;
    user->party_member = party;
    user->active_chr_no = active;
    user->monster_id = monster;
    user->chara_change = change;
    user->chara_change_mask = change_mask;
    if (scene != nullptr) {
        scene->battle_area.floor_status = static_cast<decltype(scene->battle_area.floor_status)>(floor);
    }
    return lets;
}

int life::MonsterNow(Character character) {
    return GameLets(character) ? GetUserDataMan()->monster_box.GetMonsterBajjiData(character.number() - Character::kHeroes + 1)->monster_id : kNoMonster;
}

std::optional<Character> life::MonsterOf(PlayerNo player, HeroId body) {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr || body.chr_no() != USER_CHARA_MONSTER) {
        return std::nullopt;
    }
    s16 monster = OwnMonster(player, *user);
    if (const unsigned char *const held = BodyOf(player) != nullptr ? swap::ValueAt(player, &user->monster_id) : nullptr) {
        std::memcpy(&monster, held, sizeof monster); // (the one its change loads by)
    }
    const MOS_CHANGE_PARAM *const    record = user->monster_box.GetMonsterBajjiDataByMonsterID(monster);
    const std::optional<Character> character = record != nullptr ? Character::FromNumber(Character::kHeroes + static_cast<int>(record - user->monster_box.GetMonsterBajjiData(1))) : std::nullopt;
    return character && GameLets(*character) ? character : std::nullopt;
}

life::InRecord::InRecord(PlayerNo player) : own_(OwnOf(player)) {
    if (own_ != nullptr) {
        CUserDataManager *const user = GetUserDataMan();
        record_ = &user->chara_data[*RecordOf(player)];
        was_ = std::exchange(record_->hp, *own_);
        own_attr_ = user->GetCharaStatusAttirbutePtr(roster::CharacterOf(player)->OwnBody().chr_no());
        was_attr_ = std::exchange(record_->status_attr, own_attr_ != nullptr ? *own_attr_ : u16{0});
        std::copy(std::begin(record_->status_time), std::end(record_->status_time), was_times_);
    }
}
life::InRecord::~InRecord() {
    if (own_ != nullptr) {
        *own_ = std::exchange(record_->hp, was_);
        const u16 attr = std::exchange(record_->status_attr, was_attr_);
        if (own_attr_ != nullptr) {
            *own_attr_ = attr;
        }
        std::copy(std::begin(was_times_), std::end(was_times_), record_->status_time);
    }
}

namespace support {
namespace {

// Whether the ability of the player's support character npc reaches that player: the one who picked it, and for Priest Bruno every player on
// its floor (163).
bool Reaches(PlayerNo player, int npc, PlayerNo reached) {
    return reached == player || (npc == PARTY_NPC_PRIEST_BRUNO && roster::In(reached) && InPlace(reached));
}
bool ReachesHero(PlayerNo player, int npc, int person) {
    for (PlayerNo reached : AllPlayers()) {
        const std::optional<HeroId> hero = Reaches(player, npc, reached) ? roster::PersonOf(reached) : std::nullopt;
        if (hero && hero->chr_no() == person) {
            return true;
        }
    }
    return false;
}

} // namespace

void HeroAlone::Away(int person, int npc) {
    CHARA_DATA &data = GetUserDataMan()->chara_data[person];
    Kept       &kept = kept_[person];
    kept.life = kept.conditions = true;
    kept.hp = data.hp;
    kept.attr = data.status_attr;
    std::copy(std::begin(data.status_time), std::end(data.status_time), kept.times);
    data.hp.now = npc == PARTY_NPC_OLIVIE ? 0.0f : data.hp.max;
    data.status_attr = 0;
}

HeroAlone::HeroAlone(PlayerNo player, int npc) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !roster::In(player)) {
        return;
    }
    for (int person = 0; person < kPersons; ++person) {
        if (!ReachesHero(player, npc, person)) {
            Away(person, npc);
        }
    }
    for (PlayerNo reached : AllPlayers()) {
        const COMMON_GAGE *const own = Reaches(player, npc, reached) ? life::OwnOf(reached) : nullptr;
        if (own == nullptr) {
            continue;
        }
        CHARA_DATA &data = user->chara_data[*life::RecordOf(reached)];
        Kept       &kept = kept_[*life::RecordOf(reached)];
        if (kept.conditions) { // (nobody it reaches is that hero: the record is this player's to show)
            data.hp = *own;
        } else if (own->now * data.hp.max < data.hp.now * own->max) {
            kept.hp = kept.life ? kept.hp : data.hp;
            kept.life = true;
            data.hp = *own;
        }
    }
}

HeroAlone::~HeroAlone() {
    CUserDataManager *user = GetUserDataMan();
    for (int person = 0; user != nullptr && person < kPersons; ++person) {
        const Kept &kept = kept_[person];
        CHARA_DATA &data = user->chara_data[person];
        if (kept.life) {
            data.hp = kept.hp;
        }
        if (kept.conditions) {
            data.status_attr = kept.attr;
            std::copy(std::begin(kept.times), std::end(kept.times), data.status_time);
        }
    }
}

void RunLines(PlayerNo player, int npc, void (*lines)(int &used), int &used) {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr || !roster::In(player)) {
        lines(used);
        return;
    }
    {
        HeroAlone heroes;
        for (int person = 0; person < HeroAlone::kPersons; ++person) {
            if (!ReachesHero(player, npc, person)) {
                heroes.Away(person, npc);
            }
        }
        lines(used);
    }
    for (PlayerNo reached : AllPlayers()) {
        if (!Reaches(player, npc, reached) || life::OwnOf(reached) == nullptr) {
            continue;
        }
        if (npc == PARTY_NPC_OLIVIE && user->GetCharaStatusAttirbutePtr(roster::CharacterOf(reached)->OwnBody().chr_no()) == nullptr) {
            continue; // (her strength is a condition, and the game gives this character none: she is not used up on it)
        }
        const int  record = *life::RecordOf(reached);
        HeroAlone  rest;
        const auto party = user->party_member;
        for (int person = 0; person < HeroAlone::kPersons; ++person) {
            if (person != record) {
                rest.Away(person, npc);
            }
        }
        user->party_member = static_cast<decltype(user->party_member)>(party | 1 << record); // (Olivie's lines ask who is in the party)
        {
            const life::InRecord own(reached);
            lines(used);
        }
        user->party_member = party;
    }
}

} // namespace support
} // namespace coop

using namespace coop;

// SHARED, lifetime: tick (inside one call of the seam alone; sum: none). The cure runs again for a player's own life now.
static bool g_cures_again = false;

// PlayerPartyCure's and CheckItemDngKey's end (userdata.cpp): the game has cured the two heroes' records, or got up who has no life. The same
// lines again for each player here with a life of its own.
void CoopSeamHeroesCured(void (*cure)()) {
    if (g_cures_again) {
        return;
    }
    g_cures_again = true;
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player) && !SessionRow(player).away.away && life::OwnOf(player) != nullptr) {
            const life::InRecord own(player);
            cure();
        }
    }
    g_cures_again = false;
}
