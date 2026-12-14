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
//   - over a far link (Far: the offer's head says it; s8-page-diff) no more asks a round than their answers stand kQueueMs in the
//     giver's uplink: its frame messages leave behind them and the arriver's rest word answers each, so a longer queue holds the
//     whole group (2 Mbit/s up, 128 asks at once: 750 ms). A round's asks go at once, kRoundMs apart; once one round's are all
//     answered (or overdue), the slowest of them over the quickest answer of all is the queue they stood in, and the asks a round
//     follow it, four times as many at most, never under kLeastAsks but where the queue stands far over any jitter; then the next round is watched. DC2's own: DC1's arriver is in no group yet.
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

    static constexpr long long kQueueMs = 16;
    static constexpr long long kRoundMs = 30;
    static constexpr int       kFirstAsks = 8;
    static constexpr int       kLeastAsks = 4;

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
    // ... and over a far link the asks a round from the queue the last ones stood in.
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
    long long watched_ms_ = -1; // the round watched: when it went (-1: the next), its asks (0: not all gone), their answers, the slowest
    int       watched_ = 0;
    int       answered_ = 0;
    long long queued_ms_ = -1;
    long long quickest_ms_ = -1;
};

} // namespace coop::session
