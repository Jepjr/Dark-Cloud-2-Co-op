// partner_log.hpp: each copy's log reaches the other copies' PCs (DCO2-NEW-coop-s7-partner-log). Jep, 2026-12-15. DC1's
// coop_partnerlog (DCO-473, 580, 913), its numbers taken as they are.
// A copy reads its own log file as the game's logger writes it (the session's log, the file a player sends) and sends its new
// whole lines in pieces (wire::Kind::kLogPiece) to the copy at the end of each of its links; that copy writes them to
// partner-log.txt beside its own log and says how much of them it holds (kLogAck). What a copy has not said it holds is kept
// (the newest kLogKeepBytes) while the link is down or that copy away, and goes on once it answers again. Nothing here touches
// game state: datagrams and two files only.
// Who does what, so no file ever holds the game's frame (DC1: one receive pass on its game thread took 1,188 ms over the file's
// renames, 2,980 ms over its making on a scanned disk, and the linked player was dropped):
//   the Endpoint's reader thread  Heard (Duty::kLog): a piece's bytes copied, its answer sent; an answer taken
//   the game thread               Frame, once a frame: pieces made from the bytes read and given to the one sender
//   this object's own thread      every file call: its own log read, partner-log.txt and the older ones turned, opened, written
// Nor the link's close: that thread lives from the first link to the process's end (DC1's: joined at netplay's exit alone), so a
// close while a slow disk makes the file returns at once, and what came is written after it.
// What a copy never gets: the lines the closing copy's logger had not written out yet (its file is written each 200 ms or sooner),
// had not read (kLogReadEveryMs) or had still in flight as its link closed, so about the last third of a second of them, and
// every line after the close, its "link: closed" among them. The copy that wrote them has them all.
// A player's log is in the file once a run: a section's head as a run is first heard, its lines whole; "---- player N's log,
// on ----" where the file goes on with another player's (DC1 DCO-913: one receiver for every sender began a section a piece).
// DC2 differs from DC1: links are rows, so what each link's copy holds is its own number (DC1 sent to one peer); the bytes come
// and are answered on the reader thread (DC1: its receive pass); the own log is read by the writer thread too (DC1: the game's).
// Twin partner-log-inline: the thread's work on the game thread, in Frame, as DC1's before DCO-580.
// Game-free: built alone by debug\build\selftest\session-selftest.cpp (case logs).
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

inline constexpr std::size_t   kLogPieceBytes = 1024;
inline constexpr std::size_t   kLogKeepBytes = 8u << 20;       // kept for a copy that does not answer (the newest)
inline constexpr std::uint64_t kLogWindowBytes = 48 * 1024;    // in flight to one copy, not answered yet
inline constexpr long long     kLogPaceBytes = 256 * 1024;     // a second, to one copy: a log's lines, never a catch-up's room
inline constexpr long long     kLogReadEveryMs = 100;
inline constexpr long long     kLogResendMs = 600;             // no answer moved for this long: from the oldest not held again
inline constexpr long long     kLogQuietMs = 3000;             // none at all for this long (its copy away or gone): one piece a probe
inline constexpr long long     kLogProbeMs = 2000;
inline constexpr long long     kLogCatchMs = 500;              // a catch-up's piece within this long: the link is the catch-up's
inline constexpr long long     kLogSlowMakeMs = 1000;          // partner-log.txt's making longer than this is said
inline constexpr int           kLogKeepFiles = 5;              // partner-log.1.txt to .5.txt: the earlier games'
// What one copy can make this one keep of its log, whatever it sends (s8-wire-lists-bounded). DC1's receiver has no bound. Worked out, not
// measured: an honest copy says some 1 KB a second at most (s7-logq: 2 lines each 15 frames, a menu open) and has one run a start of its game.
inline constexpr std::size_t   kLogLineMost = 64 * 1024;       // a line not ended yet: past it, written cut
inline constexpr std::size_t   kLogPendingMost = 8u << 20;     // not written yet (a disk that stands): past it no piece is taken; it comes again
inline constexpr std::uint64_t kLogFileMost = 256u << 20;      // partner-log.txt: some 30 hours of three such copies; past it, no more is written
inline constexpr int           kLogRunsMost = 256;             // one player's runs in one game of this copy's: a further one is not taken
inline constexpr std::uint64_t kLogMost = std::uint64_t{1} << 40; // no log is this long (a piece past it is refused)

// kLogPiece's payload: 1 to kLogPieceBytes bytes of the sending copy's log.
struct LogPiece {
    std::uint32_t run = 0;    // its game run: a random number a start, never 0, so a relaunch begins a section of its own
    std::uint64_t base = 0;   // the oldest byte it still keeps for this reader: below it the reader can never have the rest
    std::uint64_t offset = 0; // where these bytes are in its log
    std::string   bytes;
    friend bool operator==(const LogPiece &, const LogPiece &) = default;
};
void                    WriteLogPiece(wire::Writer &w, const LogPiece &piece);
std::optional<LogPiece> ReadLogPiece(wire::Reader &r);

// kLogAck's payload: every byte of that run below `held` is here.
struct LogAck {
    std::uint32_t run = 0;
    std::uint64_t held = 0;
    friend bool operator==(const LogAck &, const LogAck &) = default;
};
void                  WriteLogAck(wire::Writer &w, const LogAck &ack);
std::optional<LogAck> ReadLogAck(wire::Reader &r);

// The copies' logs: one object a game run (a copy that links again goes on in the same run and file), on a link from Attach to
// Detach.
class CopyLogs {
public:
    struct Settings {
        std::filesystem::path log;    // this copy's own log (empty: it goes to no file, nothing to send)
        std::filesystem::path folder; // partner-log.txt's
        // A test's: called as the file's making begins, which goes on once it returns (a disk or a scanner holding the file).
        std::function<void()> making;
        // The clock of every time above; none: Endpoint::NowMs(). A test's moves with its own frames, so no busy PC moves a
        // result. Any thread's.
        std::function<long long()> now_ms;
        // The bounds above; a test's are smaller.
        std::size_t   pending_most = kLogPendingMost;
        std::uint64_t file_most = kLogFileMost;
    };
    explicit CopyLogs(Settings settings);
    ~CopyLogs(); // Stop
    CopyLogs(const CopyLogs &) = delete;
    CopyLogs &operator=(const CopyLogs &) = delete;

    // The game thread's. A link opened: `own`, the players this copy plays (its log goes under the lowest's number); its
    // Endpoint's kLog duty set; this object's thread started with the first.
    void Attach(transport::Endpoint &endpoint, wire::PlayerSet own);
    // Once a frame while attached: to each link's copy the next pieces of this copy's log, as its window and pace allow.
    void Frame();
    // Before the Endpoint goes: the duty taken back. No file is waited for: the thread writes what came after it.
    void Detach();
    // The process ends (no frame after it): off the link, what came written, the thread ended and joined.
    void Stop();
    const transport::Endpoint *Attached() const {
        return endpoint_;
    }

private:
    // This copy's log to the copy at one link's end.
    struct Outgoing {
        bool          linked = false;  // something of its copy's was heard: there is someone to send to
        std::uint64_t held = 0;        // every byte below it is there
        std::uint64_t next = 0;        // the next byte to send
        long long     tokens = 0;      // the pace's, in bytes
        long long     token_ms = 0;
        long long     moved_ms = 0;    // when an answer last moved `held`, or nothing was in flight
        long long     heard_ms = 0;    // when its copy last answered
        long long     catch_ms = -1;   // when a catch-up's piece, or the ask of one, last came by this link (-1: never)
    };
    // One player's log as it comes to this copy.
    struct Incoming {
        std::uint32_t run = 0; // (0: none heard yet)
        std::uint64_t held = 0;
        std::string   line;    // its last line, not ended yet: written once it is, or cut at kLogLineMost
        int           runs = 0; // heard, this one too (kLogRunsMost)
    };
    long long Now() const {
        return settings_.now_ms ? settings_.now_ms() : transport::Endpoint::NowMs();
    }
    void Heard(const transport::Received &received);
    void TakePiece(PlayerNo from, PeerIx link, const LogPiece &piece);
    bool TakeLines(PlayerNo from, const LogPiece &piece, bool bounded); // lock_ held; a new run: true
    void TakeAck(PeerIx link, const LogAck &ack);
    void SendTo(PeerIx link, Outgoing &to, long long now);
    void Run();
    void Work();
    void ReadOwn();
    void WriteOut(const std::string &text);

    const Settings          settings_;
    const std::uint32_t     run_;
    transport::Endpoint    *endpoint_ = nullptr; // (the game thread's; the reader thread's calls end before it goes: SetAnswer)
    std::optional<PlayerNo> own_;                // (set before the duty is)
    bool                    said_ = false;       // the sending line, once a run

    std::mutex              lock_; // what the three threads share, below; taken before the Endpoint's own
    std::condition_variable wake_;
    Outgoing                out_[kMaxPlayers];
    std::string             kept_;      // this copy's log from base_: read, not yet held by every link's copy
    std::uint64_t           base_ = 0;
    std::uint64_t           whole_ = 0; // the end of the last whole line read
    Incoming                in_[kMaxPlayers];
    std::optional<PlayerNo> last_;      // the player whose lines were written last
    std::string             pending_;   // for partner-log.txt (kLogPendingMost)
    bool                    line_said_ = false, pending_said_ = false, runs_said_ = false; // each bound said once
    bool                    linked_ = false; // on a link: its own log is read
    bool                    stop_ = false;

    std::mutex    files_lock_; // Work's: held by this object's thread; by the game thread under the twin alone
    std::ifstream own_log_;
    std::uint64_t read_at_ = 0;
    long long     read_ms_ = -1;
    bool          unread_said_ = false;
    std::ofstream file_;
    bool          made_ = false; // partner-log.txt's making tried, once a run
    std::uint64_t written_ = 0;  // bytes in it (kLogFileMost)
    bool          full_ = false;

    std::thread thread_;
};

} // namespace coop::session
