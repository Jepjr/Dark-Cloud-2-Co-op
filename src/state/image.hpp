// image.hpp: this exe as it lies in memory (snapshot.cpp; s8-raw-copy). Its own unit: windows.h and the game's headers both name
// RECT. Jep, 2026-12-15.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace coop::state {

std::uintptr_t ImageBase();
std::size_t    ImageBytes();
// Whether the range (an offset from the base) lies in one writable section.
bool ImageWritable(std::uint64_t offset, std::uint64_t size);
// `bytes` of zeroed memory exactly at `at`, then one page nothing may touch (both page sized); false when the range is taken.
bool MapAt(std::uintptr_t at, std::size_t bytes, std::size_t page);
// Whether MapAt would have the range, once the mapping that begins at `but` (0: none) is gone: nothing else lies in it.
bool FreeAt(std::uintptr_t at, std::size_t bytes, std::size_t page, std::uintptr_t but);
// Windows' write watch over [at, at + bytes) of a block MapAt mapped: written[i] = 1 for each 4 KB page from `at` (page sized)
// written since its last reset; `reset`: it starts again in the same call, so no write between is lost. False: the range is
// not watched, nothing known of it.
bool WrittenPages(unsigned char *at, std::size_t bytes, bool reset, unsigned char *written);
// The bytes from `at` on zeroed, `bytes` of a block MapAt mapped, a page never touched or zero already left as it is (reading one brings it in).
// How many pages it zeroed. Another thread may read the block meanwhile: its pages never go away.
std::size_t ZeroTouched(unsigned char *at, std::size_t bytes);
// The live blocks of this process's heaps as [start, end), in address order (a test tool: it walks them all).
std::vector<std::pair<std::uintptr_t, std::uintptr_t>> LiveHeapBlocks();
// The processor time the calling thread has used, in ms (a measurement).
double ThreadMs();
// The page faults of this process so far, every thread's (a measurement).
unsigned PageFaults();
// The exe's path with another extension.
std::string ExeSidePath(const char *extension);
// The exe's path has letters this PC's code page lacks, so a narrow path names another folder: only where Windows ignored the
// program's UTF-8 manifest (core\utf8.rc; older than 10 version 1903).
bool ExePathLost();

} // namespace coop::state
