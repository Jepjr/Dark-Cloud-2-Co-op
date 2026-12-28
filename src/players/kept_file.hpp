// kept_file.hpp: a file of co-op's own beside a save, read and written (the bags': bags.cpp; the towns': beside_save.cpp; the mods': mod_saved.cpp). One rule for
// all: what is there and was not read (cut, of a build's we do not know, another save's, or held by another program) is never taken for
// nothing and written over or deleted. It is put aside under a name of its own first, "<file>.unread", then ".unread.1", ..., as the port keeps
// a config.json it cannot read (platform\config.cpp ConfigSave, ".bad"); and where it cannot be, the write is not made. Jep, 2026-12-23.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace coop::kept {

// How long one load, or one save, waits in all for files another program holds (a virus scanner, a backup): one for all of its files. It is
// the game's own thread that waits. A save waits about a quarter of a second at most, as DC1's (slot_stage.cpp kWait), and only while a file is held:
// one that cannot go in fails the save (Together), and that is worse than the frame.
class Patience {
public:
    static Patience OfLoad() {
        return {25, 20}; // (half a second; nobody plays yet)
    }
    static Patience OfSave() {
        return {8, 20};
    }
    static Patience OfPutBack() {
        return {8, 20}; // (its own: the save's may be used up; one for all that goes back)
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
// The file's bytes as they are now, and nothing is kept in mind of it.
Found Look(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience);
// The caller could not read those bytes as its own, or left them out: the file is put aside before the next write there.
void NotRead(const std::filesystem::path &path);
// The file is another save's, whether the caller went by it or not: before the next write there a copy of it is made,
// "<file>.other" (then ".other.1", ...), and only then does the new file take its place, in one step: a cut never leaves the place empty.
void Another(const std::filesystem::path &path);

// The files of ours beside one save go in together or not at all, and the save with them (s8-save-whole; DC1 slot_stage.hpp, DCO-4195): each is
// written under a name of its own beside its place first ("<save>.new-bags"), and once every one is there they are moved over the old
// ones. A failure before the first move touches nothing of the older save; at a later one the files moved so far are put back. What a crash left under
// those names is never read, and the next save writes over it. Not finished at the next read (DC1 wrote that and dropped it, cc4e588f5).
// The twin save-slot-direct: each file straight into its place, one that fails is a line in the log.
class Together {
public:
    explicit Together(const std::filesystem::path &save) : save_(save) {}
    // What the log says of a file once it is known: before, "saved" or "NOT saved", after. after empty: before alone, and only of a file that went.
    struct Said {
        std::string before, after;
    };
    // False: another copy of the game is at this save.
    bool Lock(Patience &patience);
    // The bytes for the file, or none: no file there any more. whole: whether bytes are a file the caller reads. What is there and is not
    // one is put aside with the move; so is a file whose load gave nothing, though it reads well by now. False: this save cannot be made.
    bool Stage(const std::filesystem::path &path, std::uintmax_t most, bool (*whole)(const std::vector<unsigned char> &bytes),
               const std::vector<unsigned char> &bytes, Said said, Patience &patience);
    bool Swap(Patience &patience); // every one moved; false: one could not be
    void Keep();                   // the save is made: said
    void PutBack(Patience &patience); // it is not: every file is as it was before, and nothing staged is left

private:
    struct File {
        std::filesystem::path                path, made;
        bool                                 is = false, was = false; // in the new save, in the old one
        bool                                 unread = false;          // what is there goes aside, not away
        bool                                 moved = false;
        std::optional<std::filesystem::path> aside, copy; // where it went; the copy of another save's
        std::vector<unsigned char>           old;
        Said                                 said;
    };
    static bool Move(File &file, Patience &patience);
    static void Back(File &file, Patience &patience);
    static void Made(const File &file, bool saved);

    std::filesystem::path save_;
    std::shared_ptr<void> lock_;
    std::vector<File>     files_;
};
// The file as it was: those bytes, or none there. False: it could not be, and the log says so.
bool PutBackBytes(const std::filesystem::path &path, bool was, const std::vector<unsigned char> &bytes, Patience &patience);

} // namespace coop::kept
