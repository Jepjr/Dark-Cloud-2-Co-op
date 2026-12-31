// offer_words.ipp: an offer's ask and its pieces on the wire (part of offer.cpp, included in place: no unit of its own). Jep, 2026-12-17.
// ---- the messages ----

void WriteOfferAsk(wire::Writer &w, const OfferAsk &ask) {
    w.put(ask.number);
    w.put(static_cast<std::uint8_t>(ask.what));
    w.put(ask.at);
    if (ask.number == 0) {
        w.put(ask.place);
        w.put(ask.refused);
        w.put(ask.arrival);
        w.put(static_cast<std::uint8_t>(ask.stood ? 1 : 0));
        if (ask.stood) {
            PutStood(w, *ask.stood);
        }
        w.put(ask.loaded);
        w.put(static_cast<std::uint8_t>(ask.why.size()));
        w.bytes(ask.why.data(), ask.why.size());
        w.put(static_cast<std::uint8_t>(ask.over ? 1 : 0));
        WriteStanding(w, ask.standing);
        w.put(static_cast<std::uint8_t>(ask.ahead ? 1 : 0));
        w.put(ask.base);
    }
    if (ask.what == OfferWhat::kNeed) {
        w.put(ask.need_bytes);
        w.put(static_cast<std::uint16_t>(ask.need.size()));
        w.bytes(ask.need.data(), ask.need.size());
    }
}

std::optional<OfferAsk> ReadOfferAsk(wire::Reader &r) {
    OfferAsk ask;
    ask.number = r.take<std::uint32_t>("ask number");
    ask.what = static_cast<OfferWhat>(r.index(r.take<std::uint8_t>("ask what"), static_cast<std::size_t>(OfferWhat::kGone), "ask what"));
    ask.at = r.within(r.take<std::int64_t>("ask at"), 0, kMaxTick, "ask at");
    r.fits(ask.number != 0 || ask.what == OfferWhat::kHead, "ask what", static_cast<long long>(ask.what)); // (number 0: an offer, please)
    if (ask.number == 0) {
        ask.place = r.take<std::uint64_t>("ask place");
        ask.refused = r.take<std::uint32_t>("ask refused");
        ask.arrival = r.take<std::uint32_t>("ask arrival");
        if (r.within(r.take<std::uint8_t>("ask stood"), 0, 1, "ask stood") != 0) {
            ask.stood = TakeStood(r);
        }
        ask.loaded = r.take<std::uint32_t>("ask loaded");
        const std::size_t size = r.within(r.take<std::uint8_t>("ask why"), 0, static_cast<std::int64_t>(kAskWhyMost), "ask why");
        if (const unsigned char *from = r.bytes(size, "ask why"); from != nullptr) {
            std::transform(from, from + size, std::back_inserter(ask.why), [](unsigned char c) { return c >= 0x20 && c < 0x7F ? static_cast<char>(c) : '?'; }); // (a line of the giver's log)
        }
        ask.over = r.within(r.take<std::uint8_t>("ask over"), 0, 1, "ask over") != 0;
        ask.standing = ReadStanding(r);
        ask.ahead = r.within(r.take<std::uint8_t>("ask ahead"), 0, 1, "ask ahead") != 0;
        ask.base = r.take<std::uint32_t>("ask base");
        r.fits(!ask.ahead || (ask.base == 0 && !ask.over), "ask ahead", 1);
        r.fits(!ask.over || ask.refused != 0, "ask over", 1); // (over with no offer)
    }
    if (ask.what == OfferWhat::kNeed) { // (every piece but the last is full)
        ask.need_bytes = static_cast<std::uint32_t>(r.within(r.take<std::uint32_t>("ask need in all"), 1, static_cast<std::int64_t>(kMostNeedBytes), "ask need in all"));
        r.fits(ask.at % static_cast<std::int64_t>(kNeedPieceBytes) == 0 && ask.at < static_cast<std::int64_t>(ask.need_bytes), "ask at", ask.at);
        const std::size_t n = r.within(r.take<std::uint16_t>("ask need"), 1, static_cast<std::int64_t>(kNeedPieceBytes), "ask need");
        r.fits(r.ok() && n == std::min<std::size_t>(kNeedPieceBytes, ask.need_bytes - static_cast<std::size_t>(ask.at)), "ask need", static_cast<long long>(n));
        if (const unsigned char *from = r.bytes(n, "ask need"); from != nullptr) {
            ask.need.assign(from, from + n);
        }
    }
    if (!r.done("offer ask")) {
        return std::nullopt;
    }
    return ask;
}

void SayRefusal(Ctl &ctl, PlayerNo giver, std::uint32_t number) {
    unsigned char bytes[sizeof number];
    wire::Writer  w(bytes);
    w.put(number);
    ctl.Say(wire::PlayerSet::Of(giver), wire::Kind::kOfferOver, w);
}

std::optional<std::uint32_t> ReadRefusal(wire::Reader &r) {
    const std::uint32_t number = r.take<std::uint32_t>("offer over: number");
    return r.done("offer over") ? std::optional(number) : std::nullopt;
}

void SayAskOver(Ctl &ctl, const Arrival &arrival) {
    const bool had = arrival.head() && arrival.Server();
    for (PlayerNo player : AllPlayers()) {
        if ((had ? player == *arrival.Server() : arrival.asked().Has(player))) {
            SayRefusal(ctl, player, had ? arrival.head()->number : 0);
        }
    }
}

bool Offers::Refused(PlayerNo arriver, std::uint32_t number) {
    std::lock_guard<std::mutex> hold(lock_);
    std::optional<Made>        &made = made_[arriver.row()];
    if (number == 0 ? !made && !waiting_[arriver.row()] : !made || made->head.number != number) {
        return false;
    }
    const bool had = made.has_value();
    made.reset();
    waiting_[arriver.row()] = false;
    TrimLocked();
    return had;
}

void Offers::OutAgain(PlayerNo arriver) {
    std::lock_guard<std::mutex> hold(lock_);
    if (std::optional<Made> &made = made_[arriver.row()]) {
        made.reset();
        waiting_[arriver.row()] = false;
        let_go_[arriver.row()] = LetGo::kOver;
        TrimLocked();
    }
}

bool WriteOfferPiece(wire::Writer &w, const OfferPiece &piece) {
    w.put(piece.number);
    w.put(static_cast<std::uint8_t>(piece.what));
    w.put(piece.at);
    switch (piece.what) {
        case OfferWhat::kHead: WriteHead(w, piece.head); break;
        case OfferWhat::kAnchor:
        case OfferWhat::kPages:
            if (piece.bytes.empty() || piece.bytes.size() > kOfferPieceBytes) {
                return false;
            }
            w.put(static_cast<std::uint16_t>(piece.bytes.size()));
            w.bytes(piece.bytes.data(), piece.bytes.size());
            break;
        case OfferWhat::kFrames:
            if (piece.frames.size() > static_cast<std::size_t>(kLogFramesMost)) {
                return false;
            }
            w.put(piece.logged_through);
            w.put(static_cast<std::uint8_t>(piece.frames.size()));
            for (const LoggedFrame &frame : piece.frames) {
                for (const std::vector<Command> &commands : frame.commands) {
                    if (commands.size() > static_cast<std::size_t>(kLogCommandsMost)) {
                        return false;
                    }
                }
                WriteLogged(w, frame);
            }
            break;
        case OfferWhat::kGivenUp:
            if (piece.leaving.empty()) {
                return false;
            }
            w.put(piece.leaving.bits());
            break;
        case OfferWhat::kNeed: return false; // (an ask alone)
        case OfferWhat::kGone:
        case OfferWhat::kCount: break;
    }
    return w.ok();
}

std::optional<OfferPiece> ReadOfferPiece(wire::Reader &r) {
    OfferPiece piece;
    piece.number = r.take<std::uint32_t>("piece number");
    r.fits(piece.number != 0, "piece number", 0);
    piece.what = static_cast<OfferWhat>(r.index(r.take<std::uint8_t>("piece what"), static_cast<std::size_t>(OfferWhat::kCount), "piece what"));
    piece.at = r.within(r.take<std::int64_t>("piece at"), 0, kMaxTick, "piece at");
    switch (piece.what) {
        case OfferWhat::kHead: piece.head = ReadHead(r, piece.number); break;
        case OfferWhat::kAnchor:
        case OfferWhat::kPages: {
            r.fits(piece.at % static_cast<std::int64_t>(kOfferPieceBytes) == 0 && piece.at < kMaxAnchorBytes, "piece at", piece.at);
            const std::size_t n = r.within(r.take<std::uint16_t>("piece bytes"), 1, static_cast<std::int64_t>(kOfferPieceBytes), "piece bytes");
            if (const unsigned char *from = r.bytes(n, "piece bytes"); from != nullptr) {
                piece.bytes.assign(from, from + n);
            }
            break;
        }
        case OfferWhat::kFrames: {
            piece.logged_through = r.within(r.take<Tick>("piece logged through"), -1, kMaxTick, "piece logged through");
            const int count = r.within(r.take<std::uint8_t>("piece frames"), 0, kLogFramesMost, "piece frames");
            for (int i = 0; i < count && r.ok(); ++i) {
                piece.frames.push_back(ReadLogged(r));
                // (consecutive from the frame asked, within what the log said it holds)
                r.fits(piece.frames.back().frame == piece.at + i && piece.frames.back().frame <= piece.logged_through, "piece frame",
                       piece.frames.back().frame);
            }
            break;
        }
        case OfferWhat::kGivenUp: {
            const auto                           bits = r.take<wire::PlayerSet::Bits>("piece leaving");
            const std::optional<wire::PlayerSet> leaving = wire::PlayerSet::FromBits(bits);
            r.fits(leaving && !leaving->empty(), "piece leaving", bits);
            piece.leaving = leaving.value_or(wire::PlayerSet());
            break;
        }
        case OfferWhat::kNeed: r.fits(false, "piece what", static_cast<long long>(piece.what)); break; // (an ask alone)
        case OfferWhat::kGone:
        case OfferWhat::kCount: break;
    }
    if (!r.done("offer piece")) {
        return std::nullopt;
    }
    return piece;
}

LoggedFrame LogOf(const Due &due) {
    LoggedFrame frame;
    frame.frame = due.frame;
    for (PlayerNo player : AllPlayers()) {
        if (due.players[player.row()].counted) {
            frame.counted = frame.counted.With(wire::PlayerSet::Of(player));
            frame.inputs[player.row()] = due.players[player.row()].input;
        }
    }
    for (const Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<Outcome>{}) {
        if (frame.counted.Has(outcome.sender)) { // (only a counted member's commands are heard: lockstep Take)
            frame.commands[outcome.sender.row()].push_back(outcome.command);
        }
    }
    return frame;
}
