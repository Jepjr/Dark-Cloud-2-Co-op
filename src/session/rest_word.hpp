#pragma once
// rest_word.hpp: a copy's players at rest by its own word while its game thread is away: in a load, or on its way in (s7-loads,
// s8-join). Moved out of lockstep.hpp unchanged but for the word's reach (s7-group-stands-far-friend). Jep, 2026-12-27.
#include "coop/session/lockstep.hpp"

#include <array>
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace coop::session {

// The answer a copy's Endpoint reader thread gives for it while its game thread is in a load (s7-loads; transport SetAnswer):
// to every frame message of its group, a RestWord for its players through that message's next + Reach, at most `cap` (kKept: what
// this copy can hold of the group's frames to replay). It reads only the datagram and what it was given here, never the game nor
// the Lockstep (the game thread's), and sends through the Endpoint's one sender.
// Reach (s7-group-stands-far-friend): the answer to a message makes its way back too, where a live copy's input makes one way. So
// the word goes on as far as the way there and back is long, and a frame, the input delay at least: with the delay alone (before)
// the group stood at each frame for a friend 50 ms away or more. How long that way is, each message says: it
// tells through which frame its sender has these players' input, so which word it had, and that word answered an earlier next.
// (DC1's StarJoinDelay: a joiner's first delay by its link's acknowledged round trip, netplay_join.cpp:1185.)
// Its numbers are the reader thread's, read by the game thread at any time (Load).
class LoadWord {
public:
    struct Own {
        PlayerNo   player;
        Tick       from = 0; // its first frame not given before the load
        FrameInput input;    // at rest
    };
    // `trip`: the way there and back in frames, where the link has measured it: the least the word counts on, for a copy that stood in a load of its
    // own took few frames while an answer was under way, and its message says too short a one. Nothing: kTripUnsaid until a message says it.
    LoadWord(transport::Endpoint &endpoint, wire::PlayerSet own, wire::PlayerSet group, wire::PlayerSet hearers, std::vector<Own> players, int delay, Tick cap,
             std::optional<int> trip = std::nullopt, Tick stay = -1); // stay: its lockstep's (Lockstep::Stay), an arrival's its offer's pads_from
    static constexpr int kTripUnsaid = 8; // (an arriver's: the room its offer leaves for its head and its first word, kOfferLead)
    // The first word of a load, unasked (the game thread's, before the first answer): the group's next message is a frame away, and its
    // answer comes too late over a way longer than the delay. The frames until it comes are said now.
    void Begin();
    void Heard(const transport::Received &received); // the reader thread's
    Tick Through() const { // the last frame its words said (below every player's `from`: none said)
        return through_.load();
    }
    int Trip(PlayerNo copy) const { // the frames that went by there until a word's answer was in, as its newest message says it (-1: not known)
        return trip_[copy.row()].load();
    }
    long long words() const {
        return words_.load();
    }
    bool capped() const { // a word stopped at the cap: the group waited for this copy's load past kKept
        return capped_.load();
    }
    const std::vector<Own> &players() const {
        return players_;
    }
    // One frame has one giver (the game thread's, before it gives its own input for `frame`): where no word has reached the frame,
    // which is where this copy has caught up with every message its reader thread has answered, the frame is its own input's and no
    // word says it after; a copy still behind claims nothing. The words go on past it, so the group never waits for a copy that
    // falls behind again. Returns Through, read with the claim.
    Tick Claim(Tick frame);
    // A stop's (s12-stops-play-on): made at each frame's end, it says nothing till this copy's game has stood `ms`, whatever stopped it. Woke: the
    // game thread's, as it goes on: whether the word spoke (it is a load's from here on, StandWord's caller takes it on); one that has not never will.
    void SpeaksAfter(long long ms);
    bool Woke();
    // With the group, its first pictures to come (Load::End): it answers only while this copy's game has stood `ms`, a frame longer than a frame is.
    // Answering every message, it was always ahead of the player's own frames, and their presses counted for nothing. 0: every message, as behind.
    void OnlyStood(long long ms) {
        stood_ms_.store(ms);
    }

private:
    void Say(Tick through, Tick next); // through `through`, known as the group stood at `next`
    void Measure(PlayerNo from, const FrameMessage &message);
    int  Reach() const;

    transport::Endpoint &endpoint_;
    wire::PlayerSet      own_;
    wire::PlayerSet      group_, hearers_; // whose frames move the word (a load's: every player another copy plays); whom it is said to
    std::vector<Own>     players_;
    int                  delay_;
    Tick                 cap_, stay_;
    std::optional<int>   first_trip_;
    std::array<std::atomic<int>, kMaxPlayers> trip_; // the way to each player's copy and back, as its newest message says it (-1: not yet; the reader thread's)
    std::deque<std::pair<Tick, Tick>> said_; // the words not known there yet: through which frame, and the group's next each answered (under lock_)
    std::atomic<Tick>      through_{-1}; // (written by the reader thread alone, under lock_)
    std::mutex             lock_;        // a word's frames and a claim's: never both one frame's
    Tick                   claimed_ = -1; // the last frame its own input gives (under lock_)
    std::atomic<long long> after_ms_{0};  // SpeaksAfter's (0: a load's, it speaks at once)
    std::atomic<long long> stood_ms_{0};  // OnlyStood's
    bool                   spoke_ = false, over_ = false; // it said a frame; Woke before it did (under lock_)
    std::atomic<long long> words_{0};
    std::atomic<bool>      capped_{false};
};

// A copy's load from its start to its being with the group again (s7-loads), on the game thread: made as the load starts, it
// sets the copy's LoadWord as its Endpoint's answer for its own players from their last frame given; Keep, before each frame's
// own input once the load is over, puts its players at rest through what the word has said (so the copy's own messages say the
// same, and its own input for those frames is dropped); Behind: the group past this copy at all (its replay goes on, at once);
// End, once it is not, takes the word back and puts them at rest through its last frame: from the frame after, their own input
// counts (its replay's own inputs gave every frame to Next() + delay - 1, past a word stopped at its cap too). The replay
// is part of the load, to the group's own frame (not to within the delay, which would leave the group's next frames waiting on
// this copy's first inputs): the group never waits for it. A copy closed in a load: the word taken back.
// The word is taken back only kFirstPictures frames after that: the replay draws nothing, so the place's pictures are made in the first frames drawn with
// the group, one of them 46 to 96 ms long (join-first-picture), and with no word the group waited for it. Its player's own input counts meanwhile
// (LoadWord::Claim): the word is silent but while such a frame lasts (OnlyStood), and speaks to every message again where the copy fell behind.
// `held`: the group's frames this copy can hold to replay (kKept; past them the word stops and the group waits, said). The
// selftest's load past it gives a smaller one, so that path runs in a second, not after half a minute of load.
class Load {
public:
    Load(transport::Endpoint &endpoint, Lockstep &lockstep, Tick held = kKept);
    // An arriver's (offer.hpp): the word its link set as its Endpoint's answer when it opened, before any lockstep (its players at
    // rest from frame 0, with no cap: its replay reads the leader's log, not only what its ring holds), taken on by the lockstep
    // the offer made, as a load's: kept, ended once the arriver is with its group.
    Load(transport::Endpoint &endpoint, Lockstep &lockstep, std::shared_ptr<LoadWord> word);
    Load(const Load &) = delete;
    Load &operator=(const Load &) = delete;
    ~Load();
    void Keep();
    bool Behind() const;
    bool End(); // asked once a frame: whether it ended (this copy with its group again, its first pictures made)
    static constexpr int kFirstPictures = 8; // (the long one was the third)
    // The word taken back now, behind the group or not (a copy that leaves in a load or its replay, s7-leave): its players at
    // rest through what the word said, so the frame its Leave gives comes after every frame the word gave.
    void Stop();
    Tick From() const {
        return from_;
    }
    const LoadWord &word() const {
        return *word_;
    }

private:
    bool Alone() const; // nobody else in its group

    transport::Endpoint      &endpoint_;
    Lockstep                 &lockstep_;
    std::shared_ptr<LoadWord> word_;
    Tick                      from_ = -1;
    bool                      answering_ = false;
    int                       pictures_ = kFirstPictures; // frames with the group still to come before its word ends
};

// Whether this copy's player's own presses count now, asked after Keep: what a screen held black for a friend's world waits for (arrival_hold.hpp).
// A load's last eight frames are its friends' (first pictures), and no reason to hold its own player.
// behind: Load::Behind as the last step ended, as the catch-up goes by. Asked anew at the frame's start, a frame's wait later, the clock alone calls it late.
inline bool PressesCount(const Lockstep &lockstep, bool behind, PlayerNo own) {
    return !behind && lockstep.Takes(own);
}

// The word for a stop that may come (s12-stops-play-on; better than DC1's 15 s wait, its ledger): set as this copy's Endpoint's answer at a frame's
// end, its players at rest from their next frame not given. A game that stands kStandPlaysMs, its program alive, is then as one in a load: the
// others play on, and it catches up (Load, on the word). One rule for every stop: no menu, save or page is named.
inline constexpr long long kStandPlaysMs = 500;
std::shared_ptr<LoadWord> StandWord(transport::Endpoint &endpoint, Lockstep &lockstep);

} // namespace coop::session
