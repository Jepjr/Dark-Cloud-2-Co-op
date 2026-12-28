// lockstep_frames.ipp: this copy's frame message and which of its frames go in it (part of lockstep.cpp, included in place: no unit of its own; out of
// lockstep_send.ipp). Jep, 2026-12-27.

// This copy's own players' frames in a message to these copies: from the oldest one of them may lack, the lowest any of them said it holds plus
// one (or from `on`, where a sweep of them goes on: frame_sweep.hpp), as many as a player's share of the message takes (`last`: the newest that
// it takes). Whether the newest of each is among them.
bool Lockstep::FillFrames(FrameMessage &message, wire::PlayerSet to, std::size_t share, Tick on, bool last) const {
    bool newest = true;
    message.players.clear();
    for (PlayerNo player : AllPlayers()) {
        if (!settings_.own.Has(player) || own_last_[player.row()] < 0) {
            continue;
        }
        Tick from = own_last_[player.row()];
        for (PlayerNo copy : AllPlayers()) { // (a copy not heard from yet says what it holds with its first message; a gone one never again)
            if (to.Only(InNow()).Has(copy) && heard_from_[copy.row()]) {
                from = std::min(from, acked_[copy.row()][player.row()] + 1);
            }
        }
        from = std::max({from, own_last_[player.row()] - kKept + 1, std::min(on, own_last_[player.row()])});
        while (from <= own_last_[player.row()] && Held(from, player) == nullptr) {
            ++from; // (before this copy's first input: nothing to send)
        }
        if (last) {
            std::size_t room = kFramesHead;
            Tick        first = own_last_[player.row()] + 1;
            while (first > from && own_last_[player.row()] - first + 1 < kWindow) {
                room += kInputBytes + CommandBytes(Held(first - 1, player)->commands);
                if (room > share) {
                    break;
                }
                --first;
            }
            from = first;
        }
        FrameMessage::Frames frames{player};
        frames.first = from;
        std::size_t used = kFramesHead;
        for (Tick frame = from; frame <= own_last_[player.row()] && static_cast<int>(frames.inputs.size()) < kWindow; ++frame) {
            const Slot *slot = Held(frame, player);
            const std::size_t size = slot != nullptr ? kInputBytes + CommandBytes(slot->commands) : 0;
            if (slot == nullptr || used + size > share) {
                break;
            }
            used += size;
            frames.inputs.push_back(slot->input);
            frames.commands.push_back(slot->commands);
        }
        newest = newest && from + static_cast<Tick>(frames.inputs.size()) > own_last_[player.row()];
        message.players.push_back(std::move(frames));
    }
    return newest;
}

// Whether a copy's round trip takes as many frames as this message to it has of a player, or nearly: its acks come some frames after that.
bool Lockstep::OverOneMessage(PlayerNo copy, const FrameMessage &message) const {
    constexpr int kAckFrames = 4;
    const double  frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    return std::ranges::any_of(message.players, [&](const FrameMessage::Frames &frames) {
        return delay_.RoundTrip(copy) >= (static_cast<double>(frames.inputs.size()) - kAckFrames) * frame_ms;
    });
}

// The next of a copy's missing frames, more than one message takes: on from the last sent, not the oldest again until its answer has come
// all the way back (frame_sweep.hpp).
void Lockstep::FillOn(FrameMessage &message, wire::PlayerSet alike, PlayerNo copy, std::size_t share) {
    Tick lacks = std::numeric_limits<Tick>::max(), last = lacks, sent = lacks;
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player) && own_last_[player.row()] >= 0) {
            lacks = std::min(lacks, acked_[copy.row()][player.row()] + 1);
            last = std::min(last, own_last_[player.row()]);
        }
    }
    const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    const long long back = static_cast<long long>(std::max(0.0, delay_.RoundTrip(copy)) + 2.0 * frame_ms); // (sent on one frame, its answer on another)
    (void)FillFrames(message, alike, share, sweep_[copy.row()].From(lacks, last, NowMs(), back));
    for (const FrameMessage::Frames &frames : message.players) {
        sent = std::min(sent, frames.first + static_cast<Tick>(frames.inputs.size()));
    }
    for (PlayerNo one : AllPlayers()) {
        if (alike.Has(one)) {
            sweep_[one.row()].Sent(sent);
        }
    }
}

void Lockstep::SendFrames(const FrameMessage &message, wire::PlayerSet to, bool apart) {
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    if (!WriteFrameMessage(w, message)) {
        coop::LogLine("session: lockstep: frame message over %zu bytes not sent (a bug of the room's sum)\n", wire::kMaxPayload);
        return;
    }
    SendTo(wire::Kind::kFrame, to, w);
    ++counts_.sent;
    counts_.sent_bytes += static_cast<long long>(w.size());
    counts_.apart += apart ? 1 : 0;
    counts_.apart_bytes += apart ? static_cast<long long>(w.size()) : 0;
}

// This copy stood so long for a frame: another may stand for one this copy has, of a player whose copy says nothing more.
constexpr long long kLongWaitMs = 100;

void Lockstep::Send() {
    endpoint_.BeatTo(Elsewhere().Only(InNow()), here_); // (this copy's game standing till its next frame: its reader thread says it lives)
    FrameMessage message;
    message.own = settings_.own;
    message.next = next_;
    for (PlayerNo player : AllPlayers()) {
        message.held[player.row()] = HeldThrough(player);
        if (!settings_.own.Has(player) && LeadsHere() && InNow().Has(player)) { // (what a waking copy asks of its leader: kHaveStaleMs)
            const SilenceHold                         &hold = silence_[player.row()];
            const std::optional<transport::LinkStatus> link = ctl_.StatusTo(player);
            if (hold.from >= 0 && !hold.released) {
                message.holding = message.holding.With(wire::PlayerSet::Of(player));
            }
            message.silence_ms[player.row()] =
                link ? static_cast<std::uint16_t>(SilenceTime(*link, delay_.RoundTrip(player), NowMs())) : std::uint16_t{0};
        }
    }
    for (Tick frame = std::max<Tick>(0, ran_last_ - kTotalsSent + 1); frame <= ran_last_; ++frame) {
        if (cut_.off && frame >= cut_.apart && !SwitchOn(TestSwitch::kCutTotalsTold)) {
            break; // (its own world's, which only this copy knows: no total of its old group's, OwnWorld)
        }
        if (const std::optional<std::uint64_t> total = TotalOf(frame)) {
            message.totals.push_back({frame, *total});
        }
    }
    message.trips = delay_.Say(live_at_ == next_ && Live(), NowMs()); // (its next a trip's start only with its own input given now)
    // Room for each own player's frames: what is left after the fixed part, shared between them.
    int own_count = 0;
    for (PlayerNo player : AllPlayers()) {
        own_count += settings_.own.Has(player) && own_last_[player.row()] >= 0 ? 1 : 0;
    }
    const std::size_t share = FrameShare(own_count, message.totals.size());
    // One message to every copy whose lacking frames and this copy's newest fit in it. One that lacks more (held for its silence, its cable
    // out) is sent its own, on from the last one sent, those that lack the same together: in one message to all, from the oldest any copy
    // lacks, no other was ever sent the newest frame (DC1 netplay_hold.cpp:1133: the held player's apart, in windows; twin frames-one-for-all).
    // One whose round trip is longer than the frames of one message is sent the newest ones too: its acks are always a round trip old, so by the
    // others alone it took one message's frames in each trip, and every copy played at half the game's pace over 400 ms (DC1 netplay_hold.cpp
    // HostlessRestBy: its windows go on to the newest frame; twin far-oldest-only).
    wire::PlayerSet near = Elsewhere(), far;
    for (PlayerNo copy : AllPlayers()) {
        if (!near.Has(copy) || FillFrames(message, wire::PlayerSet::Of(copy), share) || SwitchOn(TestSwitch::kFramesOneForAll)) {
            continue;
        }
        wire::PlayerSet alike;
        for (PlayerNo reader : AllPlayers()) {
            if (near.Has(reader) && InNow().Has(reader) && heard_from_[reader.row()] && std::ranges::equal(acked_[reader.row()], acked_[copy.row()])) {
                alike = alike.With(wire::PlayerSet::Of(reader));
                far = OverOneMessage(reader, message) ? far.With(wire::PlayerSet::Of(reader)) : far; // (the message as filled from the oldest)
            }
        }
        near = near.Without(alike);
        FillOn(message, alike, copy, share);
        SendFrames(message, alike, true);
    }
    if (!far.empty() && !SwitchOn(TestSwitch::kFarOldestOnly)) {
        (void)FillFrames(message, far, share, -1, true);
        SendFrames(message, far, true);
    }
    // Who is outside this copy's group (it asked to come, and may ask no more) hears its frames but none of its sums: they are of another world than the
    // hearer's, whose frames have the same numbers. Held against its own there, once this copy was in that group, they named a desync where nothing differed.
    const wire::PlayerSet outside = near.Without(InNow());
    near = near.Only(InNow());
    if (!near.empty() || Elsewhere().empty()) {
        (void)FillFrames(message, near, share);
        SendFrames(message, near, false);
    }
    if (!outside.empty()) {
        (void)FillFrames(message, outside, share);
        message.totals.clear();
        SendFrames(message, outside, false);
    }
    for (PlayerNo player : AllPlayers()) {
        ExtendHold(player);
        const SilenceHold &hold = silence_[player.row()];
        if (hold.from >= 0 && (!settings_.own.Has(player) || (hold.answered && !hold.released))) {
            SendSilence(player, settings_.own.Has(player)); // (the leader's hold, or this copy's answer that it plays it)
        } else if (hold.from < 0 && waiting_ && LeadsHere() && InNow().Has(player) && !settings_.own.Has(player) && NowMs() - asked_ms_ >= kLongWaitMs) {
            SendSilence(player, false); // (no hold: its frames alone, to a copy that stands for one this copy has, and this copy for it)
        } else if (const std::optional<PlayerNo> leader = members_.Now().leader; !LeadsHere() && leader && *leader != player && !settings_.own.Has(player)) {
            // (a leader behind its own rest word, standing for a frame this copy took already: LentThrough)
            if (const Tick lacks = acked_[leader->row()][player.row()] + 1; heard_from_[leader->row()] && heard_next_[leader->row()] == lacks && lacks < next_) {
                SendSilence(player, false);
            }
        }
        if (LeadsHere() && departed_[player.row()].decided && departed_[player.row()].out >= next_) {
            RestGone(player); // (who lent its frames may be gone too)
        }
    }
}
