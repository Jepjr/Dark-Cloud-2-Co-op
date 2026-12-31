// offer_pages.ipp: an offer's state sent as the pages its arriver lacks (part of offer.cpp, included in place: no unit of its own).
// Jep, 2026-12-18; DC1's coop-pagediff (netplay_catchup.cpp PageStep, netplay_stateset.cpp, netplay_wire.cpp kPageNeedMagic).

// ---- the leader's copy ----

// A piece of the need, kept (lock_ held): false when it is none of this offer's. The need's size is the first piece's word.
bool Offers::NeedLocked(Made &made, const OfferAsk &ask) {
    if (!made.head.by_pages) {
        return false;
    }
    if (made.need_had.empty()) {
        made.need.assign(ask.need_bytes, 0);
        made.need_had.assign((ask.need_bytes + kNeedPieceBytes - 1) / kNeedPieceBytes, false);
    }
    if (ask.need_bytes != made.need.size()) {
        return false;
    }
    if (!made.need_given) {
        std::copy(ask.need.begin(), ask.need.end(), made.need.begin() + static_cast<std::ptrdiff_t>(ask.at));
        made.need_had[static_cast<std::size_t>(ask.at) / kNeedPieceBytes] = true;
    }
    return true;
}

std::optional<std::vector<unsigned char>> Offers::Need(PlayerNo arriver, std::uint32_t number) {
    std::lock_guard<std::mutex> hold(lock_);
    std::optional<Made>        &made = MadeLocked(arriver, number);
    if (!made || made->head.number != number || made->need_given || made->need_had.empty() ||
        std::find(made->need_had.begin(), made->need_had.end(), false) != made->need_had.end()) {
        return std::nullopt;
    }
    made->need_given = true;
    return made->need;
}

void Offers::PagesBytes(PlayerNo arriver, std::uint32_t number, std::vector<unsigned char> bytes) {
    std::lock_guard<std::mutex> hold(lock_);
    std::optional<Made>        &made = MadeLocked(arriver, number);
    if (!made || made->head.number != number || !made->head.by_pages || !made->anchor || bytes.empty() || bytes.size() > kMaxAnchorBytes) {
        return;
    }
    made->pages = std::move(bytes);
    made->head.pages_bytes = static_cast<std::uint32_t>(made->pages.size());
    SendHeadLocked(arriver, *made);
}

// ---- the state given ahead (coop-door-ahead) ----

std::vector<PlayerNo> Offers::WaitingAhead() const {
    std::lock_guard<std::mutex> hold(lock_);
    std::vector<PlayerNo>       waiting;
    for (PlayerNo player : AllPlayers()) {
        if (waiting_ahead_[player.row()]) {
            waiting.push_back(player);
        }
    }
    return waiting;
}

std::uint64_t Offers::AheadPlace(PlayerNo arriver) const {
    std::lock_guard<std::mutex> hold(lock_);
    return ahead_place_[arriver.row()];
}

// Its frame numbers say nothing (0, and 1 as its commanded one): nobody comes in by it, and its log is never asked.
std::uint32_t Offers::MakeAhead(PlayerNo arriver) {
    std::lock_guard<std::mutex> hold(lock_);
    OfferHead                   head;
    head.number = ++numbers_;
    head.arriver = arriver;
    head.pads_from = 1;
    head.state = head.by_pages = head.far = head.ahead = true;
    ahead_[arriver.row()] = Made{head, nullptr, std::make_shared<Anchored>()};
    waiting_ahead_[arriver.row()] = false;
    SendHeadLocked(arriver, *ahead_[arriver.row()]);
    return head.number;
}

std::uint32_t Offers::AheadBase(PlayerNo arriver) const {
    std::lock_guard<std::mutex> hold(lock_);
    return base_[arriver.row()];
}

void Offers::AheadOver(PlayerNo arriver) {
    std::lock_guard<std::mutex> hold(lock_);
    ahead_[arriver.row()].reset();
    waiting_ahead_[arriver.row()] = false;
}

// ---- the arriver's copy ----

bool Arrival::ListWhole() const {
    return head_.has_value() && head_->by_pages && head_->anchor_bytes > 0 && anchor_ && anchor_->Whole();
}

void Arrival::Need(std::vector<unsigned char> need) {
    need_ = std::move(need);
    need_said_ms_ = -1;
}

// The need, whole, again until the head says its pages (its answer is the head: Offers::Answer).
void Arrival::SayNeed(long long now) {
    if (need_.empty() || pages_ || (need_said_ms_ >= 0 && now - need_said_ms_ < kAskAgainMs * 4)) {
        return;
    }
    need_said_ms_ = now;
    for (std::size_t at = 0; at < need_.size(); at += kNeedPieceBytes) {
        OfferAsk ask{head_->number, OfferWhat::kNeed, static_cast<std::int64_t>(at)};
        ask.need_bytes = static_cast<std::uint32_t>(need_.size());
        ask.need.assign(need_.begin() + static_cast<std::ptrdiff_t>(at),
                        need_.begin() + static_cast<std::ptrdiff_t>(std::min(need_.size(), at + kNeedPieceBytes)));
        SendAsk(ask);
    }
}

// The bytes to ask for from here: the anchor's (a list's), or the pages'.
void Arrival::Pieces(OfferWhat what, std::size_t bytes, const PieceFetch *behind) {
    AskPace pace = PaceNow();
    if (known_ != nullptr && head_->far && !std::exchange(known_taken_, true)) {
        pace.Knowing((*known_)[server_->row()]);
    }
    const auto fetch = std::make_shared<PieceFetch>(endpoint_, own_, *server_, head_->number, what, bytes, head_->far, pace, behind);
    (what == OfferWhat::kPages ? pages_ : anchor_) = fetch;
    frames_paced_ = false;
    endpoint_.SetTaker(this, [fetch](const transport::Received &received) { return fetch->Heard(received); });
}

// The state given ahead is whole here, or let go: this offer's own bytes from here, at the pace that one's came by.
void Arrival::GoOn(const AskPace &pace) {
    if (!std::exchange(bytes_wait_, false)) {
        return;
    }
    pace_ = pace;
    if (head_ && head_->anchor_bytes > 0 && !anchor_) {
        Pieces(OfferWhat::kAnchor, head_->anchor_bytes);
    }
}

// Every byte of the state given ahead is asked for: this offer's go on behind them, on the same line. Till then nothing was asked for them, though the giver
// had them ready 0.6 to 2 s before: a round trip of an empty line, and a pace that begins anew.
void Arrival::GoOnBehind(const Arrival &ahead) {
    if (!bytes_wait_ || !head_ || head_->anchor_bytes == 0 || anchor_ || !ahead.pages_ || ahead.server_ != server_ || !ahead.pages_->AllAsked()) {
        return;
    }
    bytes_wait_ = false;
    known_taken_ = true; // (that one's pace knows it)
    Pieces(OfferWhat::kAnchor, head_->anchor_bytes, ahead.pages_.get());
    coop::LogLine("session: arrival: offer %u: its bytes asked for behind those of the state given ahead\n", head_->number);
}

void Arrival::Fetched() {
    if (Fetching()) {
        endpoint_.SetTaker(this, nullptr);
    }
    counts_ = counts();
    pace_ = PaceNow();
    if (known_ != nullptr && Fetching() && server_ && head_ && head_->far) { // (a state given ahead too: it is the longest fetch there is)
        (*known_)[server_->row()] = pace_.Known(endpoint_.Now());
    }
    anchor_.reset();
    pages_.reset();
}

Arrival::~Arrival() {
    Fetched();
}

void Arrival::PagesSaid(const OfferHead &head) {
    head_->pages_bytes = head.pages_bytes;
    Pieces(OfferWhat::kPages, head.pages_bytes);
    coop::LogLine("session: arrival: offer %u: its pages, %u bytes\n", head.number, head.pages_bytes);
}
