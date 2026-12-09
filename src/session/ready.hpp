// ready.hpp: the ready table (stage 9 task 6; DC1's coop_ready.hpp and .cpp, ported). Jep, 2026-12-16.
// A story scene that needs everyone asks everyone: every other player of the group at once, each on their own screen; the player who
// started it waits in a box with a row for each of them and two buttons, START NOW and CANCEL. This is the decision alone: who was
// asked, what each said, and what comes of it. The rules, for any number of players (DC1's):
//   - everyone's yes starts it by itself, with everyone;
//   - START NOW starts it with those who said yes; the others stay where they are;
//   - CANCEL, or the starter gone, starts nothing: nobody moves;
//   - a player who leaves while asked, or after a yes, counts as a no: the starter decides;
//   - a question never runs out (DC1's coop-askwait; memory requests-no-expiry); a busy player's waits unseen until they are free.
// It reads nothing of the game, of a pad or of a clock: the world's step asks it on every copy of the group on the same tick, with
// what the group agreed on. A value and no static: its owner (the step's module, marked SHARED there) holds one, sums and carries it
// by its bytes (Write), and an arriver takes it whole (Read: DC1's Take), so a copy that comes in mid-question has the same rows,
// hand and buttons. No address in it and no leftover: closed, it is the same everywhere whatever it decided last. What a close
// decided is handed back by it (ReadyDecision) and never kept (DC1 kept the last table; apart, two copies' differed and the sums
// parted: its coop-readylast). The twins: ready-no-autostart, ready-start-now-all, ready-cancel-starts.
// Not taken from DC1: the calls from a host apart (kHostCall, kHostDoor: no DC2 caller), QuestionTimedOut (called by its test alone),
// Restore (a second way in beside Take), FirstAsked (each copy draws its own player's question: Asking), the rows' shown words (view's).
// Game-free: session-selftest.cpp, case `ready`.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

enum class ReadyKind : std::uint8_t {
    kNone,         // no question open
    kStoryStart,   // a story door, a story point of a place, the Georama's event pick
    kItemScene,    // an item used at its spot starts a story scene
    kStoryArrival, // a place's story as a player arrives there, apart: its starter held on black
    kCount
};

enum class ReadyStatus : std::uint8_t {
    kNotAsked, // the starter, or a player not here as it opened
    kPending,  // asked, not answered yet
    kAccepted,
    kDeclined, // said no, or left
    kCount
};
const char *ReadyStatusName(ReadyStatus status); // (for a log line)

// The box's two buttons, START NOW first. The hand starts on CANCEL: a button held from the start never starts anything.
enum class ReadyButton : std::uint8_t { kStartNow, kCancel, kCount };
enum class ReadyPick : std::uint8_t { kNone, kCancel, kStartNow }; // what the starter pressed this tick

enum class ReadyOutcome : std::uint8_t {
    kWaiting,  // still open (or none is)
    kStartAll, // everyone said yes
    kStartNow, // the starter's START NOW
    kCancel,   // the starter's CANCEL, or the starter is gone
};
// What the table came to: read in the call that closed it, by every copy on that tick.
struct ReadyDecision {
    ReadyOutcome            outcome = ReadyOutcome::kWaiting;
    ReadyKind               kind = ReadyKind::kNone;
    std::optional<PlayerNo> starter;
    wire::PlayerSet         goes;  // who the scene starts with, the starter among them (nobody on kCancel)
    wire::PlayerSet         stays; // the asked players it does not take
    friend bool             operator==(const ReadyDecision &, const ReadyDecision &) = default;
};

class ReadyTable {
public:
    // Asks every player of `here` (the group's) but the starter. False, nothing changed, when one is open already or nobody else is
    // here (the start is the starter's alone).
    bool Open(ReadyKind kind, PlayerNo starter, wire::PlayerSet here);
    // Which buttons the box offers: no CANCEL for an arrival (it cannot be undone), no START NOW while the scene waits for one
    // certain player (player 1's story). One not offered takes nothing.
    void Buttons(bool cancel, bool start_now);

    bool IsOpen() const {
        return kind_ != ReadyKind::kNone;
    }
    ReadyKind kind() const {
        return kind_;
    }
    std::optional<PlayerNo> starter() const { // (nothing while none is open)
        return starter_;
    }
    ReadyStatus StatusOf(PlayerNo player) const {
        return status_[player.row()];
    }
    wire::PlayerSet Asked() const;    // the box's rows, by player number
    wire::PlayerSet Accepted() const; // of them, who said yes
    bool            OffersCancel() const {
        return cancel_;
    }
    bool OffersStartNow() const {
        return start_now_;
    }
    ReadyButton hand() const {
        return hand_;
    }
    std::uint32_t changes() const { // counts each change of a row or a button: the box is laid out again on each
        return changes_;
    }

    // The player's question is up on their screen; or it waits, unseen, for the player to be free (a menu, a talk, a scene).
    bool Asking(PlayerNo player) const;
    bool Waits(PlayerNo player) const;
    void QuestionWaits(PlayerNo player, const char *why);
    void QuestionComesUp(PlayerNo player);
    // The player's answer, taken only while their question is up.
    void Answer(PlayerNo player, bool yes);
    // The player left the group (a quit, a drop, a parting). The starter's: the next Decide closes it, nothing started.
    void Left(PlayerNo player);

    void MoveHand();
    // Each tick, with the starter's press if any. Anything but kWaiting closed the table.
    [[nodiscard]] ReadyDecision Decide(ReadyPick pick);
    // Closed by the caller with nothing decided (the place left, the players together again).
    void Close(const char *why);

    // Its bytes, every field by its value: the same length always, the same bytes on every copy whose table is the same. Read takes
    // them through the checked reader: a table no run of the calls above could make is refused whole.
    static constexpr std::size_t     kBytes = 5 + sizeof(std::uint32_t) + kMaxPlayers;
    void                             Write(wire::Writer &w) const;
    static std::optional<ReadyTable> Read(wire::Reader &r);

    friend bool operator==(const ReadyTable &, const ReadyTable &) = default;

private:
    void SetStatus(PlayerNo player, ReadyStatus status, const char *how);

    ReadyKind               kind_ = ReadyKind::kNone;
    std::optional<PlayerNo> starter_;
    bool                    starter_left_ = false;
    ReadyStatus             status_[kMaxPlayers] = {};
    bool                    waits_[kMaxPlayers] = {}; // (of a pending one)
    ReadyButton             hand_ = ReadyButton::kCancel;
    bool                    cancel_ = true;
    bool                    start_now_ = true;
    std::uint32_t           changes_ = 0;
};

} // namespace coop::session
