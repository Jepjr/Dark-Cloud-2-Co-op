// ask_pace.cpp: an arriver's asks paced by their answers (ask_pace.hpp). Jep, 2026-12-14.
#include "coop/session/ask_pace.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace coop::session {

static constexpr long long kSameRoundMs = 10; // (a round's asks go at once, the next kRoundMs later)

long long AskPace::OverdueMs() const {
    if (answers_ == 0) {
        return kUnmeasuredMs;
    }
    const double deviation = std::max(deviation_ms_, average_ms_ / 8.0);
    return std::clamp(static_cast<long long>(average_ms_ + 4.0 * deviation) + 40, kLeastOverdueMs, kMostOverdueMs);
}

void AskPace::Knowing(const KnownPace &known) {
    if (sent_ == 0 && known.asks > kFirstAsks && known.at_ms >= 0) { // (no more than the first asks: nothing to take up)
        known_ = known;
        trying_ = true;
    }
}

KnownPace AskPace::Known(long long now) const {
    const double best = *std::max_element(std::begin(best_), std::end(best_));
    if (!far_ || worse_) {
        return {};
    }
    if (best <= 0) {
        return known_;
    }
    // (still growing as the bytes ended: the link carries that at least, and what was known is not gainsaid)
    return {growing_ ? std::max(best, known_.asks) : best, sent_ > 0 ? static_cast<double>(again_) / static_cast<double>(sent_) : 0.0, now, aparts_ > 0 ? apart_sum_ / aparts_ : known_.apart_ms};
}

// How far apart the answers of a round of the first few came, each round asked at once.
void AskPace::Apart(long long now, long long asked) {
    if (aparts_ >= kTrials) {
        return;
    }
    if (asked > round_asked_ms_ + kSameRoundMs) {
        round_asked_ms_ = asked, round_first_ms_ = now, round_answers_ = 0;
    } else if (asked < round_asked_ms_ - kSameRoundMs) {
        return; // (an earlier round's, come late)
    }
    if (++round_answers_ == kTrial) {
        apart_sum_ += static_cast<double>(now - round_first_ms_);
        ++aparts_;
    }
}

// An answer while the link is tried: once one round's asks are answered, whether they came no further apart than what is known lets them: half as long again
// as its pieces take, and the line's own unevenness as it was then. First by a round of the first asks, then by one of kStep: up to there a line gone slow
// hides in the unevenness (20 ms of it, 8 pieces take 12 ms at 5 Mbit/s and 3 at 20), and there it does not.
void AskPace::Tried(long long now, long long latency_ms) {
    const long long asked = now - latency_ms;
    if (asked > trial_ms_ + kSameRoundMs) {
        trial_ms_ = asked;
        trial_answers_ = 0;
        trial_first_ms_ = now;
    } else if (asked < trial_ms_ - kSameRoundMs) {
        return; // (an earlier round's, come late)
    }
    if (++trial_answers_ != step_ - 1) { // (one of it may go lost; a round of the step before has not so many)
        return;
    }
    // (0.8: the friend's wait holds at every speed; 1.25: 20 ms at 2 and 6 Mbit/s, the bar 17)
    const double piece_ms = every_ms_ / known_.asks, uneven_ms = std::max(0.0, known_.apart_ms - piece_ms * (kTrial - 1));
    if (static_cast<double>(now - trial_first_ms_) > 1.5 * piece_ms * (step_ - 2) + 0.8 * uneven_ms + 3.0) { // (3: the clock's ms, and what an even link varies)
        trying_ = ++trials_ < kTrials;
        return;
    }
    const double most = known_.asks * 0.75; // (under it, and from there it grows as ever)
    trying_ = step_ < kStep && most > kStep;
    taken_ = true;
    trials_ = 0;
    step_ = kStep;
    asks_ = std::max(asks_, trying_ ? static_cast<double>(kStep) : most);
    window_ = std::max(window_, std::min(kMostWindow, static_cast<int>(asks_ * (static_cast<double>(latency_ms) / every_ms_ + 2.0))));
    trip_ms_ = now;
    came_ = came_first_ = 0;
    soonest_ms_ = -1;
    top_ = 0;
    flat_ = 0;
    growing_ = true;
}

void AskPace::AskedAgain(long long now) {
    ++again_;
    const double over = static_cast<double>(again_) - known_.lost * static_cast<double>(sent_);
    if (known_.asks <= 0 || worse_ || over < 8.0 || over < static_cast<double>(sent_) * 0.05) {
        return;
    }
    worse_ = true; // (this link is not the one that was known: found anew)
    trying_ = false;
    if (taken_) {
        asks_ = std::min(asks_, static_cast<double>(kFirstAsks));
        std::fill(std::begin(best_), std::end(best_), 0.0);
        growing_ = true;
        top_ = 0;
        flat_ = 0;
        trip_ms_ = now;
        came_ = came_first_ = 0;
        soonest_ms_ = -1;
    }
}

void AskPace::Answered(long long now, long long latency_ms, bool first) {
    last_answer_ms_ = now;
    window_ = std::min(kMostWindow, window_ + 1);
    if (first) {
        slowest_ms_ = std::max(slowest_ms_, std::max(0LL, latency_ms));
        quickest_ms_ = quickest_ms_ < 0 ? std::max(0LL, latency_ms) : std::min(quickest_ms_, std::max(0LL, latency_ms));
    }
    if (first) {
        Apart(now, now - latency_ms);
    }
    if (trying_ && first) {
        Tried(now, latency_ms);
    }
    if (trip_ms_ < 0) { // (the first of all: the round trips are counted from it)
        trip_ms_ = now;
        return;
    }
    ++came_;
    if (first) {
        ++came_first_;
        soonest_ms_ = soonest_ms_ < 0 ? std::max(0LL, latency_ms) : std::min(soonest_ms_, std::max(0LL, latency_ms));
    }
}

void AskPace::Sample() {
    if (slowest_ms_ < 0) {
        return;
    }
    const double sample = static_cast<double>(slowest_ms_);
    slowest_ms_ = -1;
    if (answers_++ == 0) {
        average_ms_ = sample;
        deviation_ms_ = sample / 2.0;
        return;
    }
    deviation_ms_ += (std::fabs(sample - average_ms_) - deviation_ms_) / 4.0;
    average_ms_ += (sample - average_ms_) / 8.0;
}

bool AskPace::MayAsk(long long now) {
    if (!far_) {
        return true;
    }
    if (round_ms_ < 0 || now - round_ms_ >= kRoundMs) {
        short_ = short_ || (round_ms_ >= 0 && asked_ < static_cast<int>(asks_));
        if (round_ms_ >= 0 && now - round_ms_ < 2 * kRoundMs) { // (a frame held longer: not a round's length)
            every_ms_ += (static_cast<double>(now - round_ms_) - every_ms_) / 8.0;
        }
        round_ms_ = now;
        asked_ = 0;
    }
    return asked_ < static_cast<int>(asks_);
}

void AskPace::Follow(long long now) {
    if (!far_ || trip_ms_ < 0) {
        return;
    }
    const long long trip = std::max(kTripMs, static_cast<long long>(average_ms_)), since = now - trip_ms_;
    const double    queue = soonest_ms_ >= 0 ? static_cast<double>(soonest_ms_ - quickest_ms_) : 0.0;
    const bool      queued = queue > static_cast<double>(kQueueMs);
    if (since < trip && !(growing_ && queued && came_first_ >= kSoonAnswers && since >= kSoonMs)) {
        return;
    }
    const double came = static_cast<double>(came_) * every_ms_ / static_cast<double>(since);
    const bool   fewer = short_ || (now - round_ms_ >= kRoundMs && asked_ < static_cast<int>(asks_));
    const bool   none = came_ == 0;
    trip_ms_ = now;
    came_ = came_first_ = 0;
    soonest_ms_ = -1;
    short_ = false;
    const double before = *std::max_element(std::begin(best_), std::end(best_));
    if (none || (fewer && !queued && came <= before)) { // (none answered: the silence rule's; fewer asks than it might: no word for less)
        return;
    }
    best_[trips_++ % 4] = came;
    const double best = *std::max_element(std::begin(best_), std::end(best_));
    if (!growing_ && !queued && came > before * 1.15) { // (the quarter over it all came: there is more room than that)
        growing_ = true;
        flat_ = 0;
        top_ = before;
    }
    if (growing_) {
        flat_ = came > top_ * 1.2 ? 0 : flat_ + 1;
        top_ = std::max(top_, came);
        growing_ = !queued && flat_ < 3;
    }
    if (growing_) {
        asks_ = std::max(asks_, best * kGrow);
    } else if (queued) { // (under what the link carries, by as much as empties the queue in two round trips; a quarter of it at least)
        asks_ = came * std::max(0.25, 1.0 - queue / (2.0 * static_cast<double>(trip)));
        std::fill(std::begin(best_), std::end(best_), came);
    } else {
        asks_ = best * (trips_ % 6 == 0 ? 1.25 : 1.0);
    }
    asks_ = std::clamp(asks_, queue > 64.0 ? 1.0 : static_cast<double>(kLeastAsks), static_cast<double>(kMostWindow)); // (64: far over any jitter)
}

void AskPace::Lost(long long now) {
    if (halved_ms_ >= 0 && now - halved_ms_ < OverdueMs()) {
        return;
    }
    halved_ms_ = now;
    window_ = std::max(kLeastWindow, window_ / 2);
}

bool AskPace::Silent(long long now, long long asked_ms) const {
    const long long since = last_answer_ms_ >= 0 ? last_answer_ms_ : asked_ms;
    return since >= 0 && now - since >= OverdueMs();
}

bool AskPace::ProbeDue(long long now) const {
    return probe_ms_ < 0 || now - probe_ms_ >= OverdueMs();
}

} // namespace coop::session
