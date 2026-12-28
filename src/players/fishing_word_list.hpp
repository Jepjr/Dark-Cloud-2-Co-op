// fishing_word_list.hpp: what the last lines of the game's own fishing.cpp, fishingobj.cpp and subgame.cpp need to name their statics (fishing_words.ipp,
// fishing_line_words.ipp, sub_game_words.ipp). No header of the library: a game file's globals stay as they are (sizelint). Jep, 2026-12-26.
#pragma once

class mgCMemory;

namespace coop::words {

using WordMake = void (*)(unsigned char *at, unsigned long long bytes);
// Who asks for the words hands in what takes each: the game's files call nothing of co-op's for it.
struct WordSink {
    void *to = nullptr;
    void (*add)(void *to, void *at, unsigned long long bytes, WordMake make, WordMake drop, const char *summed) = nullptr;
};
// A fishing's words begin at zero, a thing with a constructor (its camera) as a new one, and change places with its slot's.
// summed: its name in the checksum, for a number the step decides alike on every copy; without one (an address, what a load gives) it is in no sum.
template <class T> void AddPlain(const WordSink &fields, T &value, const char *summed = nullptr) {
    void *const at = const_cast<void *>(static_cast<const volatile void *>(&value));
    if constexpr (__is_trivially_copyable(T)) {
        fields.add(fields.to, at, sizeof(T), nullptr, nullptr, summed);
    } else {
        fields.add(
            fields.to, at, sizeof(T), [](unsigned char *here, unsigned long long) { ::new (static_cast<void *>(here)) T(); },
            [](unsigned char *here, unsigned long long) { reinterpret_cast<T *>(here)->~T(); }, summed);
    }
}

// The words of one fishing, from the ends of the game's own files.
void AddFishingWords(const WordSink &fields);
void AddFishingLineWords(const WordSink &fields);
void AddSubGameWords(const WordSink &fields);
int  SubGameWord(); // the word as it is, whoever's is in (GetSubGameNo answers for the fisher)
bool FishingFileAwaited(); // of the fishing whose words are in
void FishingStartsAnew();
// The five arenas fishing.cpp names directly: no words, for the port's register knows them by address (fishers-own.md).
struct FishingArenas {
    mgCMemory *bait = nullptr, *sounds = nullptr, *moves = nullptr, *read = nullptr, *fish = nullptr;
};
FishingArenas FishingArenasOfGame();

} // namespace coop::words
