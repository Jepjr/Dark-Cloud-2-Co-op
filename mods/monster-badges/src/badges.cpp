// badges.cpp: the mod says that it is in this program. Jep, 2026-12-26.
#include "log/log.hpp"
#include "mods/door/door.hpp"
#include "mods/monster-badges/hooks.hpp"

void HookBadgesStart() {
    CT_LOG_INFO(Main, "mods: monster-badges is in ({})", door::Hosted() ? "a host is there" : "alone");
}
