// form_buttons.hpp: what a monster form's buttons do (form_guard.cpp; s14-form-ranged). Game-free: the selftest reads it
// (debug\build\selftest\badges-selftest.cpp). One rule for every form, as Max and Monica have it: Cross is the melee, L1 and Cross the shot. By
// script (luau\dungeon\act_script\<name>.luau) and the number of its program, read at the pin. Jep, 2026-12-23.
#pragma once

#include <optional>
#include <string_view>

namespace badges {

// A move of ours, for a form whose script has none on that button: a rush with one hit on the way. By the game's own names and numbers.
struct FormMove {
    int         prog = 0;                  // its program (one the form's script does not have); 0: no move
    const char *motion = "", *frame = ""; // the model's motion it plays, and the model's part that hits
    const char *row = "";                  // the attack row it hits with (the game's damage table), at its full strength
    float       reach = 0.0f;              // the hit's radius round that part
    int         hit_from = 0, hit_to = 0;  // the ticks it hits in
    int         ticks = 0;                 // how long it lasts
    float       speed = 0.0f, stop = 0.0f; // how far it goes a tick, and how near its target it stops
};

struct FormButtons {
    int cross = 0;  // the program Cross starts from standing (0: none)
    int square = 0; // ... Square
    int shot = 0;   // ... Cross with L1 held; 0: the form has no shot, and L1 does nothing
    FormMove move{}; // the move one of them starts, if it is not the script's own
};

// None: a script that is not the game's own (a mod's form): it reads its buttons itself.
constexpr std::optional<FormButtons> FormButtonsOf(std::string_view script) {
    if (script == "froggy_form" || script == "himarra_form" || script == "pixie_form" || script == "spider_lady_form" ||
        script == "pumpkinhead_form" || script == "goyone_form" || script == "gourgon_form") {
        return FormButtons{100, 0, 200};
    }
    if (script == "wolf_form") {
        return FormButtons{200, 200, 100}; // (its 100 is its gun, its 200 its claw)
    }
    if (script == "gemron_bullet_form") {
        // Provisional (the owner, 2026-12-23: "for now"): its script has no melee. The wild one's rush (monster\gemron.luau:163, :442: motion, reach, hit all
        // through, speed, 10 and 20 ticks, stop) with the row of the forms' melee (gemron_basic_form.luau:15).
        return FormButtons{200, 0, 100, {200, "\x8D\x55\x8C\x82\x82\x51", "dcol0", "\x83\x82\x83\x93\x83\x58\x83\x5E\x81\x5B\x8D\x55\x8C\x82", 7.2f, 0, 30, 30, 5.6f, 8.0f}};
    }
    if (script == "ram_form" || script == "club_form") {
        return FormButtons{100, 0, 0};
    }
    if (script == "sewer_rat_form" || script == "balloon_form" || script == "guardia_form" || script == "skeleton_soldier_form" ||
        script == "bomber_head_form") {
        return FormButtons{100, 200, 0}; // (both are melee; the bomb's 200 is its own end)
    }
    return std::nullopt;
}

} // namespace badges
