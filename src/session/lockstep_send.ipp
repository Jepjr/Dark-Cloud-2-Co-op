// lockstep_send.ipp: the lockstep: its input, sends, pump, asks, rests and the lead (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// ---- the lockstep ----

Lockstep::Lockstep(transport::Endpoint &endpoint, Ctl &ctl, Members members, LockstepSettings settings)
    : endpoint_(endpoint), ctl_(ctl), members_(std::move(members)), settings_(std::move(settings)), slots_(static_cast<std::size_t>(kKept) * kMaxPlayers),
      kept_(kKept), delay_(std::clamp(settings_.delay, 0, kMaxDelay), kMaxDelay), presses_(kPressRing) {
    settings_.delay = std::clamp(settings_.delay, 0, kMaxDelay);
    linked_ = settings_.session;
    for (Tick &last : own_input_last_) {
        last = -1;
    }
    for (Tick &read : carry_read_) {
        read = -1;
    }
    for (Tick &last : own_last_) {
        last = -1;
    }
    for (Tick &told : totals_heard_) {
        told = -1;
    }
    for (auto &copy : acked_) {
        for (Tick &held : copy) {
            held = -1;
        }
    }
    for (Tick &released : released_) {
        released = -1;
    }
    for (Tick &out : catch_out_) {
        out = -1;
    }
    for (Tick &apart : apart_from_) {
        apart = std::numeric_limits<Tick>::max();
    }
    for (Tick &in : in_again_) {
        in = -1;
    }
    // (a lockstep from a later frame, an arriver's: nothing of its own before it, every player's input before it as given; one
    // that comes back: its own from its In's frame, its frames before it the leader's log's)
    next_ = std::max<Tick>(0, settings_.start);
    ran_last_ = next_ - 1;
    for (PlayerNo player : AllPlayers()) {
        last_[player.row()] = settings_.before[player.row()];
        if (settings_.own.Has(player)) {
            own_last_[player.row()] = std::max(next_, settings_.own_from) - 1;
        }
    }
    coop::LogLine("session: lockstep: players %02x here of %02x, input delay %d frames at the start (%d ms at 30 a second; it follows "
                  "the trips: delay.hpp), %zu parts, from frame %lld\n",
                  static_cast<unsigned>(settings_.own.bits()), static_cast<unsigned>(settings_.session.bits()), settings_.delay,
                  settings_.delay * 1000 / 30, settings_.parts.size(), static_cast<long long>(next_));
    // An arriver's (from a later frame; at frame 0 the group is the first player alone, and the first frames' Ins bring the rest): who is outside the group it
    // starts in is elsewhere, as after a cut or a parting: nothing is said to them, nothing of theirs is taken till their In. Before, an arriver of two
    // players' group told its frames to the group it was cut from, which took them for its new ones once it was in there: the numbers are the same (twin outside-told).
    // Not who is in it by now: an anchor from before its giver was in names no giver in its group (twin giver-outside).
    away_ = settings_.start <= 0 || SwitchOn(TestSwitch::kOutsideTold) ? wire::PlayerSet{} : settings_.session.Without(settings_.own).Without(InNow());
    away_ = SwitchOn(TestSwitch::kGiverOutside) ? away_ : away_.Without(settings_.with);
    if (!settings_.parted.empty()) {
        PartedFrom(settings_.parted);
    }
    CutGoesOn();
}

std::optional<PlayerNo> Lockstep::OwnFirst() const {
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player)) {
            return player;
        }
    }
    return std::nullopt;
}

void Lockstep::SendTo(wire::Kind kind, wire::PlayerSet to, const wire::Writer &w) {
    if (const std::optional<PlayerNo> sender = OwnFirst()) {
        endpoint_.SendToPlayers(kind, *sender, to, w.data(), w.size());
    }
}

Lockstep::Slot &Lockstep::SlotOf(Tick frame, PlayerNo player) {
    Slot &slot = slots_[static_cast<std::size_t>(frame % kKept) * kMaxPlayers + static_cast<std::size_t>(player.row())];
    if (slot.frame != frame) {
        slot = Slot{frame, false, {}, {}};
    }
    return slot;
}

const Lockstep::Slot *Lockstep::Held(Tick frame, PlayerNo player) const {
    const Slot &slot = slots_[static_cast<std::size_t>(frame % kKept) * kMaxPlayers + static_cast<std::size_t>(player.row())];
    return slot.frame == frame && slot.has ? &slot : nullptr;
}

bool Lockstep::Counted(const std::optional<Group> &group, PlayerNo player, Tick frame) const {
    // Cut off in its replay, below the frame its own input counts from: its group's log may never come again, and Input gives no frame there. One the
    // log did give is kept; at any other it is in and at rest. From its In on its group has it so too; at a frame before that (an anchor's replay) the
    // group may have its real input, and rest is safe as it is alone, its way back a new offer (s14-three-replay; twin cut-waits-log).
    if (cut_.off && settings_.own.Has(player) && frame < settings_.own_from && Held(frame, player) == nullptr && !SwitchOn(TestSwitch::kCutWaitsLog)) {
        return false;
    }
    return group && group->in.Has(player) && group->pads_from[player.row()] <= frame;
}

Tick Lockstep::HeldThrough(PlayerNo player) const {
    Tick frame = next_;
    while (frame < next_ + kKept - 1 && Held(frame, player) != nullptr) {
        ++frame;
    }
    return frame - 1;
}

void Lockstep::Later(PlayerNo player, const std::vector<Command> &commands) {
    if (!commands.empty()) {
        for (std::vector<Command> &piece : CutToRoom(commands, CommandRoom())) {
            carried_[player.row()].push_back(std::move(piece));
        }
    }
}

// What this copy's player may say in one frame (frame_room.hpp): a frame over it would never go out.
std::size_t Lockstep::CommandRoom() const {
    return FrameRoom(std::popcount(settings_.own.bits()));
}

// What a frame says (NextFrame). decided: this copy's own outs ride it too.
std::vector<Command> Lockstep::Carried(int row, const std::vector<Command> &commands, const std::vector<Command> &decided) {
    std::vector<std::vector<Command>> &waiting = carried_[row];
    if (SwitchOn(TestSwitch::kCarriedLast)) { // the twin: the new ones first, then as many as the frame message takes, as before
        std::vector<Command> now = commands;
        while (!waiting.empty() && now.size() + waiting.front().size() <= static_cast<std::size_t>(kFrameCommandsMost)) {
            now.insert(now.end(), waiting.front().begin(), waiting.front().end());
            waiting.erase(waiting.begin());
        }
        return now;
    }
    return NextFrame(waiting, commands, CommandRoom() - (CommandBytes(decided) - 1));
}

// The commands of its own frames from `from` on, which a hold's rest takes the place of: before those that wait, which are newer.
void Lockstep::SetAside(PlayerNo player, Tick from) {
    std::vector<std::vector<Command>> frames;
    for (Tick frame = from; frame <= own_last_[player.row()]; ++frame) {
        if (const Slot *slot = Held(frame, player); slot != nullptr && !slot->commands.empty()) {
            frames.push_back(slot->commands);
        }
    }
    std::vector<std::vector<Command>> &waiting = carried_[player.row()];
    waiting.insert(waiting.begin(), frames.begin(), frames.end());
}

void Lockstep::Input(PlayerNo player, const FrameInput &read, const std::vector<Command> &commands) {
    if (!settings_.own.Has(player)) {
        return;
    }
    const Tick frame = next_ + delay();
    if (!Takes(player)) { // given by its load's word already (at rest, to the group): not given again
        if (!commands.empty()) {
            coop::LogLine("session: lockstep: player %d's %zu commands for frame %lld dropped: its load's word gave the frame\n",
                          player.number(), commands.size(), static_cast<long long>(frame));
        }
        return;
    }
    live_at_ = next_;
    const int row = player.row();
    if (frame <= own_last_[row]) { // a shrink's frame (Takes): given at the frame before, at the delay one more
        Carry(player, read, commands);
        return;
    }
    // The read a shrink's frame kept (Carry): its new presses, its mouse look and its trade word go with this one (DC1 Link::carry;
    // the twin shrink-drops-press: lost, as DC1's before).
    FrameInput input = read;
    input.buttons |= carry_buttons_[row];
    for (int axis = 0; axis < 2; ++axis) {
        input.look[axis] = std::clamp(input.look[axis] + carry_look_[row][axis], -kMaxLook, kMaxLook);
    }
    if (input.trade == 0 && carry_trade_[row] != 0) {
        input.trade = carry_trade_[row];
        input.trade_chr = carry_trade_chr_[row];
    }
    carry_buttons_[row] = 0;
    carry_look_[row][0] = carry_look_[row][1] = 0.0f;
    carry_trade_[row] = 0;
    // A growth (the delay one more since the frame before): the frame it passes over is given the input before it, its one-shot
    // parts aside (its mouse look since the frame before, its trade word: said once, on the frame read), no commands (DC1: the
    // frames a growth passes over keep the last input). The frame before may be a word's rest (a load's or a hold's): a copy
    // apart grows on the frame its own input counts again as well (delay.hpp Apart), and the frame it passes over is the rest's.
    if (grew_at_ == next_ && own_last_[row] >= 0 && frame == own_last_[row] + 2) {
        FrameInput before = OwnLastInput(player);
        before.look[0] = before.look[1] = 0.0f;
        before.trade = 0;
        before.trade_chr = -1;
        SlotOf(frame - 1, player) = Slot{frame - 1, true, before, {}};
        own_last_[row] = frame - 1;
    }
    const bool pressed = (input.buttons & ~OwnLastInput(player).buttons) != 0; // (a button down that was not on the frame before)
    if (own_last_[player.row()] >= 0 && frame > own_last_[player.row()] + 1) { // (an own frame nobody gives: said, never a silent stand)
        coop::LogLine("session: lockstep: player %d's frames %lld-%lld were never given: every copy waits for them\n", player.number(),
                      static_cast<long long>(own_last_[player.row()] + 1), static_cast<long long>(frame - 1));
    }
    Slot      &slot = SlotOf(frame, player);
    slot.has = true;
    slot.input = input;
    slot.commands = Carried(row, commands, player == OwnFirst() ? decided_ : std::vector<Command>{});
    own_last_[player.row()] = frame;
    own_input_last_[row] = frame;
    if (pressed) { // (its way to the game, for the row's press line: read now, for `frame`; a shrink's carried press from its read)
        const bool carried_press = carry_read_[row] >= 0;
        presses_[static_cast<std::size_t>(press_next_++ % kPressRing)] =
            Press{row, carried_press ? carry_read_[row] : next_, frame, carried_press ? carry_ms_[row] : NowMs()};
    }
    carry_read_[row] = -1;
    if (lead_out_ && player == OwnFirst() && NobodyServes()) { // (who outvoted it is gone since: its order to leave does nothing, DC1 ApplyLeadOut; it stays the host)
        std::erase_if(decided_, [&](const Command &command) { return settings_.own.Has(AsOut(command)->player); });
        lead_out_ = false;
        Tell("row: link lead kept next=" + std::to_string(next_));
    }
    if (!decided_.empty() && player == OwnFirst()) { // this copy's decisions (a silent member's out) ride its first frame given
        for (const Command &command : decided_) {
            const std::optional<OutCommand> out = AsOut(command);
            Departure &gone = departed_[out->player.row()];
            if (out->why == OutWhy::kCatchUp) {
                continue; // (its copy is here and plays to its out: its frames to there are its own; lockstep_verdict.ipp)
            }
            if (frame > gone.out) { // (given later than planned: the gone player at rest to the frame it now rides, the word again)
                const FrameInput rest = AtRest(Held(gone.out, out->player) ? Held(gone.out, out->player)->input : last_[out->player.row()]);
                for (Tick f = std::max(gone.out + 1, next_); f <= frame && f < next_ + kKept; ++f) {
                    Slot &more = SlotOf(f, out->player);
                    more = Slot{f, true, rest, {}};
                }
                gone.out = frame;
                SendGone(out->player);
            }
        }
        // (first: who is served on the frame its out rides is out and then in, never in and then out)
        slot.commands.insert(SwitchOn(TestSwitch::kCutAsksEarly) ? slot.commands.end() : slot.commands.begin(), decided_.begin(), decided_.end());
        decided_.clear();
    }
    if (SwitchOn(TestSwitch::kFramesAsHeard)) { // the twin: an own input is stepped as soon as it is read
        heard_last_[player.row()] = input;
    }
}

// This copy's own players' frames in a message to these copies: from the oldest one of them may lack, the lowest any of them said it holds plus
// one, as many as a player's share of the message takes. Whether the newest of each is among them.
bool Lockstep::FillFrames(FrameMessage &message, wire::PlayerSet to, std::size_t share) const {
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
        from = std::max(from, own_last_[player.row()] - kKept + 1);
        while (from <= own_last_[player.row()] && Held(from, player) == nullptr) {
            ++from; // (before this copy's first input: nothing to send)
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
    // out) is sent its own, from its oldest on, those that lack the same together: in one message to all, from the oldest any copy
    // lacks, no other was ever sent the newest frame (DC1 netplay_hold.cpp:1133: the held player's apart, in windows; twin frames-one-for-all).
    wire::PlayerSet near = Elsewhere();
    for (PlayerNo copy : AllPlayers()) {
        if (!near.Has(copy) || FillFrames(message, wire::PlayerSet::Of(copy), share) || SwitchOn(TestSwitch::kFramesOneForAll)) {
            continue;
        }
        wire::PlayerSet alike;
        for (PlayerNo reader : AllPlayers()) {
            if (near.Has(reader) && InNow().Has(reader) && heard_from_[reader.row()] && std::ranges::equal(acked_[reader.row()], acked_[copy.row()])) {
                alike = alike.With(wire::PlayerSet::Of(reader));
            }
        }
        near = near.Without(alike);
        SendFrames(message, alike, true);
    }
    if (!near.empty() || Elsewhere().empty()) {
        (void)FillFrames(message, near, share);
        SendFrames(message, near, false);
    }
    for (PlayerNo player : AllPlayers()) {
        ExtendHold(player);
        const SilenceHold &hold = silence_[player.row()];
        if (hold.from >= 0 && (!settings_.own.Has(player) || (hold.answered && !hold.released))) {
            SendSilence(player, settings_.own.Has(player)); // (the leader's hold, or this copy's answer that it plays it)
        } else if (hold.from < 0 && waiting_ && LeadsHere() && InNow().Has(player) && !settings_.own.Has(player) && NowMs() - asked_ms_ >= kLongWaitMs) {
            SendSilence(player, false); // (no hold: its frames alone, to a copy that stands for one this copy has, and this copy for it)
        }
    }
}

void Lockstep::SendSilence(PlayerNo player, bool answer) {
    const SilenceHold &hold = silence_[player.row()];
    SilenceWord        word{player};
    word.from = hold.from >= 0 ? hold.from : HeldThrough(player) + 1;
    word.through = std::max(hold.through, word.from - 1);
    word.released = hold.released && !answer;
    word.answer = answer;
    word.rest = hold.rest;
    // The held player's last frames before its hold, that this copy has and another lacks (lost on their way, and their sender says nothing
    // more): that copy stood for them until the gone word (DC1 netplay_hold.cpp, the hold's record; twin held-frames-unsaid).
    Tick            first = word.from;
    wire::PlayerSet lack;
    for (PlayerNo copy : AllPlayers()) {
        if (!answer && copy != player && Elsewhere().Only(InNow()).Has(copy) && heard_from_[copy.row()] && !SwitchOn(TestSwitch::kHeldFramesUnsaid)) {
            const Tick lacks = acked_[copy.row()][player.row()] + 1;
            first = std::min(first, std::max(lacks, word.from - kKept + 1));
            lack = lacks < word.from ? lack.With(wire::PlayerSet::Of(copy)) : lack;
        }
    }
    std::size_t used = 64 + kInputBytes;
    for (Tick frame = first; frame < word.from && static_cast<int>(word.inputs.size()) < kWindow; ++frame) { // (as many as the word takes: the next say has the rest)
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
        return; // (not held, and nobody lacks a frame of it this copy has)
    }
    unsigned char buffer[wire::kMaxPayload];
    wire::Writer  w(buffer);
    WriteSilenceWord(w, word);
    if (w.ok()) {
        SendTo(wire::Kind::kSilenceHold, hold.from >= 0 ? Elsewhere().Only(InNow()) : lack, w);
    }
}

void Lockstep::SendLeave() {
    unsigned char buffer[32];
    wire::Writer  w(buffer);
    WriteLeaveWord(w, LeaveWord{settings_.own, leaving_, leaving_why_});
    // A quit is said to every player this copy started with, a copy cut off from its group (Elsewhere then empty) too: the group it
    // went apart from may still hold its players (DC1 netplay_link.cpp NetplayExitSay: "linked or apart"; s7-landing17-reds). Any
    // other why stays its group's: a copy that comes back says no leaving to the one it comes back to.
    const bool      quits = SaidQuit(OutOfLeave(leaving_why_)) && !SwitchOn(TestSwitch::kCutLeaveUnsaid);
    wire::PlayerSet to = quits ? linked_.Without(settings_.own) : Elsewhere();
    for (PlayerNo player : AllPlayers()) { // (a copy whose players said they quit hears nobody's)
        if (const Departure &gone = departed_[player.row()]; gone.leave >= 0 && SaidQuit(OutOfLeave(gone.leave_why))) {
            to = to.Without(wire::PlayerSet::Of(player));
        }
    }
    ctl_.Say(to, wire::Kind::kLeave, w);
}

// The decider's word for a gone player to every other copy in that may lack its frames through its out (none with two copies),
// and to the gone player's own copy (s7-drop-hold, the review's root A): a copy named gone while it lives is cut off by it,
// never left waiting for its own frames past its out (a held copy's come by the leader's word alone). The twin gone-untold:
// its own copy is never told, as before.
void Lockstep::SendGone(PlayerNo player) {
    const Departure &gone = departed_[player.row()];
    wire::PlayerSet  to;
    Tick             first = gone.out + 1;
    for (PlayerNo copy : AllPlayers()) {
        if (copy == player || !Elsewhere().Only(InNow()).Has(copy) || acked_[copy.row()][player.row()] >= gone.out) {
            continue;
        }
        to = to.With(wire::PlayerSet::Of(copy));
        first = std::min(first, acked_[copy.row()][player.row()] + 1);
    }
    SendGoneWord(player, to, first);
    if (gone.decided && !SwitchOn(TestSwitch::kGoneUntold)) {
        SendGoneWord(player, wire::PlayerSet::Of(player), gone.out); // (its own copy needs no frame of it: the out alone)
    }
}

void Lockstep::SendGoneWord(PlayerNo player, wire::PlayerSet to, Tick first) {
    const Departure &gone = departed_[player.row()];
    first = std::max({first, gone.out - kKept + 1, Tick{0}});
    while (first <= gone.out && Held(first, player) == nullptr) {
        ++first; // (a frame no longer kept: the copy that lacks it cannot be helped by this word)
    }
    bool said = false;
    while (!to.empty() && (first <= gone.out || !said)) { // (as many words as its frames take, in order on the channel; one at least)
        GoneWord word{player};
        word.out = gone.out;
        word.first = std::min(first, gone.out);
        word.lacks = gone.lacks;
        word.parted = gone.why == OutWhy::kParted;
        word.apart = apart_from_[player.row()] <= gone.out ? apart_from_[player.row()] : Tick{-1};
        std::size_t used = 1 + 8 + 8 + 8 + 1 + 8 + 8 + 1; // (the word's fixed bytes: its frames stop where a word's room ends)
        for (Tick frame = first; frame <= gone.out && static_cast<int>(word.inputs.size()) < kWindow; ++frame) {
            const Slot *slot = Held(frame, player);
            const std::size_t size = slot != nullptr ? kInputBytes + CommandBytes(slot->commands) : 0;
            if (slot == nullptr || used + size > kCtlWordMost) {
                break;
            }
            used += size;
            word.inputs.push_back(slot->input);
            word.commands.push_back(slot->commands);
        }
        if (word.inputs.empty() && said) {
            return;
        }
        unsigned char buffer[kCtlWordMost];
        wire::Writer  w(buffer);
        WriteGoneWord(w, word);
        ctl_.Say(to, wire::Kind::kGone, w);
        said = true;
        if (word.inputs.empty()) {
            return;
        }
        first += static_cast<Tick>(word.inputs.size());
    }
}

bool Lockstep::Gone(PlayerNo player, Tick frame) const {
    const Tick taken = departed_[player.row()].taken;
    return taken >= 0 && frame > taken;
}

wire::PlayerSet Lockstep::InNow() const {
    return members_.Now().in;
}

void Lockstep::Tell(const std::string &line) {
    coop::LogTold(settings_.told, line);
}

void Lockstep::Pump() {
    delay_.Read(NowMs()); // (a slow frame of this copy's own: no trip for a while, delay.hpp)
    for (PlayerNo player : AllPlayers()) {
        ctl_.Trip(player, delay_.RoundTrip(player));
    }
    while (std::optional<transport::Received> received = ctl_.Receive()) { // (a control word as if it had come alone: ctl.hpp)
        const wire::Header &h = received->datagram.header();
        if (h.kind == wire::Kind::kLobbySay) { // (a friend in the room of this game under way: from no player yet, s8-drop-in)
            if (settings_.lobby) {
                settings_.lobby(*received);
            }
            continue;
        }
        // Only a member of the session's copies, never this copy's own player, from the link it is routed by (the transport
        // refused a link naming a player it may not). An offer's ask or piece is the offer's (offer.hpp), a copy cut off from
        // its group too: its way back (link).
        if (!h.from || settings_.own.Has(*h.from) || !received->link) {
            continue;
        }
        // A player's copy under a new session (s7-join-edges; the reader refused an earlier one's): a new copy at its address,
        // read in the datagrams' order, so a Leave its earlier copy said is taken before it (JudgeRestarts).
        if (std::uint32_t &session = session_of_[h.from->row()]; h.session != 0 && h.session != session) {
            restarted_[h.from->row()] = restarted_[h.from->row()] || session != 0;
            session = h.session;
            for (PlayerNo player : AllPlayers()) { // (a new copy of its players: what the one before it said of its going is not theirs)
                if (not_coming_[player.row()] && ctl_.CopyOf(*h.from).Has(player)) {
                    not_coming_[player.row()].reset();
                }
            }
        }
        HeardAgain(*received);
        if (h.kind == wire::Kind::kOfferAsk || h.kind == wire::Kind::kOfferPiece) {
            if (h.kind == wire::Kind::kOfferAsk) {
                AskedBy(*h.from);
            }
            if (settings_.offer) {
                settings_.offer(*received);
            }
            continue;
        }
        if (h.kind == wire::Kind::kWorldWords || h.kind == wire::Kind::kWorldHad || h.kind == wire::Kind::kLoadRecord) { // (the first two from a group apart: no member of this one, by its nature; a load's record from any copy)
            if (settings_.words) {
                settings_.words(*received);
            }
            continue;
        }
        if (h.kind == wire::Kind::kLeave && !Elsewhere().Has(*h.from) && linked_.Has(*h.from)) {
            OnLeave(received->datagram); // (a copy cut off hears the Leave of a player it started with: DC1 DCO-142)
            continue;
        }
        if ((cut_.off || (cut_.company && cut_.in.Has(*h.from) && !InNow().Has(*h.from))) && (h.kind == wire::Kind::kSilenceHold || h.kind == wire::Kind::kGone)) {
            HeardCutOff(received->datagram); // (its old group's leader is no member of the one it is in now)
            continue;
        }
        // (a copy out to catch up still says and hears the parts of the desync: its files; lockstep_verdict.ipp)
        if (const bool parts = h.kind == wire::Kind::kPartsAsk || h.kind == wire::Kind::kPartsSay; !(parts ? linked_ : Elsewhere()).Has(*h.from)) {
            continue;
        }
        switch (h.kind) {
            case wire::Kind::kFrame: OnFrame(received->datagram, received->at_ms); break;
            case wire::Kind::kPartsAsk: OnAsk(received->datagram); break;
            case wire::Kind::kPartsSay: OnSay(received->datagram); break;
            case wire::Kind::kRest: OnRest(received->datagram); break;
            case wire::Kind::kLeave: OnLeave(received->datagram); break;
            case wire::Kind::kGone: OnGone(received->datagram); break;
            case wire::Kind::kSilenceHold: OnSilence(received->datagram); break;
            case wire::Kind::kStart: OnStart(received->datagram, received->at_ms); break;
            default: break; // (the probe's answer is the transport's own)
        }
    }
}

void Lockstep::OnFrame(const wire::Datagram &datagram, long long at_ms) {
    wire::Reader                reader = datagram.payload("frame message");
    std::optional<FrameMessage> message = ReadFrameMessage(reader);
    const PlayerNo              from = *datagram.header().from;
    if (!message || !message->own.Has(from) || !message->own.Only(settings_.own).empty()) {
        ++counts_.refused;
        return;
    }
    ++counts_.heard;
    ctl_.Plays(message->own);
    // The input delay's word (delay.hpp): its trip here when it is the first message of its next, what it says of this copy's.
    const bool fresh = !heard_from_[from.row()] || message->next > heard_next_[from.row()];
    delay_.Heard(message->own, settings_.own, message->trips, message->next, fresh, next_, waiting_, Live(), NowMs(), at_ms,
                 SwitchOn(TestSwitch::kTripLeadCounted), SwitchOn(TestSwitch::kTripsKeptApart));
    for (PlayerNo player : AllPlayers()) {
        if (message->own.Has(player)) {
            if (fresh) {
                pace_of_[player.row()].Heard(message->next, at_ms >= 0 ? at_ms : NowMs());
            }
            heard_from_[player.row()] = true;
            heard_next_[player.row()] = std::max(heard_next_[player.row()], message->next);
            if (const std::optional<PlayerNo> first = OwnFirst(); first && message->silence_ms[first->row()] != 0) { // (its leader's alone says one)
                counts_.silence_said_ms = message->silence_ms[first->row()];
            }
            if (led_.leader == player) {
                LeaderHas(*message, NowMs());
            }
            for (PlayerNo of : AllPlayers()) {
                acked_[player.row()][of.row()] = std::max(acked_[player.row()][of.row()], message->held[of.row()]);
            }
        }
    }
    for (const FrameMessage::Frames &frames : message->players) {
        for (std::size_t i = 0; i < frames.inputs.size(); ++i) {
            const Tick frame = frames.first + static_cast<Tick>(i);
            if (frame < next_ || frame >= next_ + kKept || Gone(frames.player, frame) || away_.Has(frames.player) ||
                (deaf_from_ >= 0 && frame >= deaf_from_ && frame < deaf_from_ + 32)) {
                continue; // (taken already, or further ahead than any copy of the group can be, or past its player's out here)
            }
            Slot &slot = SlotOf(frame, frames.player);
            if (!slot.has) {
                slot.has = true;
                slot.input = frames.inputs[i];
                slot.commands = frames.commands[i];
                slot.at_ms = at_ms >= 0 ? at_ms : NowMs();
            } else if (!(slot.input == frames.inputs[i])) {
                ++counts_.refused; // (a copy said two things for one frame: its rest word, heard first, holds, said)
                coop::LogLine("session: lockstep: player %d's frame %lld differs from its rest word: the word kept\n", frames.player.number(),
                              static_cast<long long>(frame));
            }
            heard_last_[frames.player.row()] = frames.inputs[i]; // (read only by the twin frames-as-heard)
        }
    }
    for (const FrameMessage::Total &total : message->totals) {
        if (total.frame + kKept <= next_ || total.frame >= next_ + kKept || Gone(from, total.frame) || away_.Has(from) || total.frame >= apart_from_[from.row()]) {
            continue; // (a gone copy that lives on, its link back after a cut, or one gone apart: its world is not the group's)
        }
        Kept &kept = KeptOf(total.frame);
        if (!kept.theirs_has[from.row()]) {
            kept.theirs_has[from.row()] = true;
            kept.theirs[from.row()] = total.total;
            kept.said = kept.said.With(message->own);
            Compare(kept, from);
        }
        for (PlayerNo player : AllPlayers()) {
            if (message->own.Has(player)) {
                totals_heard_[player.row()] = std::max(totals_heard_[player.row()], total.frame);
            }
        }
    }
}

Lockstep::Kept &Lockstep::KeptOf(Tick frame) {
    Kept &kept = kept_[static_cast<std::size_t>(frame % kKept)];
    if (kept.frame != frame) {
        kept = Kept{};
        kept.frame = frame;
    }
    return kept;
}

void Lockstep::Ask(PlayerNo copy, Tick first) {
    if (asked_ >= 0 && first >= asked_ && next_ - asked_at_ < kKept / 8) {
        return; // (one ask at a time; again once that copy may have summed frames it had not at the last)
    }
    asked_ = first;
    asked_at_ = next_;
    unsigned char buffer[32];
    wire::Writer  w(buffer);
    WritePartsAsk(w, PartsAsk{first, first + kAskFrames - 1});
    ctl_.Say(wire::PlayerSet::Of(copy), wire::Kind::kPartsAsk, w);
    ++counts_.asks;
    coop::LogLine("session: lockstep: asked player %d's copy: say your parts for frames %lld-%lld\n", copy.number(),
                  static_cast<long long>(first), static_cast<long long>(first + kAskFrames - 1));
}

void Lockstep::OnAsk(const wire::Datagram &datagram) {
    wire::Reader                  reader = datagram.payload("parts ask");
    const std::optional<PartsAsk> ask = ReadPartsAsk(reader);
    if (!ask) {
        ++counts_.refused;
        return;
    }
    for (Tick frame = ask->first; frame <= ask->last; ++frame) {
        const Kept &kept = kept_[static_cast<std::size_t>(frame % kKept)];
        if (kept.frame != frame || kept.parts.empty()) {
            continue;
        }
        unsigned char buffer[wire::kMaxPayload];
        wire::Writer  w(buffer);
        WritePartsSay(w, PartsSay{frame, kept.parts});
        if (ctl_.Say(wire::PlayerSet::Of(*datagram.header().from), wire::Kind::kPartsSay, w)) {
            ++counts_.says;
        }
    }
}

void Lockstep::OnSay(const wire::Datagram &datagram) {
    wire::Reader                  reader = datagram.payload("parts say");
    const std::optional<PartsSay> say = ReadPartsSay(reader, settings_.parts.size());
    if (!say) {
        ++counts_.refused;
        return;
    }
    const Kept &kept = kept_[static_cast<std::size_t>(say->frame % kKept)];
    if (kept.frame != say->frame || kept.parts.size() != say->parts.size() || say->frame <= repaired_ ||
        say->frame >= apart_from_[datagram.header().from->row()] || say->frame <= in_again_[datagram.header().from->row()]) {
        return;
    }
    for (std::size_t i = 0; i < say->parts.size(); ++i) {
        if (say->parts[i] == kept.parts[i]) {
            continue;
        }
        if (!first_desync_ || say->frame < first_desync_->frame) {
            first_desync_ = Desync{say->frame, settings_.parts[i], kept.parts[i], say->parts[i], *datagram.header().from};
            coop::LogLine("session: lockstep: DESYNC frame %lld: part %s differs (this copy %016llx, player %d's copy %016llx)\n",
                          static_cast<long long>(say->frame), settings_.parts[i].c_str(), static_cast<unsigned long long>(kept.parts[i]),
                          datagram.header().from->number(), static_cast<unsigned long long>(say->parts[i]));
            if (settings_.desync_files != nullptr) { // its files, written off the game thread (desync_files.hpp)
                settings_.desync_files->Found(*first_desync_, settings_, members_.At(say->frame), next_, say->parts, [this](Tick frame) {
                    const Kept &one = kept_[static_cast<std::size_t>(frame % kKept)];
                    return one.frame == frame && !one.parts.empty() ? &one.parts : nullptr;
                });
            }
        }
        return; // the first part that differs
    }
}

bool Lockstep::Takes(PlayerNo player) const {
    const SilenceHold &hold = silence_[player.row()];
    const bool         held = hold.from >= 0 && (!hold.released || own_last_[player.row()] < hold.through); // (its own frames to come by the word)
    // A shrink's frame (delay.hpp): its frame was given at the frame before by its own read, at the delay one more; the read now
    // is taken all the same, and goes with the next frame (Input: Carry).
    const bool shrink = shrunk_at_ == next_ && own_input_last_[player.row()] == own_last_[player.row()] && next_ + delay() == own_last_[player.row()];
    return settings_.own.Has(player) && !held && (next_ + delay() > own_last_[player.row()] || shrink);
}

bool Lockstep::HeldHere() const {
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player) && silence_[player.row()].from >= 0 && !silence_[player.row()].released) {
            return true;
        }
    }
    return false;
}

bool Lockstep::RestsHere() const {
    if (HeldHere() || SwitchOn(TestSwitch::kCatchUpToRelease)) {
        return HeldHere();
    }
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player) && next_ - 1 + delay() <= released_[player.row()]) {
            return true;
        }
    }
    return false;
}

std::optional<Tick> Lockstep::SilenceHeld(PlayerNo player) const {
    const SilenceHold &hold = silence_[player.row()];
    const Tick         from = hold.from >= 0 && !hold.released ? hold.from : hold_said_[player.row()].from;
    return from >= 0 ? std::optional<Tick>(from) : std::nullopt;
}

Tick Lockstep::OwnLast(PlayerNo player) const {
    return own_last_[player.row()];
}

FrameInput Lockstep::OwnLastInput(PlayerNo player) const {
    const Tick  last = own_last_[player.row()];
    const Slot *slot = last >= 0 ? Held(last, player) : nullptr;
    return slot != nullptr ? slot->input : last_[player.row()];
}

void Lockstep::RestThrough(PlayerNo player, Tick through, const FrameInput &input) {
    if (!settings_.own.Has(player)) {
        return;
    }
    led_ = LeaderWord{}; // (a load's word, or its hold's end: no gap of the leader's word)
    for (Tick frame = own_last_[player.row()] + 1; frame <= through && frame < next_ + kKept; ++frame) {
        Slot &slot = SlotOf(frame, player);
        slot.has = true;
        slot.input = input;
        slot.commands.clear();
        own_last_[player.row()] = frame;
    }
    SilenceHold &hold = silence_[player.row()];
    if (hold.from >= 0 && own_last_[player.row()] + 1 >= hold.from) { // (a silence hold's frames after them: given, at rest by its word)
        own_last_[player.row()] = std::max(own_last_[player.row()], std::min(hold.through, next_ + kKept - 1));
        if (hold.released && own_last_[player.row()] >= hold.through) {
            hold = SilenceHold{};
        }
    }
}

// A cut copy's own frame from its old group's log: who it takes in or out is that group's, which it may have led then. Taken by its group of one, a
// player taken in would be waited for, and its own out would leave the group empty.
static std::vector<Command> WithoutMembers(std::vector<Command> commands) {
    std::erase_if(commands, [](const Command &command) { return AsIn(command) || AsOut(command); });
    return commands;
}

bool Lockstep::Put(Tick frame, PlayerNo player, const FrameInput &input, const std::vector<Command> &said) {
    if ((settings_.own.Has(player) && frame >= settings_.own_from) || frame < next_ || frame >= next_ + kKept || Gone(player, frame)) {
        return false;
    }
    if (cut_.off && !settings_.own.Has(player)) {
        return false; // (the log goes on where the link is back: nothing of its old group's others is this one's)
    }
    const std::vector<Command> commands = cut_.off ? WithoutMembers(said) : said;
    Slot                      &slot = SlotOf(frame, player);
    if (!slot.has) {
        slot.has = true;
        slot.input = input;
        slot.commands = commands;
        heard_last_[player.row()] = input; // (read only by the twin frames-as-heard)
        return true;
    }
    if (!(slot.input == input) || slot.commands != commands) {
        ++counts_.refused;
        coop::LogLine("session: lockstep: player %d's frame %lld from the leader's log differs from its frame held: the frame kept\n",
                      player.number(), static_cast<long long>(frame));
        return false;
    }
    return true;
}

std::optional<Tick> Lockstep::HeardNext(PlayerNo copy) const {
    return heard_from_[copy.row()] ? std::optional<Tick>(heard_next_[copy.row()]) : std::nullopt;
}

bool Lockstep::With(PlayerNo copy) const {
    return heard_from_[copy.row()] && heard_next_[copy.row()] >= next_ - delay_.HeardDelay(copy) - 1;
}

bool Lockstep::Near(PlayerNo copy) const {
    return heard_from_[copy.row()] && heard_next_[copy.row()] >= next_ - HoldClose();
}

Tick Lockstep::Lead() const {
    // An arriver's lockstep before its own input counts (settings().own_from: its In, commanded by its leader a few frames past
    // the group's own frame) replays the group's past, whoever was in at the frame it replays: an anchor kept from before any
    // copy that speaks now was in (s7-join-edges: a later leader serves the anchor it arrived by) holds the copy that comes back
    // alone, and judged by its members there it was with the group at its anchor's frame, its load ended and its log let go.
    Tick lead = std::max<Tick>(0, settings_.own_from - next_);
    for (PlayerNo copy : AllPlayers()) { // (a gone copy's last word is no lead)
        if (Elsewhere().Only(InNow()).Has(copy) && heard_from_[copy.row()]) {
            lead = std::max(lead, heard_next_[copy.row()] - next_);
        }
    }
    return lead;
}

bool Lockstep::Behind() const {
    if (RestsHere()) {
        return SwitchOn(TestSwitch::kLevelByWord) ? Lead() > 0 : LateThere();
    }
    return Lead() > delay();
}

// The input given at the frame just taken (next_ - 1) is for `delay` frames on. That copy asks for it when its frame comes there:
// its newest word said its frame, the trip here before it came. So it is late by the frames from that word to this one, that
// word's age, and the trip here and the trip back, the round trip by echo, less the delay: no trip one way is taken for the
// other. The margin is the pace rule's (kPhaseMarginMs).
bool Lockstep::LateThere() const {
    const double    frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    const long long now = NowMs();
    for (PlayerNo copy : AllPlayers()) {
        if (!Elsewhere().Only(InNow()).Has(copy) || !heard_from_[copy.row()]) {
            continue; // (a gone copy asks for nothing: Lead)
        }
        const double behind = static_cast<double>(heard_next_[copy.row()] - (next_ - 1) - delay()) * frame_ms;
        const double age = static_cast<double>(now - pace_of_[copy.row()].NewestAt());
        if (behind + age + std::max(0.0, delay_.RoundTrip(copy)) > -static_cast<double>(kPhaseMarginMs)) {
            return true;
        }
    }
    return false;
}

void Lockstep::OnRest(const wire::Datagram &datagram) {
    wire::Reader                  reader = datagram.payload("rest word");
    const std::optional<RestWord> word = ReadRestWord(reader);
    const PlayerNo                from = *datagram.header().from;
    if (!word || !word->own.Has(from) || !word->own.Only(settings_.own).empty()) {
        ++counts_.refused;
        return;
    }
    ++counts_.rests;
    ctl_.Plays(word->own);
    if (led_.leader == from) {
        led_.grew_ms = NowMs(); // (its leader in a load: it holds nobody)
    }
    for (const RestWord::Rest &rest : word->players) {
        for (Tick frame = std::max(rest.from, next_); frame <= rest.through && frame < next_ + kKept; ++frame) {
            Slot &slot = SlotOf(frame, rest.player);
            if (!slot.has) {
                slot.has = true;
                slot.input = rest.input;
                slot.commands.clear();
                heard_last_[rest.player.row()] = rest.input; // (read only by the twin frames-as-heard)
            } else if (!(slot.input == rest.input) || !slot.commands.empty()) {
                ++counts_.refused; // (a copy said two things for one frame: its frame message holds, said)
                coop::LogLine("session: lockstep: player %d's rest word for frame %lld differs from its frame: the frame kept\n",
                              rest.player.number(), static_cast<long long>(frame));
                break;
            }
        }
    }
}
