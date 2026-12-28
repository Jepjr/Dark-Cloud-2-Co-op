// title_language.cpp: the title's language select on a disc without its art (plan.md stage 3 task 4). Jep.
// PAL's disc has textures/title/lang_select.json and a select of five languages; USA's has neither the art nor any other
// language, so the select would wait on a black screen. On such a disc the copy starts in English with no select.
// A split screen player's game, started from the host's lobby, asks nothing either (local-seats).
// Each copy's own (view): it reads only the copy's own data and decides nothing shared.
#include "coop/seam/coop_seam.hpp"
#include "coop/split/local_play.hpp"
#include "coop/view/game_api.hpp"

int CoopSeamLanguageSelectSkipped() {
    if (coop::split::HandedSeat()) {
        return 1; // (nobody is there to answer: it plays in the host's language, link local_players.cpp HandedSeatStart)
    }
    char path[] = "textures/title/lang_select.json";
    int  size = 0;
    return LoadFile2(path, {}, &size, LOAD_FILE_SIZE) ? 0 : 1;
}
