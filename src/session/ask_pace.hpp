// ask_pace.hpp: an arriver's asks paced by their answers (s7-join-edges; drift-netcode C row 11; design-principles B5, the
// load-time bar). Jep, 2026-12-14. DC1's piece sender (netplay_pieces.cpp, netplay_internal.hpp:384-400), ported to DC2's asks:
//   - a piece is asked again only once its answer is overdue: the answers' own latency (first asks only: an ask again's answer
//     may be either ask's), averaged, plus four of its deviations (never under an eighth of the average) and 40 ms, 60 ms to 2 s;
//     a second before any answer came (DC1 netplay_pieces.cpp coop-pacerdark, the direct path's bound, over PieceOverdueMs's
//     round trip and a quarter); one sample a call, the slowest answer of those since the last (coop-pacerdark: a part's
//     answers, near-identical, each a sample, took the deviation to its floor within one);
//   - at most a window of asks out: 128 at first (DC1 coop-joinbudget: from 32 a far join took 3.4 s against 1.0), one more for
//     each answer (it doubles each round trip while the link keeps up) up to 2,048 (DC1 kChunks), halved when an ask is found
//     overdue, at most once an overdue time, never under 32 (coop-mergetime);
//   - into silence (nothing answered for an overdue time: the far copy busy, its load) one ask again an overdue time, a probe,
//     and the window kept (coop-mpdjflake: a busy copy is not a lossy path);
//   - the last few, everything asked for, each again every kLastAgainMs till it is here, silence or not (coop-onesender, netplay_pieces.cpp:566-573): they
//     are small, and one lost keeps the whole back. Overdue is three round trips after a first answer, so over 250 ms each way each loss cost 1.6 s.
//   - over a far link (Far: the offer's head says it; s8-page-diff) no more asks a round than the giver's uplink carries: its frame
//     messages leave behind their answers, so a long queue there holds the whole group (2 Mbit/s up, 128 asks at once: 750 ms). A
//     round's asks go at once, kRoundMs apart. DC1's delivery-rate pacer (netplay_internal.hpp:526-560): what came in a round trip
//     is what the link carries; the asks a round grow kGrow times over it until that brings no more, then stand at the best of the
//     last four, a quarter over it one round trip in six (all of it come: they grow again). The queue is what even the quickest answer of a round trip stood in, over
//     the quickest of all: past kQueueMs the asks fall till it is gone. The slowest says nothing: an uneven link's answers come late with
//     no queue at all (coop-far-pace: by the slowest, 16 ms of it, 20 ms of jitter held 20 Mbit/s at 1, 11.3 s for a town's pages).
//   - what the link to a friend carried is known for the next fetch from them (KnownPace; DC1 keeps it within one catch-up alone), as every way back
//     otherwise finds it anew from kFirstAsks up. It is taken up only as the link shows it still carries it, in two steps, a round of kFirstAsks and
//     one of kStep (Tried): a round's asks go at once, and how far apart their answers come is what its pieces take on the way, and the line's
//     unevenness, known from then too (coop-known-pace: without that, 20 ms of it hid the pieces and the known was hardly ever taken). Too far apart: found anew, as ever. It is forgotten once more
//     asks go lost than when it was found; never by time alone (coop-known-pace: ten minutes before, less than many a floor takes), as the link has to show it each time.
// Before: 32 asks out, each again every 60 ms whatever the round trip (3-4 asks of each piece past a 180 ms round trip).
// Game-free; the selftest's (session-selftest.cpp, pace).
#pragma once

#include <algorithm>

#include "coop/core/player_types.hpp"

namespace coop::session {

constexpr int kFirstAskCount = 8;

// What a far link to one friend carried, as the last fetch over it left it (AskPace::Known).
struct KnownPace {
    double    asks = 0; // a round's (0: nothing known)
    double    lost = 0; // of its asks, the share that went lost
    long long at_ms = -1;
    double    apart_ms = 0; // how far apart the answers of one of its first rounds came: the line's unevenness, and little else
};
using KnownPaces = KnownPace[kMaxPlayers]; // by the player whose copy sent (a session's: a player's copy may be on another line in the next)

class AskPace {
public:
    static constexpr int       kTrial = kFirstAskCount - 1;  // answers of one round that show the link's pace (one of it may go lost)
    static constexpr int       kTrials = 3;                  // rounds looked at before it is found anew
    static constexpr int       kStep = 24;                   // a round's asks between the first and what is known: enough that a slower line shows past its unevenness

    static constexpr int       kFirstWindow = 128;
    static constexpr int       kLeastWindow = 32;
    static constexpr int       kMostWindow = 2048;
    static constexpr long long kUnmeasuredMs = 1000;
    static constexpr long long kLeastOverdueMs = 60;
    static constexpr long long kMostOverdueMs = 2000;
    static constexpr int       kLastAsks = 32;
    static constexpr long long kLastAgainMs = 100;

    static constexpr long long kQueueMs = 24;
    static constexpr long long kRoundMs = 30;
    static constexpr long long kTripMs = 100;     // a round trip judged is this long at least ...
    static constexpr long long kSoonMs = 60;      // ... while growing, this and kSoonAnswers once a queue shows
    static constexpr int       kSoonAnswers = 8;
    static constexpr int       kFirstAsks = kFirstAskCount;
    static constexpr int       kLeastAsks = 4;
    static constexpr double    kGrow = 1.6; // (1.65: 280 ms in a line of 2 Mbit/s, 120 ms there and back; 2: the group waits 20 ms at 4 and 5)

    long long OverdueMs() const;
    long long AgainMs(bool last) const { // when an ask not answered goes again; last: one of the last few
        return last ? std::min(OverdueMs(), kLastAgainMs) : OverdueMs();
    }
    void      Far() {
        far_ = true;
    }
    // Whether one more ask may go now, and that it went (a near link's: always).
    bool MayAsk(long long now);
    void Asked() {
        ++asked_;
        ++sent_;
    }
    int Asks() const { // a round's, over a far link
        return static_cast<int>(asks_);
    }
    int       Window() const {
        return window_;
    }
    // Before the first ask over a far link: what the link to this friend was known to carry (asked already: it goes by what it found).
    void Knowing(const KnownPace &known);
    // ... and what is known of it after these asks (nothing learned: what was known before).
    KnownPace Known(long long now) const;
    // One of the asks was one again, for an answer overdue while others came.
    void AskedAgain(long long now);
    // An answer at `now` to an ask made `latency_ms` before it; `first`: that piece was asked once (its latency a sample's).
    void Answered(long long now, long long latency_ms, bool first);
    // The answers since the last call: one sample, the slowest first ask's (none answered: nothing). Each round of asks first.
    void Sample();
    // ... and over a far link the asks a round, from what came in the last round trip and the queue it stood in.
    void Follow(long long now);
    // Asks found overdue at `now` while answers come (a lost datagram): the window halved, at most once an overdue time.
    void Lost(long long now);
    // Nothing answered for an overdue time while asks are out (from `asked_ms`, the first ask, when nothing was ever answered).
    bool Silent(long long now, long long asked_ms) const;
    // Into silence, whether an ask again may go now (one an overdue time), and that one went.
    bool ProbeDue(long long now) const;
    void Probed(long long now) {
        probe_ms_ = now;
    }

    long long AnswerMs() const { // the answers' averaged latency (-1: none yet)
        return answers_ > 0 ? static_cast<long long>(average_ms_) : -1;
    }

private:
    void Tried(long long now, long long latency_ms);
    void Apart(long long now, long long asked);

    KnownPace known_;              // (asks 0: nothing)
    bool      trying_ = false;     // whether the link still carries it, by the first rounds' answers
    bool      taken_ = false;      // ... it does: asked at it since
    bool      worse_ = false;      // more went lost than when it was found
    int       step_ = kFirstAsks;  // the asks a round it is tried at
    long long round_asked_ms_ = -1; // the first rounds, how far apart their answers came: this one, its answers, its first; the sum and how many
    int       round_answers_ = 0;
    long long round_first_ms_ = -1;
    double    apart_sum_ = 0;
    int       aparts_ = 0;
    long long trial_ms_ = -1;      // the round looked at: when it was asked, its answers, the first's and how many rounds before it
    int       trial_answers_ = 0;
    long long trial_first_ms_ = -1;
    int       trials_ = 0;
    long long sent_ = 0;           // every ask, and those again
    long long again_ = 0;
    int       window_ = kFirstWindow;
    double    average_ms_ = 0;
    double    deviation_ms_ = 0;
    long long answers_ = 0;       // samples taken
    long long slowest_ms_ = -1;   // the slowest first ask's answer since the last sample (-1: none)
    long long last_answer_ms_ = -1;
    long long halved_ms_ = -1;
    long long probe_ms_ = -1;
    bool      far_ = false;
    double    asks_ = kFirstAsks; // a round's
    long long round_ms_ = -1;  // when this round's went, and how many
    int       asked_ = 0;
    double    every_ms_ = 1000.0 / 30.0; // a round's own length: the game's frames, the first past kRoundMs
    bool      short_ = false;     // a round of this round trip asked less than it might: what came says nothing of the link's most
    long long trip_ms_ = -1;      // the round trip judged: since when (-1: no answer yet), its answers, first asks' and the quickest of those
    int       came_ = 0;
    int       came_first_ = 0;
    long long soonest_ms_ = -1;
    bool      growing_ = true;
    double    best_[4] = {};      // the asks a round the last round trips' answers came to
    int       trips_ = 0;
    double    top_ = 0;           // while growing: the most so far, and the round trips that brought no more
    int       flat_ = 0;
    long long quickest_ms_ = -1;
};

} // namespace coop::session
