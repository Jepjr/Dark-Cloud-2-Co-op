// message_files.cpp: the port knows USA's English menu and system message files (plan.md stage 3; usa-mes-signature). Jep.
// The port replaces the PS2 memory-card wording of the disc's menu and system messages with its PC-save wording, but only in
// files it recognises by their first two words (message_text.cpp, Identify: PAL's count and second word). USA's English
// files are the same files with other header words (two lines fewer in allmenu, five more in sysmes; every replaced number
// holds the same message on both discs, the table in debug\notes\issues.d\DCO2-NEW-coop-usa-fixes.md), so a USA player read
// "memory card (PS2)" and "MEMORY CARD slot 1" where a PAL player reads "Slot 1". Each copy's own text (view).
#include "coop/seam/coop_seam.hpp"

int CoopSeamMessageFileSameAs(int count, int word1, int known_count, int known_word1) {
    // CONST: {USA count, USA word1, PAL count, PAL word1}, read from each disc's files (debug\build\usa-mes-overlay.tsv).
    constexpr int kEditions[][4] = {
        {931, 14456, 933, 14870}, // menu/1/*.pac/allmenu.mes (every pack but fishsel and subsave, equal on both discs)
        {365, 27824, 360, 27192}, // meswin/sysmes_1.mes
    };
    for (const auto &e : kEditions) {
        if (count == e[0] && word1 == e[1] && known_count == e[2] && known_word1 == e[3]) {
            return 1;
        }
    }
    return 0;
}
