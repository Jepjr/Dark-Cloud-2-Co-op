// sub_game_words.ipp: which sub game runs, and what it was started with: the last line of the game's subgame.cpp (recipe 2703), whose statics they are. Jep, 2026-12-26.
#include "coop/players/fishing_word_list.hpp"

int coop::words::SubGameWord() {
    return SubGame;
}

void coop::words::AddSubGameWords(const WordSink &fields) {
    AddPlain(fields, SubGame);
    AddPlain(fields, MenuOpenFlag);
    AddPlain(fields, ItemOver);
    AddPlain(fields, GameInfo);
}
