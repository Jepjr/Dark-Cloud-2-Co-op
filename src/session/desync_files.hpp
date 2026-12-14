// desync_files.hpp: a desync's files, written off the game thread beside this copy's log, its last four kept
// (DCO2-NEW-coop-s7-desync-files; design-principles B6, C1). Jep, 2026-12-14.
// The frame that finds a desync (the lockstep's, where it names the first part and frame that differ) hands what it knows to
// this object and returns: the header (the build, the frame, the part, both sums, this copy's players, the session's and the
// group's), this copy's part sums for the frames around it, the other copy's at the frame (its say), and the bytes this copy's
// sum read at the frame when they are still held. A writer thread of its own writes them into `desync\` beside this copy's log
// (the folder of the file stderr goes to: core LogFolder; the save folder's `desync\` when stderr goes to no file):
//   desync-p<n>-<frame>.txt        the header and the sums (p<n>: this copy's first player)
//   desync-bytes-p<n>-<frame>.bin  the bytes (state checksum.hpp PartSumsHeld's layout behind an 8-byte mark and the frame)
// and keeps this copy's last kDesyncKeep desyncs there: the link's first (the cause; a later round is its echo) and the newest
// after it. Other copies' files in the folder stay (each copy keeps its own: both copies' files of one frame side by side,
// debug\test\desync_read.py), and older ones of this copy's go. Owned by the link (one a link: a rejoin's new lockstep keeps
// it), started at the first desync, stopped and joined at the link's close: what it holds is written first.
// DC1's DumpDesyncFiles and its writer (coop-desyncfiles DCO-813, coop-desyncreg DCO-843; reuse.md: new in their shape). DC2
// differs: a desync is found by asking (kPartsAsk/kPartsSay) and every frame is summed, so the files hold the sums the
// lockstep keeps and the bytes of the frame that differs from a ring of the last kHeldFrames frames, where DC1 copied a ring
// of 8 checks; the game's own dumps (DC1's party status, floor slots, save) are the parts' bytes here.
// Twin desync-files-inline: written on the game thread, as DC1's were before DCO-813. A test's slow writes: Settings.slow_ms.
// Game-free: built alone by debug\build\selftest\session-selftest.cpp.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/session/lockstep.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::session {

inline constexpr int  kDesyncKeep = 4;   // this copy's desyncs kept: the link's first and the newest (DC1's four)
inline constexpr int  kHeldFrames = 64;  // frames whose held bytes are kept: a desync is named some 4-15 frames after its frame
inline constexpr Tick kDesyncAround = kAskFrames; // this copy's sums written from this many frames before the desync's to as many after
inline constexpr char kDesyncBytesMark[8] = {'D', 'C', '2', 'D', 'S', 'B', '1', '\0'};

// What the frame that finds a desync knows, as values (the writer's own copy).
struct DesyncReport {
    std::optional<Desync>                   desync;     // (always given: optional only so a report starts empty)
    std::optional<PlayerNo>                 copy;       // this copy's first player: its files' mark (none: "-p0-")
    wire::PlayerSet                         own;        // this copy's players
    wire::PlayerSet                         session;    // the session's
    wire::PlayerSet                         in;         // the group's at the frame
    std::optional<PlayerNo>                 leader;     // ... its leader
    Tick                                    next = 0;   // this copy's next frame as it found the desync
    std::vector<std::string>                parts;      // the parts' names
    Tick                                    first = 0;  // this copy's sums from this frame
    std::vector<std::vector<std::uint64_t>> sums;       // ... one a frame, empty for a frame not kept
    std::vector<std::uint64_t>              theirs;     // the other copy's sums at the desync's frame (its say)
    std::vector<unsigned char>              bytes;      // the bytes this copy summed at the frame (empty: not held)
    std::size_t                             held_bytes = 0; // the frame's held bytes in all (0: not held)
    double                                  handed_ms = 0.0;
    double                                  walk_us_mean = 0.0; // the sum's walk with its bytes held, each frame so far
    double                                  walk_us_max = 0.0;
    long long                               walks = 0;
};

class DesyncFiles {
public:
    struct Settings {
        std::filesystem::path save_folder; // the folder's place when stderr goes to no file: its `desync\`
        std::filesystem::path folder;      // the folder itself, when given (a selftest's): beside no log
        // Where its lines go (core log_line.hpp LogTold: the link's, a row's log or else the game's). Called on the writer
        // thread too. Nothing: the game's log.
        std::function<void(const std::string &)> told;
        long long   slow_ms = 0; // a test's: each file's write takes this much more, as a slow disk's open does
        // A test's: called on the writer thread before each file's write, which waits as long as it does (a disk that does not
        // answer, held by the test and not by a time: harness-selftest-clock). Nothing: no wait.
        std::function<void()> before_file;
        std::string build;       // the build, as its files say it (the link's: core build_id.hpp, which a selftest links without)
    };
    explicit DesyncFiles(Settings settings);
    DesyncFiles(const DesyncFiles &) = delete;
    DesyncFiles &operator=(const DesyncFiles &) = delete;
    ~DesyncFiles(); // Stop

    // The game thread, after each frame's sum: the bytes its walk summed (PartSumsHeld), swapped into the ring; `bytes` gets the
    // ring's oldest buffer back, emptied, for the next frame's walk (no allocation once each slot has had one).
    // `walk_us`: how long the walk that summed and held them took (said at a desync: the hold's cost, as DC1's reg_cost).
    void Hold(Tick frame, std::vector<unsigned char> &bytes, double walk_us = 0.0);
    // The frame that finds a desync (the lockstep's): what it knows copied, the frame's held bytes with it, handed to the writer
    // thread (started at the first), and back. Twin desync-files-inline: written here.
    void Found(const Desync &desync, const LockstepSettings &settings, const std::optional<Group> &group, Tick next,
               const std::vector<std::uint64_t> &theirs, const std::function<const std::vector<std::uint64_t> *(Tick)> &kept);
    // What it holds written, the writer stopped and joined (the link's close). A desync found after it is said, not written.
    void Stop();

    // The folder its files go to: `desync\` beside the log, else beside the saves. Any thread.
    std::filesystem::path Folder() const;
    int written() const; // desyncs written (any thread)

private:
    void Run();
    void Write(const DesyncReport &report);

    struct Held {
        Tick                       frame = -1;
        std::vector<unsigned char> bytes;
    };
    Settings                 settings_;
    std::vector<Held>        held_; // [kHeldFrames]: the game thread's alone
    double                   walk_us_sum_ = 0.0, walk_us_max_ = 0.0; // (the game thread's: Hold's walks)
    long long                walks_ = 0;
    // The writer's: its queue, its thread and what it wrote (the link's first desync kept).
    mutable std::mutex       lock_;
    std::condition_variable  wake_;
    std::deque<DesyncReport> jobs_;
    bool                     stop_ = false;
    std::thread              thread_;
    std::string              first_; // the link's first desync written (its frame), kept
    std::vector<std::string> mine_;  // this link's desyncs written, oldest first
    int                      written_ = 0;
};

} // namespace coop::session
