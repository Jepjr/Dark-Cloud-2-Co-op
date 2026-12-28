// form_strikes.hpp: which programs of a monster form's script are melee strikes (form_guard.cpp; s14-form-block). Game-free: the
// selftest reads it (debug\build\selftest\badges-selftest.cpp). A form blocks out of these, never out of a shot, as a hero does (AS\max.luau:434, :502).
// By script (luau\dungeon\act_script\<name>.luau), read at the pin. Jep, 2026-12-22.
#pragma once

#include <string_view>

namespace badges {

constexpr bool IsFormStrike(std::string_view script, int prog) {
    if (script == "gemron_bullet_form") {
        return prog == 200; // (our move, form_buttons.hpp; its 100 is its shot)
    }
    if (script == "wolf_form") {
        return prog == 200 || prog == 201; // (100 and 101 are its gun)
    }
    if (script == "himarra_form") {
        return prog >= 100 && prog <= 102; // (the spin's three parts)
    }
    if (script == "guardia_form") {
        return prog == 100 || prog == 200 || prog == 201;
    }
    if (script == "balloon_form" || script == "sewer_rat_form" || script == "skeleton_soldier_form") {
        return prog == 100 || prog == 200;
    }
    return prog == 100; // (every other: its 200 is a shot, the bomb's own end, or nothing)
}

} // namespace badges
