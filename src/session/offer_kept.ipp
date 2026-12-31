// offer_kept.ipp: a newcomer's town, and the state kept where a scene began for who comes while it runs (part of offer.cpp, included in place: no unit of its own).
// Jep, 2026-12-29.

OfferHead Offers::MakeTown(PlayerNo arriver, Tick from, const Group &group, std::vector<unsigned char> bytes, bool far, bool early) {
    std::lock_guard<std::mutex> hold(lock_);
    auto                        anchored = std::make_shared<Anchored>();
    anchored->bytes = std::move(bytes);
    anchored->from = from;
    anchored->group = group;
    OfferHead head;
    head.number = ++numbers_;
    head.arriver = arriver;
    head.pads_from = from + 1; // (a word of the head's alone: its own group's frames are its own, StartInTown)
    head.in_now = group.in;
    head.town = true;
    head.early = early;
    head.far = far;
    Bind(head, *anchored);
    made_[arriver.row()] = Made{head, std::move(anchored)};
    waiting_[arriver.row()] = false;
    ++counts_.made;
    SendHeadLocked(arriver, *made_[arriver.row()]);
    return head;
}

void Offers::KeepState(Tick from, const Group &group, const FrameInput (&before)[kMaxPlayers]) {
    std::lock_guard<std::mutex> hold(lock_);
    kept_ = std::make_shared<Anchored>();
    kept_->from = from;
    kept_->group = group;
    std::copy(std::begin(before), std::end(before), std::begin(kept_->before));
    TrimLocked();
}

void Offers::KeptBytes(Tick from, std::vector<unsigned char> bytes) {
    std::lock_guard<std::mutex> hold(lock_);
    if (kept_ && kept_->from == from && kept_->bytes.empty() && bytes.size() <= kMaxAnchorBytes) {
        kept_->bytes = std::move(bytes);
    }
}

std::optional<Tick> Offers::KeptFrom() const {
    std::lock_guard<std::mutex> hold(lock_);
    return kept_ && !kept_->bytes.empty() ? std::optional<Tick>(kept_->from) : std::nullopt;
}

std::optional<OfferHead> Offers::MakeKept(PlayerNo arriver, Tick pads_from, wire::PlayerSet in_now, bool far) {
    std::lock_guard<std::mutex> hold(lock_);
    if (!kept_ || kept_->bytes.empty()) {
        return std::nullopt;
    }
    OfferHead head;
    head.number = ++numbers_;
    head.arriver = arriver;
    head.pads_from = pads_from;
    head.in_now = in_now;
    head.state = true;
    head.far = far;
    Bind(head, *kept_);
    made_[arriver.row()] = Made{head, kept_};
    waiting_[arriver.row()] = false;
    ++counts_.made;
    SendHeadLocked(arriver, *made_[arriver.row()]);
    return head;
}

void Offers::DropKept() {
    std::lock_guard<std::mutex> hold(lock_);
    kept_.reset();
    TrimLocked();
}
