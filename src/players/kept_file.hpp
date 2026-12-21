// kept_file.hpp: a file of co-op's own beside a save, read and written (the bags': bags.cpp; the towns': beside_save.cpp). One rule for
// both: what is there and was not read (cut, of a build's we do not know, another save's, or held by another program) is never taken for
// nothing and written over or deleted. It is put aside under a name of its own first, "<file>.unread", then ".unread.1", ..., as the port keeps
// a config.json it cannot read (platform\config.cpp ConfigSave, ".bad"); and where it cannot be, the write is not made. Jep, 2026-12-23.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace coop::kept {

// How long one load, or one save, waits in all for files another program holds (a virus scanner, a backup): one for all of its files. It is
// the game's own thread that waits. A save in a session holds every player's step, so its two naps stay under the 50 ms a frame may take,
// Windows' rounding of each up to 16 ms counted in; nothing is written again after one, only the move of the new file is tried again.
class Patience {
public:
    static Patience OfLoad() {
        return {25, 20}; // (half a second; nobody plays yet)
    }
    static Patience OfSave() {
        return {2, 5};
    }
    bool Nap(); // false: none is left

private:
    Patience(int naps, int ms) : naps_(naps), ms_(ms) {}
    int naps_, ms_;
};

enum class Found {
    kNone,   // no file there
    kRead,   // its bytes, all of them (what they say is the caller's to judge: NotRead)
    kUnread, // a file is there and gave no bytes: held by another program, or larger than any of ours
};
// A save is loaded: the file's bytes.
Found Read(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience);
// The caller could not read those bytes as its own, or left them out: the file is put aside before the next write there.
void NotRead(const std::filesystem::path &path);
// The file is another save's, whether the caller went by it or not: before the next write there a copy of it is made,
// "<file>.other" (then ".other.1", ...), and only then does the new file take its place, in one step: a cut never leaves the place empty.
void Another(const std::filesystem::path &path);

// The save's bytes in the file's place, by the game's own writer; none: no file there any more. whole: whether bytes are a file the caller
// reads. What is there and is not one is put aside first; so is a file whose load gave nothing, though it reads well by now: what is written
// does not hold what it holds. False: nothing is written, what was there is there still under its own name, and the log says so: the next save
// tries again.
bool Write(const std::filesystem::path &path, std::uintmax_t most, bool (*whole)(const std::vector<unsigned char> &bytes),
           const std::vector<unsigned char> &bytes, Patience &patience);

} // namespace coop::kept
