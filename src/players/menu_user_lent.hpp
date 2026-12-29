// menu_user_lent.hpp: the menu's pointer to the user data, lent to the game's menu routines while co-op runs one outside a menu. The game sets it
// as a menu opens (menumain.cpp), so a copy that never opened one has none. Jep, 2026-12-29.
#pragma once

#include <utility>

#include "coop/players/game_api.hpp"

namespace coop {

struct MenuUserLent {
    CUserDataManager *const was = std::exchange(MenuUserDataManPtr, GetUserDataMan());
    MenuUserLent() = default;
    MenuUserLent(const MenuUserLent &) = delete;
    MenuUserLent &operator=(const MenuUserLent &) = delete;
    ~MenuUserLent() { MenuUserDataManPtr = was; }
};

} // namespace coop
