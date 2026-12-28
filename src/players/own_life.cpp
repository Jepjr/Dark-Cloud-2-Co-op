// own_life.cpp: own_life.hpp. Jep, 2026-12-28.
#include "coop/players/own_life.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include "coop/players/bodies.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {

COMMON_GAGE *life::OwnOf(PlayerNo player) {
    CUserDataManager *const        user = GetUserDataMan();
    const std::optional<Character> plays = roster::CharacterOf(player);
    if (user == nullptr || !plays || plays->Person()) {
        return nullptr;
    }
    const s16          kept = std::exchange(user->monster_id, MonsterToLoad(player, *user));
    COMMON_GAGE *const life = user->GetCharaHpGage(plays->OwnBody().chr_no());
    user->monster_id = kept;
    const bool a_heros = std::ranges::any_of(user->chara_data, [&](const CHARA_DATA &data) { return &data.hp == life; });
    return a_heros ? nullptr : life;
}

std::optional<int> life::RecordOf(PlayerNo player) {
    if (const std::optional<HeroId> person = roster::PersonOf(player)) {
        return person->chr_no();
    }
    return OwnOf(player) != nullptr ? std::optional<int>(roster::CharacterOf(player)->OwnBody().GamesPerson().chr_no()) : std::nullopt;
}

life::InRecord::InRecord(PlayerNo player) : own_(OwnOf(player)) {
    if (own_ != nullptr) {
        record_ = &GetUserDataMan()->chara_data[*RecordOf(player)].hp;
        was_ = std::exchange(*record_, *own_);
    }
}
life::InRecord::~InRecord() {
    if (own_ != nullptr) {
        *own_ = std::exchange(*record_, was_);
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
        if (kept.conditions) { // (nobody it reaches is that hero: the record is this player's to show, its conditions with it)
            data.status_attr = kept.attr;
            kept.conditions = false;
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
            const life::InRecord own(reached); // (its conditions are the record's: the game reads a monster's there)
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
