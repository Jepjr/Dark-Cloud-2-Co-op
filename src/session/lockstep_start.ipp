// lockstep_start.ipp: the start with every player in at frame 0: the copies meet before it and take one first delay (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void WriteStartWord(wire::Writer &w, const StartWord &word) {
    w.put(static_cast<std::uint8_t>(word.own.bits()));
    w.put(static_cast<std::uint8_t>((word.meeting ? 1 : 0) | (word.decided ? 2 : 0)));
    w.put(word.delay);
    w.put(word.stamp);
    for (std::uint32_t echo : word.echo) {
        w.put(echo);
    }
    for (std::uint16_t hold : word.echo_hold) {
        w.put(hold);
    }
}

std::optional<StartWord> ReadStartWord(wire::Reader &r) {
    StartWord                            word;
    const std::uint8_t                   own = r.take<std::uint8_t>("own");
    const std::optional<wire::PlayerSet> players = wire::PlayerSet::FromBits(own);
    r.fits(players.has_value() && !players->empty(), "own", own);
    word.own = players.value_or(wire::PlayerSet());
    const int flags = r.within(r.take<std::uint8_t>("flags"), 0, 3, "flags");
    word.meeting = (flags & 1) != 0;
    word.decided = (flags & 2) != 0;
    word.delay = r.within(r.take<std::uint8_t>("delay"), 0, kMaxDelay, "delay");
    word.stamp = r.take<std::uint32_t>("stamp");
    for (std::uint32_t &echo : word.echo) {
        echo = r.take<std::uint32_t>("echo");
    }
    for (std::uint16_t &hold : word.echo_hold) {
        hold = r.take<std::uint16_t>("echo hold"); // (any: kNoEcho is none)
    }
    if (!r.done("start word")) {
        return std::nullopt;
    }
    return word;
}

// This copy's start word to `to`: its clock, and of each copy it heard one of the newest clock it read and how long it held it.
void Lockstep::SendStart(wire::PlayerSet to) {
    StartWord word;
    word.own = settings_.own;
    word.meeting = start_.on;
    word.decided = start_.decided && LeadsHere();
    word.delay = static_cast<std::uint8_t>(word.decided ? start_.delay : 0);
    const long long now = NowMs();
    word.stamp = static_cast<std::uint32_t>(now);
    for (PlayerNo player : AllPlayers()) {
        const StartMeet::Each &each = start_.each[player.row()];
        if (each.stamp_at_ms >= 0 && now - each.stamp_at_ms < kNoEcho) {
            word.echo[player.row()] = each.stamp;
            word.echo_hold[player.row()] = static_cast<std::uint16_t>(std::max(0LL, now - each.stamp_at_ms));
        }
    }
    unsigned char buffer[64 + 8 * kMaxPlayers];
    wire::Writer  w(buffer);
    WriteStartWord(w, word);
    SendTo(wire::Kind::kStart, to, w);
}

// Another copy's start word: heard, a trip there and back by its echo of this copy's clock (the reader threads' times at both
// ends: no game thread's hold is in it), and its leader's delay once that copy says it. This copy's start over, a copy still in
// its own is answered (the leader's word lost on the way: it says the delay again).
void Lockstep::OnStart(const wire::Datagram &datagram, long long at_ms) {
    wire::Reader                   reader = datagram.payload("start word");
    const std::optional<StartWord> word = ReadStartWord(reader);
    const PlayerNo                 from = *datagram.header().from;
    const std::optional<PlayerNo>  mine = OwnFirst();
    if (!word || !word->own.Has(from) || !word->own.Only(settings_.own).empty() || !mine) {
        ++counts_.refused;
        return;
    }
    ctl_.Plays(word->own);
    const long long at = at_ms >= 0 ? at_ms : NowMs();
    for (PlayerNo player : AllPlayers()) {
        if (word->own.Has(player)) {
            start_.each[player.row()].by = from.row();
        }
    }
    StartMeet::Each &each = start_.each[from.row()];
    each.stamp = word->stamp;
    each.stamp_at_ms = at;
    if (const std::uint16_t hold = word->echo_hold[mine->row()]; hold != kNoEcho) {
        const long long trip = static_cast<std::int32_t>(static_cast<std::uint32_t>(at) - word->echo[mine->row()]) - static_cast<long long>(hold);
        if (trip >= 0 && trip < kStartTripMostMs) {
            each.trips[each.taken++ % kStartTripsKept] = static_cast<double>(trip);
        }
    }
    if (start_.on && !start_.decided && word->decided && !LeadsHere() && members_.Now().leader == from) {
        start_.decided = true;
        start_.delay = word->delay;
    }
    if (start_.met && word->meeting) {
        SendStart(word->own);
    }
}

// The least of a copy's last few trips (DC1 HelloTripTake: a held read only adds to one), or none yet.
double Lockstep::StartTrip(PlayerNo copy) const {
    const StartMeet::Each &each = start_.each[copy.row()];
    double                 least = -1.0;
    for (int i = 0; i < std::min(each.taken, kStartTripsKept); ++i) {
        least = least < 0.0 ? each.trips[i] : std::min(least, each.trips[i]);
    }
    return least;
}

// A copy the start no longer waits for: its Leave said, or heard and then silent past the gone rule's time (its frames judged as
// any from frame 0). One never heard is waited for with no end, as a frame of its is (the silence rule: it has not arrived).
bool Lockstep::StartGone(PlayerNo player, long long now) const {
    const std::optional<long long> quiet = Quiet(player, now);
    return departed_[player.row()].leave >= 0 || (quiet && *quiet >= settings_.unheard_gone_ms);
}

// The players elsewhere whose copy's start word this copy still waits for (`trips`: or kStartTripsLeast trips of it).
wire::PlayerSet Lockstep::StartAwaits(bool trips, long long now) const {
    wire::PlayerSet waits;
    for (PlayerNo player : AllPlayers()) {
        const StartMeet::Each &each = start_.each[player.row()];
        if (Elsewhere().Has(player) && !StartGone(player, now) && (each.by < 0 || (trips && start_.each[each.by].taken < kStartTripsLeast))) {
            waits = waits.With(wire::PlayerSet::Of(player));
        }
    }
    return waits;
}

void Lockstep::StartTogether() {
    if (!OwnFirst() || Elsewhere().empty() || next_ != 0 || start_.met || SwitchOn(TestSwitch::kStartUnmet)) {
        return;
    }
    const long long from = NowMs();
    const bool      leads = LeadsHere();
    const PlayerNo  leader = *members_.Now().leader;
    long long       sent_at = from - kResendMs;
    long long       say_at = 1000;
    long long       hold_ms = 0, hold_until = -1; // (the leader's: its frame 0 held once its word is out)
    double          path = -1.0;
    start_.on = true;
    while (true) {
        Pump();
        const long long now = NowMs();
        if (leads && !start_.decided && StartAwaits(true, now).empty()) {
            std::array<double, kMaxPlayers> trips = EachPlayer(-1.0);
            for (PlayerNo player : AllPlayers()) {
                trips[player.row()] = StartTrip(player); // (by copy: a copy's words are its first player's)
            }
            path = StartPath(trips, SwitchOn(TestSwitch::kStarStartOneLeg));
            const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
            const bool   unknown = SwitchOn(TestSwitch::kStartTripUnknown);
            start_.decided = true;
            start_.delay = unknown ? settings_.delay : StartDelay(path, frame_ms, settings_.delay, kMaxDelay);
            hold_ms = unknown ? 0 : std::lround(std::max(0.0, *std::max_element(trips.begin(), trips.end())) / 2.0);
            hold_until = now + hold_ms;
            sent_at = now - kResendMs;
        }
        if (!leads && (start_.decided || StartGone(leader, now))) {
            break; // (its leader's delay heard: its frame 0 at once, the leader holding its own half the trip; or that copy gone)
        }
        if (now - sent_at >= kResendMs) {
            SendStart(Elsewhere());
            sent_at = now;
        }
        if (start_.decided && now >= hold_until) {
            break;
        }
        if (now - from >= say_at && say_at <= 32000) {
            coop::LogLine("session: lockstep: the start waits %lld ms for players %02x\n", now - from,
                          static_cast<unsigned>(StartAwaits(leads, now).bits()));
            say_at *= 2;
        }
        endpoint_.clock().SleepMs(1);
    }
    start_.on = false;
    start_.met = true;
    const int first = start_.decided ? start_.delay : settings_.delay;
    delay_.Start(first);
    members_ = Members(leader, first);
    first_wait_ = first + 1; // (the leader's: its In of the rest counts their inputs from its first tick, its delay and one)
    const long long met_ms = NowMs() - from;
    Tell("row: link start delay=" + std::to_string(first) + " leads=" + (leads ? "1" : "0") + " trip_ms=" + std::to_string(std::lround(path)) +
         " held_ms=" + std::to_string(hold_ms) + " met_ms=" + std::to_string(met_ms));
    coop::LogLine("session: lockstep: the link starts at input delay %d frames (%s), %lld ms after this copy opened\n", first,
                  !leads            ? (start_.decided ? "its leader's word" : "its leader's copy gone: the setting")
                  : path < 0.0      ? "no trip known: the setting"
                                    : ("the way there and back " + std::to_string(std::lround(path)) + " ms, frame 0 held " + std::to_string(hold_ms) + " ms").c_str(),
                  met_ms);
}
