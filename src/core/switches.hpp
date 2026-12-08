// switches.hpp: the test switch table (design-principles E2). Jep, 2026-12-08. A fix's twin is one line of switches.inc, the
// one list this enum and switches.cpp's table are made from: its name, the day it came, the row it twins and what it turns off. DC2_MUTATE=<name>[,<name>...] turns switches
// on for a copy (the runner's twin proof: --prove 'DC2_MUTATE=<name> check:<check>'); none is on otherwise. Once the row and its
// twin are proved, the weekly sweep deletes the switch's line; the row stays as a plain row.
// In core, not testhooks (plan.md 8.1 lists it there): every module that holds a fix reads its twin here, and state, transport
// and the rest include core but never testhooks.
#pragma once

namespace coop {

enum class TestSwitch : int {
#define COOP_SWITCH(which, name, added, row, turns_off) which,
#include "coop/core/switches.inc"
#undef COOP_SWITCH
    kCount
};

// Whether DC2_MUTATE names this switch (read once, at the first ask) and the switches are not held. The same on every copy
// (the runner sets one environment for a row's copies), so the step may ask (switches.cpp: CONST).
bool SwitchOn(TestSwitch which);

// Holds every switch off, or lets them go. A copy replaying a saved moment holds them until the moment's tick
// (src\testhooks\moment.cpp): its replay runs as it was recorded, and a twin acts on the row's ticks only, from the same world
// as the plain run (DC1's twins began at a save). Without the hold a twin that changes the game before the moment's tick made
// the replay differ from its recording (the first twin on a moment, rand_streams_shared: "moment: DIFFERS tick=632 parts=r").
void SwitchesHold(bool held);

} // namespace coop
