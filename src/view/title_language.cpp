// title_language.cpp: the title's language select on a disc without its art (plan.md stage 3 task 4). Jep.
// PAL's disc has textures/title/lang_select.json and a select of five languages; USA's has neither the art nor any other
// language, so the select would wait on a black screen. On such a disc the copy starts in English with no select.
// Each copy's own (view): it reads only the copy's own data and decides nothing shared.
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"

int CoopSeamLanguageSelectSkipped() {
    char path[] = "textures/title/lang_select.json";
    int  size = 0;
    return LoadFile2(path, {}, &size, LOAD_FILE_SIZE) ? 0 : 1;
}
