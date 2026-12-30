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
//     and the window kept (coop-mpdjflake: a busy copy is not a lossy path).
//   - over a far link (Far: the offer's head says it; s8-page-diff) no more asks a round than the giver's uplink carries: its frame
//     messages leave behind their answers, so a long queue there holds the whole group (2 Mbit/s up, 128 asks at once: 750 ms). A
//     round's asks go at once, kRoundMs apart. DC1's delivery-rate pacer (netplay_internal.hpp:526-560): what came in a round trip
//     is what the link carries; the asks a round grow kGrow times over it until that brings no more, then stand at the best of the
//     last four, a quarter over it one round trip in six (all of it come: they grow again). The queue is what even the quickest answer of a round trip stood in, over
//     the quickest of all: past kQueueMs the asks fall till it is gone. The slowest says nothing: an uneven link's answers come late with
//     no queue at all (coop-far-pace: by the slowest, 16 ms of it, 20 ms of jitter held 20 Mbit/s at 1, 11.3 s for a town's pages).
// Before: 32 asks out, each again every 60 ms whatever the round trip (3-4 asks of each piece past a 180 ms round trip).
// Game-free; the selftest's (session-selftest.cpp, pace).
#pragma once

namespace coop::session {

class AskPace {
public:
    static constexpr int       kFirstWindow = 128;
    static constexpr int       kLeastWindow = 32;
    static constexpr int       kMostWindow = 2048;
    static constexpr long long kUnmeasuredMs = 1000;
    static constexpr long long kLeastOverdueMs = 60;
    static constexpr long long kMostOverdueMs = 2000;

    static constexpr long long kQueueMs = 24;
    static constexpr long long kRoundMs = 30;
    static constexpr long long kTripMs = 100;     // a round trip judged is this long at least ...
    static constexpr long long kSoonMs = 60;      // ... while growing, this and kSoonAnswers once a queue shows
    static constexpr int       kSoonAnswers = 8;
    static constexpr int       kFirstAsks = 8;
    static constexpr int       kLeastAsks = 4;
    static constexpr double    kGrow = 1.4;

    long long OverdueMs() const;
    void      Far() {
        far_ = true;
    }
    // Whether one more ask may go now, and that it went (a near link's: always).
    bool MayAsk(long long now);
    void Asked() {
        ++asked_;
    }
    int Asks() const { // a round's, over a far link
        return static_cast<int>(asks_);
    }
    int       Window() const {
        return window_;
    }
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
