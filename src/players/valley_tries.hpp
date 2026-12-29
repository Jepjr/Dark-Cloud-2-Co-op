// valley_tries.hpp: Balance Valley's Spheda (s17), when the way on opens for everyone (spheda-valley; Jep, 12-28: each their own ball and strokes, and the
// way on opens when everyone there who has begun a try is done). DC1 has no Spheda; its rule for a step of the story everyone takes is followed: once, for
// everyone there. Game-free: built into the selftest (players-selftest.cpp ValleyTriesSelftest). Jep, 2026-12-29.
#pragma once

#include <optional>
#include <span>

#include "coop/core/player_types.hpp"

namespace coop::valley {

// How a player's try ended, as the script goes on from it (s17.luau sphida_shot): the ball in; the tenth round used up; "no" to another round.
enum class Try : unsigned char { kOpen, kIn, kTenth, kGaveUp };

// A player whose par is used up: at Monica's question of another round or on its way; or before it, for a friend is there.
enum class Asks : unsigned char { kNot, kAsks, kWaits };

constexpr int kRounds = 10; // (the script's own bound: at this many it asks no more)

struct Row {
    bool here = false;  // in the place, dropped or gone to another: no
    bool begun = false; // hit a ball, used a round up, or shoots now
    Try  ended = Try::kOpen;
};

struct WayOn {
    PlayerNo of; // whose end it is: the first with a ball in, else the first who is done
    Try      ended = Try::kOpen;
};

// Nothing: nobody here is done, or one who began is not.
inline std::optional<WayOn> OpensFor(std::span<const Row> rows) {
    std::optional<WayOn> way;
    int                  row = 0;
    for (const Row &one : rows) {
        const PlayerNo player = *PlayerNo::FromRow(row++);
        if (!one.here) {
            continue;
        }
        if (one.ended == Try::kOpen) {
            if (one.begun) {
                return std::nullopt;
            }
            continue;
        }
        if (!way || (one.ended == Try::kIn && way->ended != Try::kIn)) {
            way = WayOn{player, one.ended};
        }
    }
    return way;
}

// Whether a shot's script has come to the end of its player's try, a tick after the game's own: on the tick its screen begins to go out for the scene.
struct Seen {
    bool holed = false, playing = false; // the ball is in; the course is still played (the script ends that as the screen goes out)
    int  par = 0;
    bool goes_out = false;               // the player's screen fades to black, or is black
    int  rounds_before = 0, rounds = 0;  // used up as the shot began, and now: it is counted just before the question
};
inline Try EndOf(const Seen &seen) {
    if (seen.holed) {
        return seen.playing ? Try::kOpen : Try::kIn;
    }
    if (seen.par > 0 || !seen.goes_out) {
        return Try::kOpen;
    }
    if (seen.rounds > seen.rounds_before) {
        return Try::kGaveUp; // (a "yes" lays the ball again and fades nothing out)
    }
    return seen.rounds + 1 >= kRounds ? Try::kTenth : Try::kOpen;
}

} // namespace coop::valley
