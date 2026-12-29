// event_program.hpp: the running program of an event's script, one for each player's own event (s10-own-event; debug\notes\own-event.md).
// Jep, 2026-12-23. The port keeps one running coroutine for each script it has loaded (luau_runtime.cpp Instance). A place has one
// event script, and the players' own events run in it side by side: each has its own coroutine, program number and use-item answer,
// exchanged with the script's between two resumes. The loaded script, its table and its variables stay the place's one.
// event_program.ipp is the last line of that file (its types are its own). Plain words on purpose, as arena_leases.hpp.
#pragma once

class CRunScript;
struct lua_State;

namespace coop {

// A player's own event's program while it is not the script's: what the port's Instance holds of a running program, and the one deferred
// answer. Kept in event_slot.cpp: a recipe's file holds no state of ours (R4).
struct AsideProgram {
    const void       *of = nullptr; // the Luau state its reference is of (a shutdown closes it with every reference)
    const void       *program = nullptr; // ... and the loaded program it was started from
    int               thread_ref = -1; // LUA_NOREF (event_program.ipp checks both)
    int               running_no = 0;
    int               item = 0x7FC0DEAD; // luau_runtime.cpp's kUnwritten
    const CRunScript *owner = nullptr;
};

// The script's running program and the one aside change places. Never inside a resume. False: the script has nothing loaded (the one aside is let go).
bool ExchangeEventProgram(const CRunScript *script, AsideProgram &aside);
// The program aside is dropped: its event is over or called off.
void DropEventProgram(AsideProgram &aside);
// The use-item menu's answer for the program that is in now, written as the menu's own exit writes it (vmhost.used_item reads it).
void AnswerEventItem(int item_no);

// Balance Valley's shot (s17.luau sphida_shot), run once more for everyone when their tries are done (shot.cpp AsAnswered): while this lives, the two of
// its functions that ask a player are answered, its shot's with `shot` (1 in, 2 used up) and the question of another round with "no". All it does then, the
// scene, the gifts and the next floor, is the script's own. The program begun meanwhile keeps the answers; the script has its own functions back after.
// ok: both were found. Not found, nothing is changed.
class ShotAnswers {
  public:
    ShotAnswers(const CRunScript *script, int program_no, int shot);
    ~ShotAnswers();
    ShotAnswers(const ShotAnswers &) = delete;
    ShotAnswers &operator=(const ShotAnswers &) = delete;
    bool ok = false;

  private:
    lua_State *of_ = nullptr;
    int        function_ = -1;    // the program's reference (LUA_NOREF: none)
    int        at_[2] = {0, 0};   // the two upvalues' places in it
    int        own_[2] = {-1, -1}; // their own functions' references
};

// The loaded script's own table: its VM and its registry reference there (a row's look at its variables, testhooks script_vars.cpp). No VM:
// the script has nothing loaded.
struct EventScriptTable {
    lua_State *vm = nullptr;
    int        ref = -1;
};
EventScriptTable FindEventScriptTable(const CRunScript *script);

} // namespace coop
