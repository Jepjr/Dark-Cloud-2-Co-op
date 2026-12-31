// offer_frames.ipp: an arriver's asks for the friends' frames since its offer (part of offer.cpp, included in place: no unit of its own). Jep, 2026-12-31.

// Over a far link the frames since a state go behind its bytes, once all those are asked for (DC1 netplay_catchup.cpp:1402, ServePadsDue: once the last
// have all gone out). The state is put only with the first of them here: asked for after it, that was a round trip more of the black.
bool Arrival::FramesBehind() const {
    return head_->far && head_->state && !ahead_ && !frames_done_ && (!head_->by_pages || pages_) && Fetching()->AllAsked();
}

void Arrival::AskFrames(AskPace &pace, long long now) {
    pace.Follow(now);
    pace.Sample(); // (the answers since the last round: one sample)
    const int       per = FramesPerAsk();
    const bool      last = (known_through_ + 1 - next_out_) / per < AskPace::kLastAsks; // (the last few: AskPace)
    const long long overdue = pace.AgainMs(last);
    const bool      silent = !last && pace.Silent(now, first_frames_ms_);
    const auto      again = [&](bool asked_before) { // an ask again goes now (counted), or waits for the next probe
        if (!asked_before) {
            return true;
        }
        if (silent && !pace.ProbeDue(now)) {
            return false;
        }
        if (silent) {
            pace.Probed(now);
        }
        ++counts_.again;
        return true;
    };
    int  out = 0; // asks out (asked within the overdue time, not answered)
    bool lost = false;
    for (auto it = frames_asked_.begin(); it != frames_asked_.end();) {
        if (it->first < next_out_) { // (handed out already)
            frames_again_.erase(it->first);
            frames_over_.insert(it->first);
            it = frames_asked_.erase(it);
        } else {
            out += now - it->second < overdue ? 1 : 0;
            lost = lost || now - it->second >= overdue;
            ++it;
        }
    }
    frames_over_.erase(frames_over_.begin(), frames_over_.upper_bound(next_out_ - kLogFramesMost)); // (nothing more in their answers)
    for (Tick start = next_out_; start <= known_through_ + 1 && start < next_out_ + kKept && out < pace.Window(); start += per) {
        if (frames_.count(start) != 0) {
            continue;
        }
        const auto asked = frames_asked_.find(start);
        if ((asked != frames_asked_.end() && now - asked->second < overdue) || !pace.MayAsk(now) || !again(asked != frames_asked_.end())) {
            continue;
        }
        pace.Asked();
        if (asked != frames_asked_.end()) {
            frames_again_.insert(start);
        }
        first_frames_ms_ = first_frames_ms_ < 0 ? now : first_frames_ms_;
        SendAsk(OfferAsk{head_->number, OfferWhat::kFrames, start});
        frames_asked_[start] = now;
        ++out;
    }
    if (lost && !silent && !last) {
        pace.Lost(now); // (asks overdue while answers come: a lost datagram, the link full)
    }
}
