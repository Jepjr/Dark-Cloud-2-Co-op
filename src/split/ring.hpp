// ring.hpp: the split screen's frame ring, one shared mapping per session on one PC (plan.md stage 11; s11-split-ring). Jep,
// 2026-12-20. DC1's coop_split.cpp SharedRing kept as it is: a header, then per view a block (its copy's pid, its frames' three
// slots under a seqlock, the newest published, the one being read, the newest the reader took) and its slots' pixels. A view's
// copy publishes each picture it shows (present\split_view.cpp); a reader takes each view's newest (reader.hpp). No game in it. With
// them the words between the window (present\split_window.cpp) and its copies (s11-split-window; DC1's Control block): each pane's size,
// player and controller, the keys held in the window, the game the first pane's player is in, for the others to join, the display settings
// they all have, the moment a view's copy is in, the window's close.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "coop/core/max_players.hpp"

namespace coop::split {

inline constexpr int kViews = kMaxPlayers; // one pane a player, every player on this PC (design-principles H)
inline constexpr int kSlots = 3;           // DC1's triple buffer: one being written, one newest, one being read

// What the window says in a pane whose game cannot draw. Its letters are the game's, which the window has none of: each pane's game draws both
// ahead, while it plays (view pane_words.cpp).
enum class PaneWord : int { kWaits, kStopped, kCount };
inline constexpr std::size_t kWordPixels = 1600 * 480; // the largest box: a pane's as high as a 4K display's is some 1450 wide

// How a pane's game is started once more after it ended by itself: the game it was in, as it joined it (local_play.hpp SplitAsk), and its player.
struct AgainWords {
    std::string   join; // "" none said
    bool          by_code = false;
    int           asker_port = 0;
    std::uint64_t who = 0;
    std::string   profile;
    int           hero = -1;
    int           language = 0;
    bool          operator==(const AgainWords &) const = default;
};

// A picture's identity, written with it.
struct FrameTag {
    std::uint32_t seq = 0;          // the copy's own count of the pictures it showed (1, 2, ...): a gap is a picture never published
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t request = 0;      // the reader's request it answers (Request below), 0 shown unasked
    std::uint64_t hash = 0;         // RGBA hash (Hash below) when the copy verifies (DC2_SPLIT_VERIFY=1), else 0
    std::int64_t  shown_ns = 0;     // when the copy showed it (NowNs)
    std::int64_t  published_ns = 0; // when it was in the ring
    std::int64_t  tick_ns = 0;      // a tick of the copy's clock
    // where its milliseconds went (DC1's pane-look and split-vserve): each the moment that stage ended, shown_ns the first's start
    std::int64_t  asked_ns = 0;     // its request's moment
    std::int64_t  picked_ns = 0;    // its game took the request up (until then it was in its tick, or drawing)
    std::int64_t  queued_ns = 0;    // its copy off the card submitted
    std::int64_t  reached_ns = 0;   // the publishing thread turned to it
    std::int64_t  carded_ns = 0;    // its fence seen signalled
    std::int64_t  ready_ns = 0;     // hashed, and read out of the copy's buffer when it is held
    std::int64_t  publishing_ns = 0; // its copy into the ring began
    std::uint32_t depth = 0;        // the copies on the card as it was queued, itself counted
    std::uint32_t pad = 0;
};

// The steady clock both sides read (QueryPerformanceCounter: one clock for every process on the PC), in nanoseconds.
std::int64_t NowNs();
// FNV-1a over 64-bit words, then the tail: a picture's bytes, cheap enough for every frame of a row.
std::uint64_t Hash(const std::uint8_t *bytes, std::size_t size);

class Ring {
public:
    // The session's ring, made by whichever copy comes first and found by the rest (one CreateFileMapping: no race); slot_pixels
    // must be the same on every copy (SlotPixelsWanted). Nothing, with why_not set: the mapping could not be made or mapped,
    // its maker never finished it, or it is another build's ring or holds slots of another size (its slot_bytes in *their_slot_bytes).
    enum class Refused { kNone, kNotMade, kNeverReady, kWrongBuild, kWrongSize };
    static std::unique_ptr<Ring> Open(const std::string &session, std::uint64_t slot_pixels, Refused *why_not, std::uint64_t *their_slot_bytes);
    static const char           *Why(Refused why);
    ~Ring();

    // A copy takes the first free view (its pid there), or the first whose copy has ended (a killed or closed copy's view is free
    // again, its pictures and marks cleared: a copy that comes back, or a later one, gets a view); -1: every view's copy is live.
    int  Claim(std::uint32_t pid);
    // The view this copy was started for: its own, whoever had it (a copy that ended), their marks cleared; false for no such view.
    bool ClaimView(int view, std::uint32_t pid);
    // The view's copy: its pid (0: none), the moment it said it ends (a test's kill), its last sign of life.
    std::uint32_t Pid(int view) const;
    void          Ending(int view, std::int64_t ns);
    std::int64_t  EndingNs(int view) const;
    void          Beat(int view, std::int64_t ns);
    std::int64_t  BeatNs(int view) const;

    // The reader asks a view for its next picture, at the moment ns (DC1's Request and PendingRequest: the copies are paced to the
    // reader, never the reader to a copy). The view answers the newest request once: its seq, unlike the last one it answered.
    // Returns the request's seq.
    std::uint32_t Request(int view, std::int64_t ns);
    bool PendingRequest(int view, std::uint32_t answered, std::uint32_t &seq, std::int64_t &ns) const;
    // The seq of the newest picture the view's game has shown, in the ring yet or not (the reader tells a late one from none).
    void          Shown(int view, std::uint32_t seq);
    std::uint32_t ShownSeq(int view) const;
    // The graphics card's memory the view's copy holds, in MB (its own word, once a second), -1 not known.
    void         CardMemory(int view, std::int32_t mb);
    std::int32_t CardMemoryMb(int view) const;

    // The writer (one per view): a picture into the slot neither newest nor read, then made the newest.
    void Publish(int view, FrameTag tag, const std::uint8_t *rgba);
    // The newest the reader took (DCO-616: a copy publishes the next only once the one before was taken).
    std::uint32_t TakenSeq(int view) const;

    // The reader: the view's newest, if newer than after_seq; its slot is the reader's, never written, until EndRead. Taken: the reader
    // has it, so the view may publish its next (into the third slot, though this one is still read).
    bool BeginRead(int view, std::uint32_t after_seq, FrameTag &tag, const std::uint8_t *&pixels);
    void Taken(int view, std::uint32_t seq);
    void EndRead(int view);

    // The window's words to a view: its pane's size (0 x 0: none said), the controller it opens (its device path, "" none), the keys
    // held for it (by SDL scancode, a bit each, and the modifiers); each read whole or not at all (false: nothing new since seen).
    void SetPaneSize(int view, std::uint32_t width, std::uint32_t height);
    bool PaneSize(int view, std::uint32_t &width, std::uint32_t &height) const;
    void SetPad(int view, const std::string &path);
    std::string Pad(int view) const;
    struct Keys {
        std::uint32_t bits[16] = {};
        std::uint32_t mod = 0;
        bool          operator==(const Keys &) const = default;
    };
    void SetKeys(int view, const Keys &keys);
    bool TakeKeys(int view, std::uint32_t &seen, Keys &keys) const;
    // The sound device a view's copy plays on, by its name ("": none said), for the panes that open later.
    void        SaySound(int view, const std::string &device);
    std::string Sound(int view) const;
    // A view's words: its player's number (0: in no session), and that its copy has ended (the window's, once it saw it gone).
    void SayPlayer(int view, int number);
    int  Player(int view) const;
    void SetLeft(int view, bool left);
    bool Left(int view) const;
    void SayHosts(int view, bool hosts); // its copy's word: the session is its own, and ends with it
    bool Hosts(int view) const;
    bool There(int view) const; // it has a copy, which neither left nor says it ends
    // Its game ended by itself and its pane stays, to join again (the window's word, with SetLeft): its controller is still its player's.
    void SetStopped(int view, bool stopped);
    bool Stopped(int view) const;
    // Its copy's words: how it is started again; and that its way to the host has none yet (lobby NoWayYet).
    void       SayAgain(int view, const AgainWords &words);
    AgainWords Again(int view) const; // (join "": none, or being said now)
    void       SayNoWay(int view, bool none);
    bool       NoWay(int view) const;
    // A box of the pane's (PaneWord), as its game drew it: RGBA, alpha 0xFF whole. Read gives one past `seen`, whole, or nothing now.
    bool SayWord(int view, PaneWord word, std::uint32_t width, std::uint32_t height, const std::uint8_t *rgba); // (false: too large)
    bool ReadWord(int view, PaneWord word, std::uint32_t &seen, std::uint32_t &width, std::uint32_t &height, std::vector<std::uint8_t> &rgba) const;
    // Its game is in a load: its screen dark, or the game's loading card (the window takes a new layout only then: panes.hpp).
    void         SetLoading(int view, bool loading);
    bool         Loading(int view) const;
    std::int64_t LoadedNs(int view) const; // when its last load ended (NowNs), 0 none yet
    void         SayPlays(int view, bool plays); // its copy's word: it came to its group in a town or on a floor, with nothing to catch up on; till its session ends
    bool         Plays(int view) const;          // its copy is here and plays: its player in the session, its load over, its word said
    // The moment its copy is in (moment.hpp's word) and when it said so, each frame.
    void          SayMoment(int view, std::uint32_t word, std::int64_t ns);
    std::uint32_t Moment(int view) const;
    std::int64_t  MomentNs(int view) const;
    // The lobby in play (window_lobby.hpp): the view that asks the first one for it and since when (-1: none), and the presses each held view gives it.
    void          AskLobby(int view, std::int64_t ns);
    int           LobbyAsk() const;
    std::int64_t  LobbyAskNs() const;
    void          GiveLobbyKeys(int view, std::uint32_t pressed);
    std::uint32_t TakeLobbyKeys(int view); // (once)
    // The window's: its process (0: none yet), whether the keyboard is in it, and that it closes: every copy of it ends.
    void          SetWindow(std::uint32_t pid);
    std::uint32_t WindowPid() const;
    void          SetUp(); // it shows its first picture: the copy whose own window it stands for may hide that one
    bool          Up() const;
    void          SetFocused(bool focused);
    bool          Focused() const;
    void          Close();
    bool          Closing() const;
    // The layout chosen (panes.hpp's Layout by number; -1: none yet): any view's word, the last one said.
    void SetLayout(int layout);
    int  Layout() const;
    // The game the first pane's player is in, as a player's Join would have it typed: its host's address, or its code (`by_code`); ""
    // in none. DC1's NetplayLocalJoinAddress: this PC's own when it hosts, else the host it joined. Said by the first pane's copy
    // alone; read whole or not at all (false: being said now).
    struct Game {
        bool        by_code = false;
        std::string typed;
        bool        operator==(const Game &) const = default;
    };
    void SetGame(const Game &game);
    bool ReadGame(Game &game) const;
    // The window's one set of display settings (display_set.hpp), as a text: said by any view, or by the window (writer kViews), each in
    // a place of its own, so a copy that ends inside its write spoils nobody else's; the last one said is everybody's. Say returns its
    // number (0: too long, not said); Read gives the newest past `seen`, whole, or nothing now.
    std::uint32_t SayDisplay(int writer, const std::string &text);
    bool          ReadDisplay(std::uint32_t &seen, std::string &text) const;
    bool          DisplaySaid() const;

    struct Header; // (ring.cpp's: the mapping's layout)

    std::uint64_t SlotBytes() const { return slot_bytes_; }
    std::size_t   Bytes() const;

private:
    Ring() = default;
    std::uint8_t *SlotPixels(int view, int slot) const;
    std::uint8_t *WordPixels(int view, PaneWord word) const;
    void          Fresh(int view);

    void         *mapping_ = nullptr;
    std::uint8_t *base_ = nullptr;
    Header       *header_ = nullptr;
    std::uint64_t slot_bytes_ = 0;
};

// Whether the process `pid` has ended (its handle signalled, or its exit code set).
bool Ended(std::uint32_t pid);

// The pixels a slot holds: the largest display's, else 1920 x 1080's: the pane left alone has the whole window. DC1's
// SlotPixelsWanted held half and showed that pane scaled up; every pane here is drawn sharp (the owner's decision 162). The pages of a
// slot no picture reached are never touched: the memory is what the panes' own sizes write.
std::uint64_t SlotPixelsWanted();
// The copy that begins a split, before its ring: a slot holds its whole window too, which can be larger than any display (one across two of them, or a PC whose
// display went): its first picture is that size, and until the split window has it no pane gets its own size. The games it starts are told the same number.
void RoomForWindow(int width, int height);

} // namespace coop::split
