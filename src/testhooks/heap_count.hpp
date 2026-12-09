// heap_count.hpp: between heap_count.cpp (the game's side) and heap_memory.cpp (the memory's). Jep, 2026-12-15.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace coop::testhooks {

// Where a count is taken.
struct HeapPlace {
    long long link_frame = 0;
    long long frame = 0;
    int       loop = 0;
    int       map = 0;
    int       stage = 0;
};

// Whether a private mapping is an arena's, and its writable extent when an owner still holds it (no start: one outgrown).
struct ArenaExtent {
    bool                 arena = false;
    const unsigned char *start = nullptr;
    std::size_t          bytes = 0;
};
ArenaExtent ArenaIn(std::uintptr_t mapping, std::size_t bytes);

// The nth count's lines (1 or 2) to `out`; its one line for the row's log.
std::string HeapCountWrite(std::FILE *out, int nth, const HeapPlace &place);

// The word at an rva of the exe (a static's, its place from the exe's own symbols).
const void *ImageWord(std::uintptr_t rva);

} // namespace coop::testhooks
