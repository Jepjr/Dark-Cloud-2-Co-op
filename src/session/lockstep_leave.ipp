// lockstep_leave.ipp: this copy's leaving and parting, and another's Leave (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-26.
// ---- leaving (s7-leave) ----

std::optional<Tick> Lockstep::Leave(LeaveWhy why) {
    if (leaving_ >= 0) {
        return leaving_;
    }
    if (why == LeaveWhy::kEnded && !SessionFirstHere()) { // (a copy ends only the session it plays the first player of)
        coop::LogLine("session: lockstep: this copy plays no session's first player: its ended said as left\n");
        why = LeaveWhy::kLeft;
    }
    if (SwitchOn(TestSwitch::kLeaveUnsaid)) { // the twin: the copy goes with no word, as before (its silence is all the others find)
        coop::LogLine("session: lockstep: this copy's Leave not said (the twin leave-unsaid)\n");
        return std::nullopt;
    }
    ComersOut();
    Tick last = -1;
    for (PlayerNo player : AllPlayers()) {
        if (!settings_.own.Has(player)) {
            continue;
        }
        // Its next frame: after every frame given (a load's word's too, taken back first: Load::Stop), never before the delay's.
        const Tick       frame = std::max(own_last_[player.row()] + 1, next_ + delay());
        const FrameInput rest = AtRest(OwnLastInput(player));
        RestThrough(player, frame - 1, rest);
        std::vector<Command> commands = {Make(OutCommand{player, OutOfLeave(why)})};
        if (player == OwnFirst()) {
            commands.insert(commands.end(), decided_.begin(), decided_.end());
            decided_.clear();
        }
        Slot &slot = SlotOf(frame, player);
        slot = Slot{frame, true, rest, commands};
        own_last_[player.row()] = frame;
        last = std::max(last, frame);
    }
    if (last < 0) {
        return std::nullopt;
    }
    leaving_ = last;
    leaving_why_ = why;
    Tell("row: link leave said frame=" + std::to_string(last) + " next=" + std::to_string(next_) + " why=" + LeaveWhyName(why));
    coop::LogLine("session: lockstep: this copy's players %02x leave (%s): their own outs ride frame %lld (taken next %lld); its Leave "
                  "said before anything is torn down\n",
                  static_cast<unsigned>(settings_.own.bits()), LeaveWhyName(why), static_cast<long long>(last), static_cast<long long>(next_));
    Send();      // (its frames with the outs)
    SendLeave(); // (the word, on the channel: said again until it is answered, ctl.hpp)
    return last;
}

// This copy's players apart from everyone by their own going (Part), or from their start (LockstepSettings::parted).
void Lockstep::PartedFrom(wire::PlayerSet there) {
    parted_ = true;
    for (PlayerNo player : AllPlayers()) { // (as the group it left has this copy's: out as parted, its frames none of this group's)
        Departure &gone = departed_[player.row()];
        if (settings_.own.Has(player) || !settings_.session.Has(player)) {
            continue;
        }
        away_ = away_.With(wire::PlayerSet::Of(player));
        if (!gone.left && there.Has(player)) {
            gone = Departure{};
            gone.lacks = silence_[player.row()].from; // (the first frame of its it lacks; -1: not held)
            gone.out = gone.taken = next_ - 1;
            gone.why = OutWhy::kParted;
        }
    }
    Tell("row: link parted next=" + std::to_string(next_));
    for (Tick &apart : apart_from_) { // (the frame in its step now ends elsewhere here: no total of it is compared)
        apart = std::min(apart, next_ - 1);
    }
}

void Lockstep::Part(long long ms) {
    if (cut_.off || !Leave(LeaveWhy::kWentOn)) {
        return;
    }
    const bool held = Flush(ms);
    coop::LogLine("session: lockstep: this copy's players go to another place%s\n", held ? "" : ": not held by the group in time");
    PartedFrom(InNow());
    OwnGroup(next_);
    for (PlayerNo player : AllPlayers()) { // (its own outs, and whom it took in, are its old group's: its players go on in their own)
        for (Tick frame = next_; settings_.own.Has(player) && frame <= own_last_[player.row()]; ++frame) {
            std::erase_if(SlotOf(frame, player).commands, [](const Command &command) { return AsOut(command) || AsIn(command); });
        }
        if (!SwitchOn(TestSwitch::kWentOnOutKept)) { // (the hold's word came as it left: its out was set aside, and took it out of its own group, empty then)
            for (std::vector<Command> &waiting : carried_[player.row()]) {
                std::erase_if(waiting, [](const Command &command) { return AsOut(command) || AsIn(command); });
            }
        }
    }
    for (std::optional<OutWhy> &why : not_coming_) { // (whom it took in is the old group's: none of them is out of this one)
        why = why == OutWhy::kParted ? std::nullopt : why;
    }
    leaving_ = -1;
    EndOwnHolds("parted");
}

void Lockstep::OnLeave(const wire::Datagram &datagram) {
    wire::Reader                   reader = datagram.payload("leave word");
    const std::optional<LeaveWord> word = ReadLeaveWord(reader);
    const PlayerNo                 from = *datagram.header().from;
    if (!word || !word->own.Has(from) || !word->own.Only(settings_.own).empty()) {
        ++counts_.refused;
        return;
    }
    // (gone on from a frame this copy cannot place among those it keeps: no word of this group's)
    if (word->why == LeaveWhy::kWentOn && InNow().Has(from) && (word->lacks <= next_ - kKept || word->lacks >= next_ + kKept)) {
        wire::Refused("leave word", datagram.size(), "lacks", word->lacks);
        ++counts_.refused;
        return;
    }
    ++counts_.leaves;
    ctl_.Plays(word->own);
    for (PlayerNo player : AllPlayers()) {
        Departure &gone = departed_[player.row()];
        // (its In may be on its way, and would forget this Leave, or it was taken before that copy gave a frame: JudgeNotComing. By its
        // copy's session, so a new copy of it may come)
        if (word->own.Has(player) && session_of_[from.row()] != 0 && SaidQuit(OutOfLeave(word->why)) && !(InNow().Has(player) && heard_from_[player.row()])) {
            not_coming_[player.row()] = OutWhy::kLeft;
        }
        // (a player that went to another place said one Leave as it went: its quit there is the next one)
        const bool went = gone.leave >= 0 && gone.leave_why == LeaveWhy::kWentOn && gone.taken >= 0 && word->why != LeaveWhy::kWentOn;
        if (!word->own.Has(player) || (gone.leave >= 0 && !went)) {
            continue;
        }
        // (gone on before its last In, heard late: of its stay before. Noted, it put it out just as it was back, and its next Leave was not looked at)
        if (word->why == LeaveWhy::kWentOn && InNow().Has(player) && word->last < members_.Now().pads_from[player.row()] && !SwitchOn(TestSwitch::kWentOnOutAgain)) {
            continue;
        }
        gone.leave = word->last;
        gone.leave_lacks = word->lacks;
        // An ended from a player not the session's first is its own quit (DC1: only the host's ends it).
        gone.leave_why = word->why == LeaveWhy::kEnded && !SessionFirst(player) ? LeaveWhy::kLeft : word->why;
        // Taken whenever it comes (DC1 DCO-952): before its out (the out at `last` does the rest), or after this copy or the
        // decider named it gone by its silence: then it is named left, not dropped (a quit's Leave alone: DCO-961).
        const bool quits = SaidQuit(OutOfLeave(gone.leave_why));
        const bool after = gone.out >= 0 && !gone.left && quits;
        gone.left = gone.left || (gone.out >= 0 && quits);
        Tell("row: link leave heard player=" + std::to_string(player.number()) + " last=" + std::to_string(word->last) + " next=" +
             std::to_string(next_) + " after_out=" + (after ? "1" : "0") + " why=" + LeaveWhyName(gone.leave_why));
        if (after) {
            ctl_.Settle(player); // (its copy ends: what was said to it and not answered goes with it)
            coop::LogLine("session: lockstep: player %d's Leave came after it was named gone at frame %lld: it left (said it quit), "
                          "not dropped\n",
                          player.number(), static_cast<long long>(gone.out));
        }
    }
}
