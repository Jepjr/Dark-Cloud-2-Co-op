// lockstep_tick.ipp: the frame's wait, flush and take, and the input delay (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15.
bool Lockstep::Ready() const {
    const std::optional<Group> group = members_.At(next_);
    for (PlayerNo player : AllPlayers()) {
        if (Counted(group, player, next_) && Held(next_, player) == nullptr) {
            return false;
        }
    }
    return true;
}

void Lockstep::Stand() {
    Pump();
    JudgeRestarts();
    AskQuiet();
}

long long Lockstep::Wait() {
    COOP_ZONE("session: wait for the others' inputs");
    asked_ms_ = NowMs(); // (the room: how long before this its group's inputs for Next() came, delay.hpp Early)
    Pump();
    JudgeRestarts();
    JudgeNotComing();
    KeepHolds(NowMs());
    AskQuiet();
    CutLost();
    if (Ready() && !HoldWordDue(NowMs())) {
        return 0;
    }
    ++counts_.waits;
    const long long start = NowMs();
    long long       sent_at = start;
    long long       say_at = 1000;
    waiting_ = true; // (what comes now came after this copy needed it: a trip's stall, delay.hpp)
    while (true) {
        endpoint_.clock().SleepMs(1);
        Pump();
        JudgeRestarts();
        JudgeNotComing();
        if (!Ready() || HoldWordDue(NowMs())) {
            Silence(NowMs(), NowMs() - start);
        }
        if (Ready() && !HoldWordDue(NowMs())) {
            break;
        }
        const long long now = NowMs();
        if (now - sent_at >= kResendMs) { // this copy's frames again: a lost datagram is the only way they are not there
            Send();
            ++counts_.resent;
            sent_at = now;
            if (settings_.waiting) {
                settings_.waiting(); // (an arriver: the leader's log asked for the frames it waits for)
            }
        }
        if (now - start >= say_at && say_at <= 32000) {
            wire::PlayerSet            missing;
            const std::optional<Group> group = members_.At(next_);
            for (PlayerNo player : AllPlayers()) {
                if (Counted(group, player, next_) && Held(next_, player) == nullptr) {
                    missing = missing.With(wire::PlayerSet::Of(player));
                }
            }
            coop::LogLine("session: lockstep: frame %lld waits %lld ms for players %02x\n", static_cast<long long>(next_), now - start,
                          static_cast<unsigned>(missing.bits()));
            say_at *= 2;
        }
    }
    waiting_ = false;
    delay_.Waited(NowMs());
    const long long waited = NowMs() - start;
    counts_.wait_ms += waited;
    counts_.wait_ms_max = std::max(counts_.wait_ms_max, waited);
    return std::max(waited, 1LL); // (a wait: a sleep at least, whatever the clock read)
}

bool Lockstep::Answered() const {
    wire::PlayerSet by;
    for (PlayerNo player : AllPlayers()) {
        const std::optional<long long> quiet = Quiet(player, NowMs()); // (nothing: no link to it, or never heard)
        const Departure               &gone = departed_[player.row()];
        if (quiet && *quiet < settings_.unheard_gone_ms && !(gone.leave >= 0 && SaidQuit(OutOfLeave(gone.leave_why)))) {
            by = by.With(wire::PlayerSet::Of(player));
        }
    }
    return ctl_.Answered(by);
}

bool Lockstep::Flush(long long ms, long long answers_ms) {
    const long long start = NowMs();
    long long       sent_at = start - kResendMs;
    while (true) {
        Pump();
        bool held = true;
        for (PlayerNo copy : AllPlayers()) {
            if (!Elsewhere().Only(InNow()).Has(copy)) {
                continue; // (a gone copy holds nothing more of this one's: never waited for)
            }
            if (Quit(copy) && QuietMs(copy).value_or(0) >= kEndedMs) {
                continue; // (it ended while this copy stood in one frame, an ending's movie: in the table still, and it answers nothing)
            }
            held = held && totals_heard_[copy.row()] >= ran_last_;
            for (PlayerNo player : AllPlayers()) {
                held = held && (!settings_.own.Has(player) || acked_[copy.row()][player.row()] >= own_last_[player.row()]);
            }
        }
        const long long now = NowMs();
        const bool      answered = Answered();
        if (held && (answered || now - start >= std::min(ms, answers_ms))) { // the last word: what this copy holds of the
            for (int i = 0; i < kLastWords; ++i) { // others', for a copy still waiting on it. Nothing answers it (a state), so it is
                Send();                            // said kLastWords times: lost, that copy waits out its own bound
            }
            if (!answered) {
                coop::LogLine("session: lockstep: this copy's last control words not answered in %lld ms\n", now - start);
            }
            return true;
        }
        if (now - start >= ms) {
            return false;
        }
        if (now - sent_at >= kResendMs) {
            Send();
            ++counts_.resent;
            sent_at = now;
        }
        endpoint_.clock().SleepMs(1);
    }
}

// The group's leader's copy (one verdict, one rule with OnGone's): another copy's out of one of its own players in that copy's
// frame is void (that copy went apart: it comes back to this one), dropped before the member table takes the frame, and its
// sender's players are named gone here, their totals from the frame not compared.
void Lockstep::VoidOwnOuts(PlayerNo sender, std::vector<Command> &commands) {
    const auto own_out = [&](const Command &command) {
        const std::optional<OutCommand> out = AsOut(command);
        return out && settings_.own.Has(out->player) && next_ >= settings_.own_from;
    };
    const auto voided = std::find_if(commands.begin(), commands.end(), own_out);
    if (voided == commands.end()) {
        return;
    }
    const PlayerNo named = AsOut(*voided)->player;
    commands.erase(std::remove_if(commands.begin(), commands.end(), own_out), commands.end());
    const wire::PlayerSet copy = ctl_.CopyOf(sender);
    for (PlayerNo player : AllPlayers()) {
        if (!copy.Has(player)) {
            continue;
        }
        SetApart(player, next_);
        if (InNow().Has(player) && departed_[player.row()].out < 0) {
            silence_said_[player.row()] = true;
            Drop(player, 0);
        }
    }
    Tell("row: link out void player=" + std::to_string(named.number()) + " from=" + std::to_string(sender.number()) + " frame=" +
         std::to_string(next_));
    coop::LogLine("session: lockstep: frame %lld: player %d's copy took this copy's player %d out: void (this copy plays the group's "
                  "leader); that copy is apart\n",
                  static_cast<long long>(next_), sender.number(), named.number());
}

void Lockstep::AskedBack(PlayerNo player) {
    away_ = away_.Without(wire::PlayerSet::Of(player)); // (it comes: this copy says its frames to it, and hears its word)
    if (!settings_.own.Has(player) && InNow().Has(player) && !asked_back_[player.row()]) {
        asked_back_[player.row()] = true;
        coop::LogLine("session: lockstep: frame %lld: player %d's copy asks to come back (it is apart): its missing frames held at once\n",
                      static_cast<long long>(next_), player.number());
    }
}

Due Lockstep::Take() {
    COOP_ZONE("session: a frame taken");
    Due due;
    due.frame = next_;
    const std::optional<Group> group = members_.At(next_);
    TickCommands               heard(next_);
    for (PlayerNo player : AllPlayers()) {
        Due::Player &one = due.players[player.row()];
        one.before = last_[player.row()];
        const Slot *slot = Held(next_, player);
        if (Counted(group, player, next_) && slot != nullptr) {
            one.counted = true;
            one.input = slot->input;
            if (!settings_.own.Has(player) && slot->at_ms >= 0 && asked_ms_ >= 0) {
                delay_.Early(player, asked_ms_ - slot->at_ms, Live(), NowMs());
            }
            if (!settings_.own.Has(player) && LeadsHere()) { // (the group's leader at the time decides: s7-join-edges, B4)
                std::vector<Command> commands = slot->commands;
                VoidOwnOuts(player, commands);
                heard.Heard(player, commands);
            } else {
                heard.Heard(player, slot->commands);
            }
        } else {
            one.input = AtRest(last_[player.row()]);
        }
        last_[player.row()] = one.input;
    }
    if (group) {
        due.applied = members_.Apply(heard);
    }
    // What this copy knew of a player's earlier copy, or of its leaving: nothing of it is the one's that comes now.
    const auto forget = [this](PlayerNo player) {
        const int row = player.row();
        departed_[row] = Departure{};
        silence_[row] = SilenceHold{};
        hold_said_[row] = HoldSaid{};
        silence_said_[row] = false;
        asked_back_[row] = false;
        watch_[row] = LinkWatch{};
        heard_from_[row] = rests_[row] = false;
        sweep_[row] = FrameSweep{};
        heard_next_[row] = 0;
        pace_of_[row] = CatchUpPace{};
        totals_heard_[row] = -1;
        apart_from_[row] = std::numeric_limits<Tick>::max();
        for (Tick &held : acked_[row]) {
            held = -1;
        }
        delay_.Forget(player); // (its trips, round trip, clock and quiet: the input delay's, delay.hpp)
    };
    for (const Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<Outcome>{}) {
        const std::optional<OutCommand> out = outcome.refusal == Refusal::kNone ? AsOut(outcome.command) : std::nullopt;
        if (const std::optional<OverCommand> over = AsOver(outcome.command); over && outcome.refusal == Refusal::kNone) {
            NotComing(over->player, OutWhy::kDropped); // (kept by every copy till its out: the lead may change before it)
        }
        if (const std::optional<OutCommand> asked = AsOut(outcome.command);
            asked && asked->why == OutWhy::kCatchUp && settings_.own.Has(outcome.sender) && (outcome.refusal != Refusal::kNone || settings_.own.Has(asked->player))) {
            CatchUpTaken(asked->player, due.frame, outcome.refusal == Refusal::kNone);
        } else if (out && settings_.own.Has(out->player) && due.frame < settings_.own_from && !(group && group->in.Has(out->player) && group->pads_from[out->player.row()] == settings_.own_from)) {
            // (the log's past: a copy that comes back replays its own player's out from its last time with the group; its In
            // follows in the log, s7-drop-hold. In by that In already, the out is this stay's: who took it in went and put it out (ComersOut), below the
            // frame its own input counts from. Passed over, it stood 15 s for the frames of a group it was not in: three-back-flake)
        } else if (out && settings_.own.Has(out->player) && outcome.sender != out->player) { // named gone by another copy, alive
            Cut("player " + std::to_string(outcome.sender.number()) + "'s copy took this copy's player " + std::to_string(out->player.number()) +
                    " out at frame " + std::to_string(due.frame),
                due.frame + 1, out->why == OutWhy::kCatchUp ? std::optional<Tick>(due.frame + 1) : std::nullopt); // (a catch-up's: its play counted through it)
            cut_.past_gone = cut_.past_gone || out->why == OutWhy::kDropped;
            cut_.stale = cut_.stale || out->why == OutWhy::kCatchUp;
        } else if (out && !settings_.own.Has(out->player)) {
            if (out->hero) { // (a friend new in the session: s8-drop-in)
                forget(out->player);
                // (nor is it gone as the seat's earlier copy was: named so, it was put out as it came)
                cut_.gone = cut_.gone.Without(wire::PlayerSet::Of(out->player));
                cut_.from[out->player.row()] = CutFrames::Heard{.count = 0, .at = due.frame, .anew = true};
            }
            Departure &gone = departed_[out->player.row()];
            gone.taken = due.frame;
            gone.counted = std::max(gone.counted, group ? group->pads_from[out->player.row()] : Tick{0});
            gone.out = std::max(gone.out, due.frame);
            gone.why = out->why;
            if (out->why == OutWhy::kParted) {
                away_ = away_.With(wire::PlayerSet::Of(out->player));
            }
            gone.left = gone.left || SaidQuit(out->why) || (gone.leave >= 0 && SaidQuit(OutOfLeave(gone.leave_why)));
            if (out->why == OutWhy::kCatchUp && settings_.own.Has(outcome.sender)) {
                CatchUpTaken(out->player, due.frame, true);
            }
            silence_[out->player.row()] = SilenceHold{}; // (out: no longer held)
            for (Tick frame = due.frame + 1; frame < next_ + kKept; ++frame) { // (what its copy said past its out: none of its next stay's)
                if (const Slot *held = Held(frame, out->player); held != nullptr && held->stay >= 0 && group && held->stay == group->pads_from[out->player.row()]) {
                    SlotOf(frame, out->player) = Slot{frame, false, {}, {}};
                }
            }
            if (gone.left) {
                ctl_.Settle(out->player); // (its copy ends: what was said to it and not answered goes with it)
            }
            asked_back_[out->player.row()] = false;
            if (const auto why = not_coming_[out->player.row()]; why == OutWhy::kParted || why == OutWhy::kDropped) {
                not_coming_[out->player.row()].reset(); // (out: it may come again, by its next ask)
            }
            if (group && group->leader == out->player) {
                EndOwnHolds("holder-out"); // its holder out: a held copy's own input counts again after it
            }
        }
        const std::optional<InCommand> in = outcome.refusal == Refusal::kNone ? AsIn(outcome.command) : std::nullopt;
        if (in && !settings_.own.Has(in->player)) {
            comers_ = in->pads_from > due.frame + 1 ? comers_.With(wire::PlayerSet::Of(in->player)) : comers_.Without(wire::PlayerSet::Of(in->player));
            took_in_ = settings_.own.Has(outcome.sender) ? took_in_.With(wire::PlayerSet::Of(in->player)) : took_in_.Without(wire::PlayerSet::Of(in->player));
            departed_[in->player.row()].restarted = false; // (the copy that asked is the one taken in, though this one heard it under two
            parted_ = false;                               // sessions before its first In; and this copy's going is over: it has company)
        }
        // This copy's group took one in: a meeting, or a friend new in the session, who starts in a place of its own and meets it next. It is cut off no more:
        // it is a host as any other.
        const std::optional<PlayerNo> took = in ? std::optional(in->player) : out && out->hero ? std::optional(out->player) : std::nullopt;
        if (took && !settings_.own.Has(*took) && cut_.off) {
            CutMeets(*took, due.frame);
        }
        if (in && !settings_.own.Has(in->player) &&
            (departed_[in->player.row()].out >= 0 || departed_[in->player.row()].taken >= 0 || away_.Has(in->player) ||
             apart_from_[in->player.row()] != std::numeric_limits<Tick>::max())) {
            // A player out before comes in again (the one way in, s7-drop-hold): its copy's word is new from here, nothing of
            // its leaving or of what its copy said before is kept (its frames after its out were never the group's).
            const int row = in->player.row();
            away_ = away_.Without(wire::PlayerSet::Of(in->player));
            if (departed_[row].why == OutWhy::kCatchUp) { // (a desync over: the next one is named anew, DC1's desync_tick)
                first_desync_.reset();
                asked_ = -1;
                repaired_ = due.frame;
            }
            catch_out_[row] = due.frame; // (weighed again from its own input's frames)
            in_again_[row] = due.frame;
            forget(in->player);
            Tell("row: link in again player=" + std::to_string(in->player.number()) + " frame=" + std::to_string(due.frame) + " pads_from=" +
                 std::to_string(in->pads_from));
        }
    }
    if (cut_.company && CutOver()) {
        cut_ = CutFrames{};
        Tell("row: link cut record over frame=" + std::to_string(due.frame));
    }
    for (PlayerNo player : AllPlayers()) {
        if (HoldSaid &said = hold_said_[player.row()]; said.from >= 0 && (due.frame > said.through || !InNow().Has(player) || members_.Now().leader != said.by)) {
            said = HoldSaid{};
        }
    }
    for (Press &press : presses_) { // an own press read for this frame: from its read to here (the row's line; its counts)
        if (press.row >= 0 && press.frame == due.frame) {
            const long long ms = NowMs() - press.ms;
            ++counts_.presses;
            counts_.press_ms += ms;
            counts_.press_ms_max = std::max(counts_.press_ms_max, ms);
            if (settings_.told) {
                settings_.told("row: link press player=" + std::to_string(press.row + 1) + " read=" + std::to_string(press.read) + " frame=" +
                               std::to_string(press.frame) + " frames=" + std::to_string(press.frame - press.read) + " ms=" + std::to_string(ms));
            }
            press.row = -1;
        } else if (press.row >= 0 && press.frame < due.frame) {
            press.row = -1; // (a frame not taken by this lockstep: a word's, a cut's)
        }
    }
    ++next_;
    ++counts_.frames;
    AdaptDelay();
    return due;
}

// ---- the input delay (delay.hpp) ----

// A copy whose game thread is away takes no frame meanwhile, whatever the time: none of this copy's inputs is late for it. Run after as if it
// played, by the clock, a copy out of the same load first took at once every frame that one had said, and stood for its next word.
bool Lockstep::AwayNow(PlayerNo copy, double frame_ms) const {
    return rests_[copy.row()] && static_cast<double>(NowMs() - pace_of_[copy.row()].NewestAt()) > 3.0 * frame_ms;
}

bool Lockstep::LateStill() const {
    const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    for (PlayerNo copy : AllPlayers()) {
        if (!Elsewhere().Only(InNow()).Has(copy) || !heard_from_[copy.row()] || AwayNow(copy, frame_ms) || next_ > heard_next_[copy.row()] + delay_.HeardDelay(copy)) {
            continue;
        }
        const double ahead = (static_cast<double>(next_ - 1 + delay()) - pace_of_[copy.row()].FrameBy(NowMs(), frame_ms)) * frame_ms;
        const bool   lacks = Counted(members_.At(next_), copy, next_) && Held(next_, copy) == nullptr; // (given by it, not here: this copy stands for it)
        const double trip = delay_.RoundTrip(copy); // (under 0: an arrival shorter than one round trip has no echo yet, so it is not known to be in time)
        if (lacks || trip < 0.0 || ahead - trip < static_cast<double>(kPhaseMarginMs)) {
            return true;
        }
    }
    return false;
}

void Lockstep::TripMeasured(PlayerNo copy, int frames) {
    delay_.FirstTrip(copy, frames * (settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0));
}

std::optional<int> Lockstep::TripFrames() const {
    const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    double       longest = -1.0;
    for (PlayerNo copy : AllPlayers()) {
        longest = Elsewhere().Only(InNow()).Has(copy) ? std::max(longest, delay_.RoundTrip(copy)) : longest;
    }
    return longest < 0.0 ? std::nullopt : std::optional(static_cast<int>(std::ceil(std::min(longest / frame_ms, static_cast<double>(kMaxDelay)))));
}

std::optional<int> Lockstep::TripFramesToAll() const {
    double longest = -1.0;
    for (PlayerNo copy : AllPlayers()) {
        if (!settings_.session.Without(settings_.own).Has(copy)) { // (one in another place too: that is whom it comes to)
            continue;
        }
        if (delay_.RoundTrip(copy) < 0.0) {
            return std::nullopt;
        }
        longest = std::max(longest, delay_.RoundTrip(copy));
    }
    return longest < 0.0 ? std::nullopt : std::optional(static_cast<int>(std::ceil(std::min(longest / FrameMs(), static_cast<double>(kMaxDelay)))));
}

bool Lockstep::Live() const {
    return live_at_ >= next_ - 1 && !Behind() && !HeldHere() && !cut_.off;
}

// The delay for the next frame's input, from what the group's copies told (delay.hpp), when this copy plays live: its own input
// given at the frame it just took; apart (catching up, held, in a load, cut off: its clock anchored anew where its catch-up
// ends), up to the rule's start, never down (delay.hpp: a copy apart starts again).
void Lockstep::AdaptDelay() {
    const bool live = live_at_ == next_ - 1 && Live();
    const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    const std::optional<InputDelay::Change> change = live ? delay_.Adapt(Elsewhere().Only(InNow()), NowMs(), frame_ms)
                                                          : delay_.Apart(Elsewhere().Only(InNow()), frame_ms);
    if (!change) {
        return;
    }
    (change->to > change->from ? grew_at_ : shrunk_at_) = next_;
    if (change->to < change->from) {
        delay_.Stale(next_ + change->from + 1); // (its inputs a frame later from here: the rooms said before it are more than there is)
    }
    ++counts_.delay_changes;
    const auto trip = [](int t) { return t == kTripNone ? std::string("none") : std::to_string(t); };
    Tell("row: link delay=" + std::to_string(change->to) + " was=" + std::to_string(change->from) + " frame=" + std::to_string(next_) + " rtt=" +
         std::to_string(std::lround(change->rtt)) + " trip=" + trip(change->trip) + " counted=" + trip(change->counted));
}

// A shrink to come (delay.hpp RoomMove): this copy's clock moved later for it, while it plays live.
// A move of the clock (the pace rule's or room's): its rooms measured again, and those told of its inputs
// taken again from the first frame of its inputs sent since (Next() and its delay, a frame more: never one sent before).
long long Lockstep::RoomMove() {
    return Live() ? delay_.RoomMove(Elsewhere().Only(InNow()), settings_.own, NowMs()) : 0;
}

void Lockstep::Moved() {
    delay_.Moved(next_ + delay() + 1);
}

// A shrink's frame: its frame given already, the read's new presses (against the frame before's), its mouse look and its trade
// word go with the next frame given (Input), its commands with it too (carried_).
void Lockstep::Carry(PlayerNo player, const FrameInput &read, const std::vector<Command> &commands) {
    const int row = player.row();
    Later(player, commands);
    const std::uint32_t pressed = read.buttons & ~OwnLastInput(player).buttons;
    if (pressed != 0 && carry_read_[row] < 0) { // (its press line counts from this read, not the frame it rides)
        carry_read_[row] = next_;
        carry_ms_[row] = NowMs();
    }
    carry_buttons_[row] |= pressed;
    for (int axis = 0; axis < 2; ++axis) {
        carry_look_[row][axis] = std::clamp(carry_look_[row][axis] + read.look[axis], -kMaxLook, kMaxLook);
    }
    if (read.trade != 0) {
        carry_trade_[row] = read.trade;
        carry_trade_chr_[row] = read.trade_chr;
    }
}

void Lockstep::Ran(Tick frame, const std::vector<std::uint64_t> &sums) {
    if (frame >= next_ || frame <= ran_last_ || sums.size() != settings_.parts.size()) {
        return;
    }
    ran_last_ = frame;
    Kept &kept = KeptOf(frame);
    kept.parts = sums;
    kept.total = SumOfParts(sums);
    for (PlayerNo copy : AllPlayers()) {
        Compare(kept, copy);
    }
}
