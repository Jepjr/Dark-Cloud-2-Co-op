// ask_pace.cpp: an arriver's asks paced by their answers (ask_pace.hpp). Jep, 2026-12-14.
#include "coop/session/ask_pace.hpp"

#include <algorithm>
#include <cmath>

namespace coop::session {

long long AskPace::OverdueMs() const {
    if (answers_ == 0) {
        return kUnmeasuredMs;
    }
    const double deviation = std::max(deviation_ms_, average_ms_ / 8.0);
    return std::clamp(static_cast<long long>(average_ms_ + 4.0 * deviation) + 40, kLeastOverdueMs, kMostOverdueMs);
}

void AskPace::Answered(long long now, long long latency_ms, bool first) {
    last_answer_ms_ = now;
    window_ = std::min(kMostWindow, window_ + 1);
    if (first) {
        slowest_ms_ = std::max(slowest_ms_, std::max(0LL, latency_ms));
        quickest_ms_ = quickest_ms_ < 0 ? std::max(0LL, latency_ms) : std::min(quickest_ms_, std::max(0LL, latency_ms));
    }
    if (watched_ms_ >= 0 && now - latency_ms == watched_ms_) { // (first or again: that round's)
        ++answered_;
        queued_ms_ = std::max(queued_ms_, latency_ms);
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
        watched_ = round_ms_ >= 0 && watched_ms_ == round_ms_ ? asked_ : watched_; // (the round before, all gone)
        round_ms_ = now;
        asked_ = 0;
        if (watched_ms_ < 0) {
            watched_ms_ = now;
            watched_ = answered_ = 0;
            queued_ms_ = -1;
        }
    }
    return asked_ < static_cast<int>(asks_);
}

void AskPace::Follow(long long now) {
    const int went = watched_ms_ >= 0 && watched_ms_ == round_ms_ ? asked_ : watched_;
    if (!far_ || watched_ms_ < 0 || now == watched_ms_ || (answered_ < went && now - watched_ms_ < OverdueMs())) {
        return;
    }
    if (queued_ms_ >= 0) { // (none answered: the silence rule's)
        const double queue = static_cast<double>(std::max(1LL, queued_ms_ - quickest_ms_));
        const double most = went >= static_cast<int>(asks_) ? 4.0 : 1.0; // (fewer asks than it might: no word for more)
        const double least = queue > 4.0 * kQueueMs ? 1.0 : kLeastAsks;
        asks_ = std::clamp(asks_ * std::min(most, kQueueMs / queue), least, static_cast<double>(kMostWindow));
    }
    watched_ms_ = -1;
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
