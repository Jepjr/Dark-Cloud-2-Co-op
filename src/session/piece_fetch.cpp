// piece_fetch.cpp: an arriver's fetch of an offer's bytes (piece_fetch.hpp). Jep, 2026-12-30.
#include "coop/session/piece_fetch.hpp"

#include <algorithm>

#include "coop/session/offer.hpp"

namespace coop::session {

PieceFetch::PieceFetch(transport::Endpoint &endpoint, PlayerNo own, PlayerNo server, std::uint32_t number, OfferWhat what, std::size_t bytes, bool far, const AskPace &pace,
                       const PieceFetch *behind)
    : endpoint_(endpoint), own_(own), server_(server), number_(number), what_(what), far_(far), line_(behind != nullptr ? behind->line_ : std::make_shared<Line>()), bytes_(bytes, 0),
      asked_ms_((bytes + kOfferPieceBytes - 1) / kOfferPieceBytes, -1), again_(asked_ms_.size(), false), unasked_(asked_ms_.size()), left_(asked_ms_.size()) {
    const std::lock_guard<std::mutex> hold(line_->lock);
    line_->unasked += unasked_;
    if (behind == nullptr) {
        line_->pace = pace;
    }
    if (far_) {
        line_->pace.Far();
    }
}

PieceFetch::~PieceFetch() { // (let go half asked: the other on its line waits for none of these)
    const std::lock_guard<std::mutex> hold(line_->lock);
    line_->unasked -= unasked_;
}

bool PieceFetch::AllAsked() const {
    const std::lock_guard<std::mutex> hold(line_->lock);
    return unasked_ == 0;
}

void PieceFetch::Send(std::size_t piece, long long now) {
    first_ms_ = first_ms_ < 0 ? now : first_ms_;
    again_[piece] = again_[piece] || asked_ms_[piece] >= 0;
    if (asked_ms_[piece] == -1) {
        --unasked_;
        --line_->unasked;
    }
    asked_ms_[piece] = now;
    line_->pace.Asked();
    ++out_;
    ++counts_.asks;
    SendOfferAsk(endpoint_, own_, wire::PlayerSet::Of(server_), OfferAsk{number_, what_, static_cast<std::int64_t>(piece * kOfferPieceBytes)});
}

// The pieces under the pace's window, each again once its answer is overdue; into silence one again an overdue time (AskPace: DC1's piece sender).
void PieceFetch::Ask(long long now) {
    const std::lock_guard<std::mutex> hold(line_->lock);
    line_->pace.Follow(now);
    line_->pace.Sample(); // (the answers since the last round: one sample)
    const bool      last = left_.load() <= static_cast<std::size_t>(AskPace::kLastAsks) && line_->unasked == 0;
    const long long overdue = line_->pace.AgainMs(last);
    const bool      silent = !last && line_->pace.Silent(now, first_ms_);
    bool            lost = false;
    out_ = 0;
    for (long long asked : asked_ms_) {
        out_ += asked >= 0 && now - asked < overdue ? 1 : 0;
        lost = lost || (asked >= 0 && now - asked >= overdue);
    }
    for (std::size_t i = 0; i < asked_ms_.size() && !Whole() && out_ < line_->pace.Window(); ++i) {
        const long long asked = asked_ms_[i];
        if (asked == kHave || (asked >= 0 && now - asked < overdue) || !line_->pace.MayAsk(now) || (asked >= 0 && silent && !line_->pace.ProbeDue(now))) {
            continue;
        }
        if (asked >= 0) {
            ++counts_.again;
            if (silent) {
                line_->pace.Probed(now);
            } else if (!last) { // (the last few's say nothing of the link)
                line_->pace.AskedAgain(now);
            }
        }
        Send(i, now);
    }
    if (lost && !silent && !last) {
        line_->pace.Lost(now); // (asks overdue while answers come: a lost datagram, the link full)
    }
}

bool PieceFetch::Heard(const transport::Received &received) {
    const wire::Header &h = received.datagram.header();
    if (h.kind != wire::Kind::kOfferPiece || h.from != server_) {
        return false;
    }
    wire::Reader                    reader = received.datagram.payload("offer piece");
    const std::optional<OfferPiece> piece = ReadOfferPiece(reader);
    if (!piece || piece->what != what_ || piece->number != number_) {
        return false; // (its head, the log's frames, a word that the offer is gone: the game thread's)
    }
    const std::lock_guard<std::mutex> hold(line_->lock);
    const long long now = endpoint_.Now();
    const auto      i = static_cast<std::size_t>(piece->at) / kOfferPieceBytes;
    heard_ms_.store(now);
    ++counts_.pieces;
    if (i >= asked_ms_.size() || asked_ms_[i] < 0 || piece->bytes.size() != std::min(kOfferPieceBytes, bytes_.size() - i * kOfferPieceBytes)) {
        return true; // (here already, never asked for, or cut short: not kept)
    }
    std::copy(piece->bytes.begin(), piece->bytes.end(), bytes_.begin() + static_cast<std::ptrdiff_t>(i * kOfferPieceBytes));
    line_->pace.Answered(now, now - asked_ms_[i], !again_[i]);
    asked_ms_[i] = kHave;
    out_ = std::max(0, out_ - 1);
    if (left_.load() == 1) {
        counts_.whole_ms = now;
    }
    --left_;
    // The next ones with it, never asked before. (Over a far link a round's go at once, the game thread's: AskPace::MayAsk.)
    while (!far_ && next_ < asked_ms_.size() && out_ < line_->pace.Window()) {
        if (asked_ms_[next_] == -1) {
            Send(next_, now);
        }
        ++next_;
    }
    return true;
}

PieceFetch::Counts PieceFetch::counts() const {
    const std::lock_guard<std::mutex> hold(line_->lock);
    return counts_;
}

void PieceFetch::OnLine(const std::function<void(AskPace &)> &asks) const {
    const std::lock_guard<std::mutex> hold(line_->lock);
    asks(line_->pace);
}

AskPace PieceFetch::pace() const {
    const std::lock_guard<std::mutex> hold(line_->lock);
    return line_->pace;
}

} // namespace coop::session
