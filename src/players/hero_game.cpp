// hero_game.cpp: core's and the table's numbers are the game's (player_types.hpp HeroId and Character, player_table.hpp BodySlot), checked
// against its headers when the game is built: a pin that renumbers them stops the build here. Jep, 2026-12-08. No code.
#include <type_traits>

#include "coop/core/player_types.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"

namespace coop {
static_assert(HeroId(HeroId::Kind::Max).chr_no() == USER_CHARA_MAX);
static_assert(HeroId(HeroId::Kind::Monica).chr_no() == USER_CHARA_MONICA);
static_assert(HeroId(HeroId::Kind::Ridepod).chr_no() == USER_CHARA_ROBO);
static_assert(HeroId(HeroId::Kind::MonsterForm).chr_no() == USER_CHARA_MONSTER);
static_assert(HeroId::kCount == USER_CHARA_NUM);
static_assert(Character::kHeroes == std::extent_v<decltype(CUserDataManager::chara_data)>);
static_assert(Character::kBadgeKinds == MOS_SELECT_BADGE_KIND_NUM);
static_assert(BodySlot::kSlots == std::extent_v<decltype(CScene::chara)>);
} // namespace coop
