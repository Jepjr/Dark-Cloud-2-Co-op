// lockstep_hold_word.ipp: a silence hold's word: as it is sent, and the waking copy that waits for it (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-26.

// The held player's last frames before its hold, that this copy has and another lacks (lost on their way, and their sender says nothing
// more), go with the hold: that copy stood for them until the gone word (DC1 netplay_hold.cpp, the hold's record; twin held-frames-unsaid).
// Each copy has them from the first it lacks, those that lack the same in one word, those that lack none in one of the hold alone: a word holds some
// 16 frames, and one to all, from the oldest any copy lacks, never reached a living copy's while another, long silent, lacked more (twin held-one-for-all).
void Lockstep::SendSilence(PlayerNo player, bool answer) {
    const SilenceHold    &hold = silence_[player.row()];
    const Tick            from = hold.from >= 0 ? hold.from : HeldThrough(player) + 1;
    const wire::PlayerSet to_all = Elsewhere().Only(InNow());
    Tick                  first[kMaxPlayers]; // (each copy's: the first frame before the hold it lacks, `from` where it lacks none)
    Tick                  oldest = from;
    for (PlayerNo copy : AllPlayers()) {
        const bool asks = !answer && copy != player && to_all.Has(copy) && heard_from_[copy.row()] && !SwitchOn(TestSwitch::kHeldFramesUnsaid);
        first[copy.row()] = asks ? std::clamp(acked_[copy.row()][player.row()] + 1, from - kKept + 1, from) : from;
        oldest = std::min(oldest, first[copy.row()]);
    }
    if (SwitchOn(TestSwitch::kHeldOneForAll)) {
        for (PlayerNo copy : AllPlayers()) {
            first[copy.row()] = hold.from >= 0 || first[copy.row()] < from ? oldest : from;
        }
    }
    for (wire::PlayerSet left = to_all; !left.empty();) {
        std::optional<Tick> next;
        wire::PlayerSet     to;
        for (PlayerNo copy : AllPlayers()) {
            if (left.Has(copy) && (!next || first[copy.row()] == *next)) {
                next = first[copy.row()];
                to = to.With(wire::PlayerSet::Of(copy));
            }
        }
        left = left.Without(to);
        SendSilenceWord(player, answer, from, *next, to);
    }
}

void Lockstep::SendSilenceWord(PlayerNo player, bool answer, Tick from, Tick first, wire::PlayerSet to) {
    const SilenceHold &hold = silence_[player.row()];
    SilenceWord        word{player};
    word.from = from;
    word.through = std::max(hold.through, from - 1);
    word.released = hold.released && !answer;
    word.answer = answer;
    word.rest = AtRest(hold.rest); // (no hold: a rest all the same, for its reader)
    std::size_t used = 64 + kInputBytes;
    for (Tick frame = first; frame < from && static_cast<int>(word.inputs.size()) < kWindow; ++frame) { // (as many as the word takes: the next say has the rest)
        const Slot *slot = Held(frame, player);
        const std::size_t size = slot != nullptr ? kInputBytes + CommandBytes(slot->commands) : 0;
        if (used + size > wire::kMaxPayload || (slot == nullptr && !word.inputs.empty())) {
            break;
        }
        if (slot != nullptr) { // (before the first: none kept, or before its input counted)
            word.first = word.inputs.empty() ? frame : word.first;
            word.inputs.push_back(slot->input);
            word.commands.push_back(slot->commands);
            used += size;
        }
    }
    if (hold.from < 0 && word.inputs.empty()) {
        return; // (not held, and none of these lacks a frame of it this copy has)
    }
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    WriteSilenceWord(w, word);
    if (w.ok()) {
        SendTo(wire::Kind::kSilenceHold, to, w);
    }
}

// ---- the waking copy's guard (lockstep.hpp kHaveStaleMs) ----

// Its own stand for the hold's word is a gap in its leader's a round trip later. Taken as a new one, it stood again, once in every trip for good: over
// 400 ms each way a third of the game's time. So that one may be as much longer, within what its leader waits before it holds (twin word-gap-echoes).
void Lockstep::LeaderGap(long long now) {
    long long stale_ms = led_.stale_ms;
    if (const std::optional<transport::LinkStatus> link = led_.leader ? ctl_.StatusTo(*led_.leader) : std::nullopt;
        link && now <= led_.echo_ms && !SwitchOn(TestSwitch::kWordGapEchoes)) {
        stale_ms = std::max(stale_ms, std::min(stale_ms + led_.stood_ms, kHoldAfterMs - SilenceAllow(*link)));
    }
    if (led_.need >= 0 || led_.grew_ms < 0 || now - led_.grew_ms <= stale_ms) {
        return;
    }
    Tick given = std::numeric_limits<Tick>::max();
    for (PlayerNo player : AllPlayers()) {
        given = settings_.own.Has(player) ? std::min(given, own_last_[player.row()]) : given;
    }
    led_.need = given + 1;
    Tell("row: link silence word due have=" + std::to_string(led_.have) + " need=" + std::to_string(led_.need) + " next=" + std::to_string(next_) +
         " ms=" + std::to_string(now - led_.grew_ms) + " stale_ms=" + std::to_string(stale_ms));
}

void Lockstep::LeaderHas(const FrameMessage &message, long long now) {
    LeaderGap(now);
    Tick have = std::numeric_limits<Tick>::max();
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player)) {
            have = std::min(have, message.held[player.row()]);
            if (message.holding.Has(player)) {
                return; // (held: what it has for the player is the hold's rest; the hold's word comes beside this)
            }
        }
    }
    const std::optional<transport::LinkStatus> link = ctl_.StatusTo(*led_.leader);
    if (const std::uint16_t silence = message.silence_ms[OwnFirst()->row()]; silence != 0 && link) {
        led_.stale_ms = std::clamp(static_cast<long long>(silence) - SilenceAllow(*link), kStaleFloorMs, kHaveStaleMs);
    }
    if (have > led_.have) {
        led_.have = have;
        led_.grew_ms = now;
        led_.need = led_.have >= led_.need ? -1 : led_.need;
    }
}

bool Lockstep::HoldWordDue(long long now) {
    const std::optional<Group>    group = members_.At(next_);
    const std::optional<PlayerNo> first = OwnFirst();
    const bool led = group && group->leader && first && !settings_.own.Has(*group->leader) && !cut_.off && Counted(group, *first, next_) &&
                     next_ >= settings_.own_from && !RestsHere() && departed_[group->leader->row()].leave < 0 && departed_[group->leader->row()].out < 0 &&
                     !SwitchOn(TestSwitch::kHoldWordUnasked);
    if (!led || led_.leader != group->leader || led_.grew_ms < 0) {
        led_ = LeaderWord{led ? group->leader : std::nullopt, -1, now, -1, kHaveStaleMs};
        return false;
    }
    LeaderGap(now);
    const bool due = led_.need >= 0 && led_.have < next_;
    if (due && led_.stands_ms < 0) {
        led_.stands_ms = now;
    } else if (!due && led_.stands_ms >= 0) {
        led_.stood_ms = now - std::exchange(led_.stands_ms, -1);
        led_.echo_ms = now + static_cast<long long>(std::max(delay_.RoundTrip(*led_.leader), 0.0)) + led_.stood_ms + kStaleFloorMs;
    }
    return due;
}
