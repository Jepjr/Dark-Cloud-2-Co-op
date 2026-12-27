// twins.hpp: each rule of the record left out on purpose, by the selftest alone, to see its check go red (debug\build\selftest\badges).
// In the game there are none: TwinOn is a constant false, and what hangs on it is not in the program. Jep, 2026-12-26.
#pragma once

namespace badges {

enum class Twin {
    kNone,
    kBonusUncapped,     // a form lets every bonus count whole
    kWeaponAttackWhole, // a weapon's sphere gives its whole Attack
    kSpendPastCap,      // a sphere raises a bonus past the form's cap
    kOpenAnywhere,      // a form opens without standing in the one before it
    kStartNotRaised,    // a badge below the level it begins at stays there
    kLevelOfFile,       // the file's level stands, whatever the save has
    kPathNotRead,       // what the plain game opened since is not opened here
    kAnyMark,           // another playthrough's file is used
    kLowerBadges,       // so is one whose badges are further on than the save's
    kNumbersUnchecked,  // the numbers in a file are taken as they are
    kSumUnchecked,      // and its sum is not looked at
    kUnreadWrittenOver, // a file nobody could read is written over
    kLoadDoesNotWait,   // a load reads what is there while a save is still on its way
};

#ifdef BADGES_TWINS
inline Twin g_twin = Twin::kNone;
inline bool TwinOn(Twin twin) {
    return g_twin == twin;
}
#else
constexpr bool TwinOn(Twin) {
    return false;
}
#endif

} // namespace badges
