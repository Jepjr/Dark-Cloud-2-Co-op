// lockstep_drops.ipp: leaving, silence, holds, drops and the gone word (part of lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15.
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
        gone.leave = word->last;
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

std::optional<long long> Lockstep::Quiet(PlayerNo player, long long now) const {
    // A member's copy is heard (from this copy) when its link brought anything within `ms`; never heard: not arrived yet.
    const std::optional<transport::LinkStatus> link = ctl_.StatusTo(player);
    if (!link || link->heard == 0 || link->last_heard_ms < 0) {
        return std::nullopt;
    }
    return now - link->last_heard_ms;
}

std::optional<long long> Lockstep::QuietMs(PlayerNo player) const {
    return Quiet(player, NowMs());
}

bool Lockstep::LeadsHere() const {
    const std::optional<Group> group = members_.At(next_);
    return group && group->leader && settings_.own.Has(*group->leader) && !cut_.off;
}

bool Lockstep::SessionFirst(PlayerNo player) const {
    for (PlayerNo each : AllPlayers()) {
        if (linked_.Has(each)) {
            return each == player;
        }
    }
    return false;
}

bool Lockstep::SessionFirstHere() const {
    for (PlayerNo player : AllPlayers()) {
        if (settings_.session.Has(player)) {
            return settings_.own.Has(player) && !cut_.off;
        }
    }
    return false;
}

// The silence rule, from a wait: each counted member whose frame is missing is held past its silence time by the leader's
// copy (at once when its copy asks to come back: it is apart, its frames will not come); a copy whose leader's copy is silent
// past its silence time goes apart in place (DC1 DCO-877); else asked, then decided (lockstep.hpp; C6).
void Lockstep::Silence(long long now, long long waited_ms) {
    const std::optional<Group> group = members_.At(next_);
    if (!group || cut_.off) {
        return;
    }
    // The start's wait for the others' first inputs (DC1 HoldAllowed, SilentApartAllowed: never its link's first tick): no copy was
    // with the group yet, so none is held and none goes apart in it for kFirstWaitMs; the gone rule goes on.
    const bool first = next_ <= first_wait_ && waited_ms < kFirstWaitMs && !SwitchOn(TestSwitch::kStartWaitJudged);
    // (a link's quiet counted within this wait: a stall of this copy's own, its reader's backlog unread, is no one's silence)
    const auto within = [&](PlayerNo player) -> std::optional<long long> {
        const std::optional<long long> ms = Quiet(player, now);
        return ms ? std::optional<long long>(std::min(*ms, waited_ms)) : std::nullopt;
    };
    if (!first && !LeadsHere() && group->leader && !settings_.own.Has(*group->leader) && !SwitchOn(TestSwitch::kApartWaits)) {
        const PlayerNo                 leader = *group->leader;
        const std::optional<long long> ms = within(leader);
        if (const std::optional<transport::LinkStatus> link = ctl_.StatusTo(leader); ms && link) {
            const long long silence = SilenceTime(*link, delay_.RoundTrip(leader), now);
            const long long game_ms = link->last_game_ms < 0 ? 0 : std::min(now - link->last_game_ms, waited_ms); // (a hung game's reader thread talks on)
            const long long most = link->loads && !SwitchOn(TestSwitch::kLoadAsHang) ? settings_.load_gone_ms : kHoldAfterMs; // (a load past its rest word's frames, as Silent)
            if (*ms >= silence || game_ms >= most) {
                GoApart(leader, std::max(*ms, game_ms), *ms >= silence ? silence : most);
                return;
            }
        }
    }
    for (PlayerNo player : AllPlayers()) {
        const int row = player.row();
        if (settings_.own.Has(player) || !Counted(group, player, next_) || Held(next_, player) != nullptr) {
            continue;
        }
        const std::optional<long long> ms = within(player);
        // (a member never heard is arriving: its word gives its frames, it is never held)
        if (ms && !first && LeadsHere() && !SwitchOn(TestSwitch::kSilenceHoldOff)) {
            const long long silence = SilenceTime(*ctl_.StatusTo(player), delay_.RoundTrip(player), now);
            // (a released copy still taking frames comes to its release, however slowly: its stand counts from its last one. Counted
            // from the wait's start, a slow PC's release was taken back on its way there, and named and taken back again)
            const bool      coming = silence_[row].from >= 0 && silence_[row].released && !SwitchOn(TestSwitch::kReleaseWaitCapped);
            const long long stood_ms = coming ? std::min(waited_ms, now - pace_of_[row].NewestAt()) : waited_ms;
            if (SwitchOn(TestSwitch::kSilenceHoldAtOnce) || asked_back_[row] || *ms >= silence || stood_ms >= kHoldAfterMs) {
                Hold(player, *ms, waited_ms, SwitchOn(TestSwitch::kSilenceHoldAtOnce) || asked_back_[row] ? 0 : silence);
                continue;
            }
        }
        const std::optional<long long> quiet = Quiet(player, now);
        if (!quiet || *quiet < kQuietMs) {
            probe_gap_[row] = 0; // (heard again: the next silence starts its probes afresh)
            silence_said_[row] = false;
            continue;
        }
        Judge(player, *quiet, now);
    }
}

void Lockstep::LeaderGap(long long now) {
    if (led_.need >= 0 || led_.grew_ms < 0 || now - led_.grew_ms <= led_.stale_ms) {
        return;
    }
    Tick given = std::numeric_limits<Tick>::max();
    for (PlayerNo player : AllPlayers()) {
        given = settings_.own.Has(player) ? std::min(given, own_last_[player.row()]) : given;
    }
    led_.need = given + 1;
    Tell("row: link silence word due have=" + std::to_string(led_.have) + " need=" + std::to_string(led_.need) + " next=" + std::to_string(next_) +
         " ms=" + std::to_string(now - led_.grew_ms) + " stale_ms=" + std::to_string(led_.stale_ms));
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
    return led_.need >= 0 && led_.have < next_;
}

// A copy whose leader's copy is silent past its silence time within its wait (Silence; DC1 DCO-877, the same rule and time as
// the leader's hold): apart in place, its players a group of their own; nobody named gone, its way back the one way in.
void Lockstep::GoApart(PlayerNo leader, long long quiet_ms, long long silence_ms) {
    Tell("row: link apart leader=" + std::to_string(leader.number()) + " ms=" + std::to_string(quiet_ms) + " silence_ms=" +
         std::to_string(silence_ms) + " next=" + std::to_string(next_));
    Cut("its leader's copy (player " + std::to_string(leader.number()) + "'s) silent " + std::to_string(quiet_ms) +
            " ms in this copy's wait for frame " + std::to_string(next_) + ", past its silence time " + std::to_string(silence_ms) +
            " ms: apart in place, nobody named gone (DC1 DCO-877)",
        next_);
    SayCut(next_);
}

// A player's copy heard under a new session: a new copy at its address, its earlier copy gone, whatever the new one says (DC1
// netplay_hold.cpp:374-377, "a new session: its side of the link closed: gone"; s7-join-edges: before, a copy restarted at an
// address was heard as the old one, its frames never coming, and its group waited for good). One verdict, the gone rule's
// deciders': a copy whose leader's copy restarted goes apart in place (as for its silence: nobody named gone here); the
// leader's copy names a restarted member gone. Not after the player's Leave (it left by its word: its new copy arrives by the
// one way in) or its out. A player out of this copy's group is noted: where it went to another place, its group's leader names the old
// copy left by it, or the new one would be taken for one that stands elsewhere and never be served (link LeftElsewhere; s9-meet).
// Twin session-unsaid: no session said, none judged.
void Lockstep::JudgeRestarts() {
    for (PlayerNo player : AllPlayers()) {
        const int row = player.row();
        if (!restarted_[row]) {
            continue;
        }
        restarted_[row] = false;
        const std::optional<Group> group = members_.At(next_);
        Departure                 &gone = departed_[row];
        if (!settings_.own.Has(player) && !InNow().Has(player)) {
            gone.restarted = true;
            Tell("row: link restarted elsewhere player=" + std::to_string(player.number()) + " next=" + std::to_string(next_));
        }
        if (cut_.off && cut_.leader == player && !cut_.restarted) { // (cut first by its silence, a crash: the group it was cut from is gone now)
            cut_.restarted = true;
            Tell("row: link cut restarted player=" + std::to_string(player.number()) + " next=" + std::to_string(next_));
        }
        if (cut_.off || !group || !group->in.Has(player) || settings_.own.Has(player) || gone.leave >= 0 || gone.out >= 0) {
            coop::LogLine("session: lockstep: frame %lld: player %d's copy restarted (a new session at its address), %s: nothing to judge\n",
                          static_cast<long long>(next_), player.number(), gone.leave >= 0 ? "after its Leave" : gone.out >= 0 ? "after its out" : "not in this copy's group");
            continue;
        }
        Tell("row: link restarted player=" + std::to_string(player.number()) + " next=" + std::to_string(next_) + " leader=" +
             std::to_string(group->leader ? group->leader->number() : 0));
        if (group->leader == player && !LeadsHere()) {
            Cut("its leader's copy (player " + std::to_string(player.number()) + "'s) restarted: a new session at its address, its earlier copy "
                "gone (DC1 netplay_hold.cpp:374-377): apart in place, nobody named gone",
                next_);
            cut_.restarted = cut_.off; // (the group it was cut from is gone with that copy: the way back is a rejoin, never a meeting)
            return;
        }
        if (LeadsHere()) {
            coop::LogLine("session: lockstep: frame %lld: player %d's copy restarted: a new session at its address, its earlier copy gone "
                          "(DC1 netplay_hold.cpp:374-377): the gone rule\n",
                          static_cast<long long>(next_), player.number());
            Drop(player, 0);
        }
    }
}

// A player taken into this copy's group whose copy will not come (NotComing, or its quit heard): no frame of its is waited for. Out by this copy's word,
// the leader's, at its next frame; before its In is taken the mark waits for it. (Before, the group stood for its first frame 750 ms, held
// it, and named a living player dropped once kHoldMost frames were held: the review's X2, and X3 for one that quit.)
void Lockstep::JudgeNotComing() {
    const std::optional<Group> group = members_.At(next_);
    for (PlayerNo player : AllPlayers()) {
        const int row = player.row();
        if (!not_coming_[row] || cut_.off || !LeadsHere() || settings_.own.Has(player) || !group || !group->in.Has(player) || departed_[row].out >= 0 ||
            (departed_[row].leave >= 0 && not_coming_[row] == OutWhy::kParted)) { // (its own Leave takes it out)
            continue;
        }
        Tell("row: link comes not player=" + std::to_string(player.number()) + " next=" + std::to_string(next_) + " why=" + OutWhyName(*not_coming_[row]));
        Drop(player, 0, not_coming_[row]);
    }
}

// The gone rule's verdict (DC1's check-in, never silence alone): the link says it is closed, or nothing at all came from it for
// unheard_gone_ms; empty: neither (the hold goes on).
std::string Lockstep::Closed(PlayerNo player, long long quiet_ms) const {
    const std::optional<transport::LinkStatus> link = ctl_.StatusTo(player);
    if (!link) {
        return {};
    }
    if (link->steam_session == 4 || link->steam_session == 5) { // (Steam's ClosedByPeer, ProblemDetectedLocally: DC1's)
        return link->steam_session == 4 ? "Steam says its copy closed the session" : "Steam says the session failed";
    }
    if (link->steam_session < 0 && link->resets > check_resets_[player.row()]) {
        return "the system says no one is at its port";
    }
    if (quiet_ms >= settings_.unheard_gone_ms) {
        return "nothing at all heard from it for " + std::to_string(quiet_ms) + " ms";
    }
    return {};
}

// A quiet member (its frame missing, or held for its silence): its link probed, backing off; gone by the gone rule (Closed),
// decided by the group's leader alone. The twins silent-gone and apart-waits: gone past kOldSilentMs of silence alone, by the
// lowest player in whose copy this copy hears, as before.
void Lockstep::Judge(PlayerNo player, long long ms, long long now) {
    const std::optional<Group> group = members_.At(next_);
    const int                  row = player.row();
    if (!group) {
        return;
    }
    if (probe_gap_[row] == 0 || now >= probe_at_[row]) { // ask before deciding: its reader thread answers a probe
        if (probe_gap_[row] == 0) {
            check_resets_[row] = ctl_.StatusTo(player).value_or(transport::LinkStatus{}).resets; // (the check's start: its port's reset after it is its word)
        }
        probe_gap_[row] = probe_gap_[row] == 0 ? kQuietMs : probe_gap_[row] * 2;
        probe_at_[row] = now + probe_gap_[row];
        counts_.probes += ctl_.ProbeTo(player, ++probe_nonce_) == transport::Sent::kSent ? 1 : 0;
        if (probe_gap_[row] == kQuietMs) {
            coop::LogLine("session: lockstep: frame %lld: player %d's copy heard nothing for %lld ms: its link probed, backing off\n",
                          static_cast<long long>(next_), player.number(), ms);
        }
    }
    if (silence_said_[row]) {
        return;
    }
    std::string why;
    if (SwitchOn(TestSwitch::kSilentGone) || SwitchOn(TestSwitch::kApartWaits)) {
        if (ms < kOldSilentMs) {
            return;
        }
        // The decider: the lowest player in whose copy this copy hears (its own first of all), so one copy decides.
        std::optional<PlayerNo> decider;
        for (PlayerNo candidate : AllPlayers()) {
            if (candidate == player || !group->in.Has(candidate)) {
                continue;
            }
            const std::optional<long long> heard_ms = settings_.own.Has(candidate) ? std::optional<long long>(0) : Quiet(candidate, now);
            if (heard_ms && *heard_ms < kOldSilentMs) {
                decider = candidate;
                break;
            }
        }
        if (!decider || !settings_.own.Has(*decider)) {
            silence_said_[row] = true;
            coop::LogLine("session: lockstep: frame %lld: player %d's copy silent %lld ms: player %d's copy decides, its word awaited\n",
                          static_cast<long long>(next_), player.number(), ms, decider ? decider->number() : 0);
            return;
        }
        why = "silent past " + std::to_string(kOldSilentMs) + " ms (the twins' rule)";
    } else {
        if (!LeadsHere()) {
            return; // (one copy decides: the leader's; a copy whose leader is silent goes apart: Silence)
        }
        why = Closed(player, ms);
        if (why.empty()) {
            return; // (not from silence alone: the hold goes on)
        }
    }
    if (SwitchOn(TestSwitch::kSilenceWaits)) { // the twin: silence is said and waited out for good, as before the rule
        silence_said_[row] = true;
        Tell("row: link silent player=" + std::to_string(player.number()) + " ms=" + std::to_string(ms) + " gone=0 next=" + std::to_string(next_));
        coop::LogLine("session: lockstep: frame %lld: player %d's copy silent %lld ms: not named gone (the twin silence-waits)\n",
                      static_cast<long long>(next_), player.number(), ms);
        return;
    }
    coop::LogLine("session: lockstep: frame %lld: player %d's copy: %s: the gone rule\n", static_cast<long long>(next_), player.number(),
                  why.c_str());
    Drop(player, ms);
}

// The leader's copy holds a member for its silence: at rest from the first frame of its this copy lacks, through this copy's
// own input's frame (extended each frame: KeepHolds); its word to every copy in, the held one's too.
void Lockstep::Hold(PlayerNo player, long long quiet_ms, long long waited_ms, long long silence_ms) {
    const int    row = player.row();
    if (SilenceHold &held = silence_[row]; held.from >= 0 && held.released && !SwitchOn(TestSwitch::kReleaseOnce)) {
        // Its release not answered past the silence time (its copy's own frame after it never came): taken back, the same hold
        // goes on, so its copy, its release lost, plays on at rest as the group does; one that took it plays on its own (cut off).
        held.released = false;
        held.answered = false;
        ExtendHold(player);
        Tell("row: link silence release back player=" + std::to_string(player.number()) + " from=" + std::to_string(held.from) + " at=" +
             std::to_string(next_) + " next=" + std::to_string(next_));
        coop::LogLine("session: lockstep: frame %lld: player %d's frame after its release missing (quiet %lld ms, the wait %lld ms): "
                      "the release taken back, its hold from frame %lld goes on\n",
                      static_cast<long long>(next_), player.number(), quiet_ms, waited_ms, static_cast<long long>(held.from));
        SendSilence(player, false);
        return;
    }
    const Tick   from = HeldThrough(player) + 1;
    const Slot  *before = from - 1 >= next_ ? Held(from - 1, player) : nullptr;
    SilenceHold &hold = silence_[row];
    hold = SilenceHold{from, from - 1, false, false, AtRest(before != nullptr ? before->input : last_[row]), silence_ms};
    const Tick to = std::min(next_ + delay(), next_ + kKept - 1);
    for (Tick frame = from; frame <= to; ++frame) {
        SlotOf(frame, player) = Slot{frame, true, hold.rest, {}};
    }
    hold.through = std::max(hold.through, to);
    ++counts_.silence_holds;
    const bool talking = quiet_ms < silence_ms;
    Tell("row: link silence hold player=" + std::to_string(player.number()) + " from=" + std::to_string(from) + " next=" + std::to_string(next_) +
         " silence_ms=" + std::to_string(silence_ms) + " quiet_ms=" + std::to_string(quiet_ms) + " waited_ms=" + std::to_string(waited_ms) +
         " talking=" + (talking ? "1" : "0"));
    coop::LogLine("session: lockstep: frame %lld: player %d's frame missing, its link %s %lld ms (its silence time %lld ms): held at rest from "
                  "frame %lld while its copy is away; the group plays on\n",
                  static_cast<long long>(next_), player.number(), talking ? "talking, the wait" : "quiet", talking ? waited_ms : quiet_ms, silence_ms,
                  static_cast<long long>(from));
    SendSilence(player, false);
}

// A hold at rest through this copy's own input's frame (its word then gives the held copy its frame with the leader's input).
void Lockstep::ExtendHold(PlayerNo player) {
    SilenceHold &hold = silence_[player.row()];
    if (hold.from < 0 || hold.released || settings_.own.Has(player)) {
        return;
    }
    const Tick to = std::min(next_ + delay(), next_ + kKept - 1);
    for (Tick frame = std::max(hold.through + 1, next_); frame <= to; ++frame) {
        SlotOf(frame, player) = Slot{frame, true, hold.rest, {}};
    }
    hold.through = std::max(hold.through, to);
}

// Whether a held copy's first own input after a release named now, for the frame `release`, would be here as this copy asks for
// that frame: that copy gives it at its own frame its delay before the release, its catch-up's frames from its newest word on at
// the pace they came (pace.hpp CatchUpPace), this copy's at the world's. Its pace counts as the world's at the slowest: a copy on
// its clock again is in time when its newest word, had it carried that input, was. The twin release-unpaced: near is enough,
// whatever its pace, as before.
double Lockstep::WaitFor(PlayerNo player, Tick release, long long now, double its_ms) const {
    const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    const double frames = static_cast<double>(release - delay_.HeardDelay(player) - heard_next_[player.row()]);
    const double since_ms = std::min(static_cast<double>(now - pace_of_[player.row()].NewestAt()), its_ms); // (late itself: no nearer than its next frame)
    return frames * its_ms - since_ms - static_cast<double>(release - next_) * frame_ms;
}

bool Lockstep::InTime(PlayerNo player, Tick release, long long now) const {
    if (SwitchOn(TestSwitch::kReleaseUnpaced)) {
        return true;
    }
    const CatchUpPace &pace = pace_of_[player.row()];
    if (pace.FrameMs() < 0.0) {
        return false; // (one word of it: its next says its pace)
    }
    const double frame_ms = settings_.frame_ms ? settings_.frame_ms() : 1000.0 / 30.0;
    return WaitFor(player, release, now, std::min(pace.FrameMs(), frame_ms)) <= 0.0;
}

// The leader's holds beside play, each frame: at rest through its own input's frame, the gone rule judged (probes; Closed, or
// past kHoldMost frames held), released once its copy plays the held frames and is near the group (Near); a released one kept, its
// word said with every message, until its copy's own frame after the release comes (DC1 DCO-334).
void Lockstep::KeepHolds(long long now) {
    for (PlayerNo player : AllPlayers()) {
        const int    row = player.row();
        SilenceHold &hold = silence_[row];
        if (hold.from < 0 || settings_.own.Has(player)) {
            continue;
        }
        if (!InNow().Has(player) || departed_[row].out >= 0) {
            hold = SilenceHold{}; // (out, or named gone: the gone word goes on from here)
            continue;
        }
        if (hold.released) {
            const bool over = SwitchOn(TestSwitch::kReleaseOnce) ? next_ > hold.through // (the twin: said until passed, as before)
                                                                  : next_ > hold.through + 1 || HeldThrough(player) > hold.through;
            if (over) {
                hold = SilenceHold{}; // (its own input came after the release: the hold is over)
            }
            continue;
        }
        ExtendHold(player);
        const std::optional<long long> ms = Quiet(player, now);
        if (ms && *ms >= kQuietMs) {
            Judge(player, *ms, now);
        } else {
            probe_gap_[row] = 0;
            silence_said_[row] = false;
        }
        if (departed_[row].out >= 0) {
            hold = SilenceHold{};
            continue;
        }
        // Its copy said it quits while this copy holds it: its own out rides a frame that is at rest here, never to be taken, so
        // it is named gone now by this copy's word, left and not dropped (DC1 DCO-952, DCO-961: a quit alone). Before, it waited
        // for its link to be judged closed: 30 s where no system says so (twin held-leave-waits).
        if (const Departure &gone = departed_[row]; LeadsHere() && gone.leave >= 0 && SaidQuit(OutOfLeave(gone.leave_why)) &&
                                                    !SwitchOn(TestSwitch::kHeldLeaveWaits)) {
            Drop(player, ms.value_or(0));
            hold = SilenceHold{};
            continue;
        }
        if (next_ - hold.from > kHoldMost) { // its copy could no longer replay the held frames from its group's
            Tell("row: link silence held past the record player=" + std::to_string(player.number()) + " from=" + std::to_string(hold.from) +
                 " next=" + std::to_string(next_));
            silence_said_[row] = true;
            Drop(player, ms.value_or(0));
            hold = SilenceHold{};
            continue;
        }
        if (now - pace_of_[row].NewestAt() >= kPaceStandMs) {
            hold.nearest = kKept; // (it stands again: its catch-up starts anew as it goes on)
            hold.too_slow = false;
        } else if (const Tick away = next_ - heard_next_[row]; hold.answered && away < hold.nearest) {
            hold.nearest = away;
            hold.nearer_at = next_;
            hold.too_slow = false;
        }
        // A copy that was near and came no nearer for kHoldNoNearer frames (a PC no faster than the game, or slower) is as near as it
        // gets: released wherever it is, its group waiting once, as one near was before. By its distance, never by its pace: a slow
        // PC's uneven frames say a pace like the world's while it still gains. One still gaining as the record ends is released
        // there too, once: near, it costs its group one wait, never its place (not come by then, the next frame names it gone).
        bool stuck = (hold.nearest <= HoldClose() && next_ - hold.nearer_at >= kHoldNoNearer) || (next_ - hold.from == kHoldMost && Near(player));
        // Released once its copy is near (DC1's kHoldCloseTicks: its frames taken at once, it reaches the release first), and
        // its first own input would be in time (InTime), never only once with the group: a catch-up no faster than the group's frames never got there (s7-hold-release; twin
        // release-with-group: With, as before).
        const Tick release = next_ + delay() + 1 + HoldLead();
        // (a stuck one's group stands for it once, or not at all: its wait predicted at its own pace as it is found stuck, and not
        // asked again until it comes nearer, so one near the limit is never let in by a fast moment. Twin release-any-wait)
        if (stuck && hold.answered && !SwitchOn(TestSwitch::kReleaseAnyWait)) {
            const double its_ms = pace_of_[row].FrameMs();
            const double wait_ms = its_ms < 0.0 ? 0.0 : WaitFor(player, release, now, its_ms);
            if (!hold.too_slow && wait_ms > static_cast<double>(kHoldLongestMs)) {
                hold.too_slow = true;
                Tell("row: link silence too slow player=" + std::to_string(player.number()) + " from=" + std::to_string(hold.from) + " next=" +
                     std::to_string(next_) + " wait_ms=" + std::to_string(std::llround(wait_ms)));
                coop::LogLine("session: lockstep: frame %lld: player %d's copy comes no nearer at %.1f ms a frame: the group would stand %.0f ms "
                              "for it (%lld at most): it stays held\n",
                              static_cast<long long>(next_), player.number(), its_ms, wait_ms, kHoldLongestMs);
            }
            stuck = !hold.too_slow && its_ms >= 0.0; // (no pace known yet: its next word says it)
        }
        if (hold.answered && (SwitchOn(TestSwitch::kReleaseWithGroup) ? With(player) : stuck || (Near(player) && InTime(player, release, now)))) {
            for (Tick frame = hold.through + 1; frame < release && frame < next_ + kKept; ++frame) {
                SlotOf(frame, player) = Slot{frame, true, hold.rest, {}};
            }
            hold.through = release - 1;
            hold.released = true;
            ++counts_.silence_releases;
            Tell("row: link silence release player=" + std::to_string(player.number()) + " from=" + std::to_string(hold.from) + " at=" +
                 std::to_string(release) + " next=" + std::to_string(next_) + " frames=" + std::to_string(release - hold.from));
            coop::LogLine("session: lockstep: frame %lld: player %d's copy plays the held frames and is near the group: its own input "
                          "counts again from frame %lld (%lld frames held)\n",
                          static_cast<long long>(next_), player.number(), static_cast<long long>(release),
                          static_cast<long long>(release - hold.from));
            SendSilence(player, false);
        }
    }
}

// A silence word: the leader's hold of a player (this copy's own: it plays the held frames, or it is cut off when it took one
// past the hold's first), or a held copy's answer (on the leader's copy).
void Lockstep::OnSilence(const wire::Datagram &datagram) {
    wire::Reader                     reader = datagram.payload("silence word");
    const std::optional<SilenceWord> word = ReadSilenceWord(reader);
    const wire::PlayerSet            copy = ctl_.CopyOf(*datagram.header().from); // (whose word it is)
    if (!word || !settings_.session.Has(word->player)) {
        ++counts_.refused;
        return;
    }
    ++counts_.silence_words;
    if (settings_.own.Has(word->player) && word->from < settings_.own_from) {
        return; // (a hold of its own player from before its own input counts: the log's past, a copy that comes back)
    }
    if (settings_.own.Has(word->player) && !word->answer && !word->released && word->through < word->from) {
        return; // (no hold: its player's frames alone, for a copy that lacks them)
    }
    const int    row = word->player.row();
    SilenceHold &hold = silence_[row];
    if (word->answer) { // its held copy's: it plays the held frames
        if (!copy.Has(word->player)) {
            ++counts_.refused;
            return;
        }
        if (hold.from == word->from && !hold.answered) {
            hold.answered = true;
            hold.nearest = kKept; // (its catch-up from here)
            ++counts_.silence_answers;
            Tell("row: link silence answered player=" + std::to_string(word->player.number()) + " from=" + std::to_string(word->from) +
                 " next=" + std::to_string(next_));
        }
        return;
    }
    const std::optional<PlayerNo> leader = members_.Now().leader;
    if (!leader || !copy.Has(*leader) || cut_.off) {
        return; // (the word of a copy that does not lead this copy's group)
    }
    if (!settings_.own.Has(word->player)) { // another copy's player held (3+ copies): its frames at rest as the leader says
        if (!SwitchOn(TestSwitch::kHeldWordUnkept)) {
            hold_said_[row] = word->released || word->through < word->from ? HoldSaid{} : HoldSaid{word->from, word->through, leader};
        }
        for (std::size_t i = 0; i < word->inputs.size(); ++i) { // (and its last ones before that, which this copy may lack)
            const Tick frame = word->first + static_cast<Tick>(i);
            if (frame >= next_ && frame < next_ + kKept && !Gone(word->player, frame) && Held(frame, word->player) == nullptr) {
                SlotOf(frame, word->player) = Slot{frame, true, word->inputs[i], word->commands[i]};
            }
        }
        for (Tick frame = std::max(word->from, next_); frame <= word->through && frame < next_ + kKept; ++frame) {
            SlotOf(frame, word->player) = Slot{frame, true, word->rest, {}};
        }
        return;
    }
    if (word->from <= released_[row]) {
        if (word->released || word->through <= released_[row] || SwitchOn(TestSwitch::kReleaseOnce)) {
            return; // (a hold this copy played and was released from, said again)
        }
        // Its release taken back (its own frames after it never came to the leader): it plays the hold on from the frame after the
        // release, if it took none of its own frames past it; else it cannot play the group's frames and goes on alone.
        if (next_ > released_[row] + 1) {
            Tell("row: link silence past player=" + std::to_string(word->player.number()) + " from=" + std::to_string(released_[row] + 1) +
                 " next=" + std::to_string(next_));
            Cut("its leader's copy took its player " + std::to_string(word->player.number()) + "'s release back at frame " +
                    std::to_string(released_[row] + 1) + ", and this copy took frames to " + std::to_string(next_ - 1),
                next_, released_[row] + 1);
            SayCut(next_);
            return;
        }
        SetAside(word->player, released_[row] + 1); // (its commands there go with its first frames after)
        for (Tick frame = released_[row] + 1; frame <= own_last_[row]; ++frame) {
            SlotOf(frame, word->player) = Slot{frame, true, word->rest, {}};
        }
        hold = SilenceHold{word->from, std::max(released_[row], own_last_[row]), false, true, word->rest, 0};
        released_[row] = -1;
        Tell("row: link silence held again player=" + std::to_string(word->player.number()) + " from=" + std::to_string(word->from) + " next=" +
             std::to_string(next_) + " through=" + std::to_string(word->through));
    } else if (hold.from != word->from) {
        if (word->from < next_) { // it took a frame the group holds at rest: it cannot play the group's frames
            Tell("row: link silence past player=" + std::to_string(word->player.number()) + " from=" + std::to_string(word->from) + " next=" +
                 std::to_string(next_));
            Cut("its leader's copy holds its player " + std::to_string(word->player.number()) + " at rest from frame " +
                    std::to_string(word->from) + ", and this copy took frames to " + std::to_string(next_ - 1),
                next_, word->from);
            SayCut(next_);
            return;
        }
        SetAside(word->player, word->from); // (its commands there go with its first frames after)
        hold = SilenceHold{word->from, word->from - 1, false, true, word->rest, 0};
        for (Tick frame = word->from; frame <= own_last_[row] && frame < next_ + kKept; ++frame) {
            SlotOf(frame, word->player) = Slot{frame, true, word->rest, {}};
        }
        ++counts_.held_here;
        Tell("row: link silence held here player=" + std::to_string(word->player.number()) + " from=" + std::to_string(word->from) + " next=" +
             std::to_string(next_) + " through=" + std::to_string(word->through) + " carried=" + std::to_string(std::accumulate(carried_[row].begin(), carried_[row].end(), std::size_t{0}, [](std::size_t n, const std::vector<Command> &one) { return n + one.size(); })));
        coop::LogLine("session: lockstep: frame %lld: its leader's copy held player %d at rest from frame %lld while this copy was away: "
                      "it plays the held frames as the group did\n",
                      static_cast<long long>(next_), word->player.number(), static_cast<long long>(word->from));
    }
    // At rest through the word: its own last frame given moves on only from the frame after it (a load's word, or an arrival's,
    // gives the frames before `from` the group took: Load::Keep, so its own frames stay one run).
    for (Tick frame = std::max(hold.through + 1, word->from); frame <= word->through && frame < next_ + kKept; ++frame) {
        SlotOf(frame, word->player) = Slot{frame, true, word->rest, {}};
    }
    hold.through = std::max(hold.through, word->through);
    if (own_last_[row] + 1 >= word->from) {
        own_last_[row] = std::max(own_last_[row], std::min(hold.through, next_ + kKept - 1));
    }
    if (word->released && !hold.released) {
        hold.released = true;
        released_[row] = word->through;
        Tell("row: link silence released here player=" + std::to_string(word->player.number()) + " at=" + std::to_string(word->through + 1) +
             " next=" + std::to_string(next_));
        coop::LogLine("session: lockstep: frame %lld: player %d released: its own input counts again from frame %lld\n",
                      static_cast<long long>(next_), word->player.number(), static_cast<long long>(word->through + 1));
        // A release that came late (lost, and said again: DC1 DCO-334): its own inputs for the frames after it, taken while it
        // was held, were not given: at rest through this frame's own input's (as a hold's end, EndOwnHolds), none missing.
        RestThrough(word->player, next_ + delay(), AtRest(OwnLastInput(word->player)));
    }
    if (hold.released && own_last_[row] >= hold.through) {
        hold = SilenceHold{}; // (its own frames given through the release's: its own input from the next)
    }
}

// A dropped copy's totals from a frame on are its own world's (Drop decides it, the gone word tells it). One heard before that left the mark of the
// first desync set, and a real one after it was not asked for and wrote no files (twin dropped-mark-kept).
void Lockstep::SetApart(PlayerNo player, Tick from) {
    apart_from_[player.row()] = std::min(apart_from_[player.row()], from);
    if (SwitchOn(TestSwitch::kDroppedMarkKept)) {
        return;
    }
    if (first_desync_ && first_desync_->from == player && first_desync_->frame >= from) {
        first_desync_.reset();
    }
    asked_ = asked_ >= from ? Tick{-1} : asked_;
}

// This copy decides the player gone: at rest from the first frame of its this copy lacks through this copy's next own frame,
// which carries its out (left when its Leave was heard, else dropped); the gone word to any other copy in.
void Lockstep::Drop(PlayerNo player, long long silent_ms, std::optional<OutWhy> named, Tick lacks) {
    const std::optional<PlayerNo> first = OwnFirst();
    Departure                    &gone = departed_[player.row()];
    if (!first || (gone.out >= next_ && gone.decided)) {
        return;
    }
    const Tick        out = std::max(own_last_[first->row()] + 1, next_ + delay());
    const Tick        from = HeldThrough(player) + 1;
    const Slot       *before = from - 1 >= next_ ? Held(from - 1, player) : nullptr;
    const FrameInput  rest = AtRest(before != nullptr ? before->input : last_[player.row()]);
    for (Tick frame = from; frame <= out && frame < next_ + kKept; ++frame) {
        SlotOf(frame, player) = Slot{frame, true, rest, {}};
    }
    gone.out = out;
    gone.decided = true;
    gone.lacks = std::min(silence_[player.row()].from >= 0 ? silence_[player.row()].from : from, out + 1);
    // Its copy's world is not the group's from the first frame it was not there for, whatever it says till its cut's word is heard: a total of its
    // own, come first, was judged a desync, and it was put out again just as it was back (twin dropped-totals-judged). A held copy that
    // answered plays the group's frames, so its totals of those go on being compared. The gone word tells the others (OnGone).
    if (!SwitchOn(TestSwitch::kDroppedTotalsJudged)) {
        const bool played = silence_[player.row()].from < 0 || (silence_[player.row()].answered && !SwitchOn(TestSwitch::kAnsweredTotalsSkipped));
        SetApart(player, std::min(played ? from : gone.lacks, out + 1));
    }
    // (a close word wins over the silence rule; a copy that went on alone and then fell silent is dropped: a parted out is its own,
    // s7-leave-release, or of one taken in that went on before it heard of it, JudgeNotComing)
    const OutWhy heard = gone.leave >= 0 ? OutOfLeave(gone.leave_why) : OutWhy::kDropped;
    const OutWhy why = named.value_or(heard == OutWhy::kParted ? OutWhy::kDropped : heard);
    gone.left = SaidQuit(why);
    gone.why = why; // (its gone word says a parting: GoneWord::parted)
    gone.silent_ms = silent_ms;
    silence_said_[player.row()] = true;
    decided_.push_back(Make(OutCommand{player, why, lacks}));
    Tell("row: link silent player=" + std::to_string(player.number()) + " ms=" + std::to_string(silent_ms) + " gone=1 next=" +
         std::to_string(next_) + " out=" + std::to_string(out) + " why=" + OutWhyName(why));
    // (the why decided above, and the probes this copy's lockstep sent in all: before, "N probes unanswered" read as this quiet's, and a
    // parting by a gone word, named kParted with no Leave heard, read "dropped": job 14568's frame 1502)
    coop::LogLine("session: lockstep: frame %lld: player %d's copy silent %lld ms (%lld probes sent by this copy in all): named gone (%s): at rest from "
                  "frame %lld, out by this copy's word on frame %lld\n",
                  static_cast<long long>(next_), player.number(), silent_ms, counts_.probes, OutWhyName(why),
                  static_cast<long long>(from), static_cast<long long>(out));
    SendGone(player);
}

void Lockstep::OnGone(const wire::Datagram &datagram) {
    wire::Reader                  reader = datagram.payload("gone word");
    const std::optional<GoneWord> word = ReadGoneWord(reader);
    const PlayerNo                from = *datagram.header().from;
    // (its own player's frames: only a leader's that goes out to catch up, lockstep_verdict.ipp)
    if (!word || (word->player == from && members_.Now().leader != from) || !(settings_.session.Has(word->player))) {
        ++counts_.refused;
        return;
    }
    ++counts_.gones;
    if (cut_.off && settings_.own.Has(word->player)) {
        return; // (a group of its own already)
    }
    if (settings_.own.Has(word->player) && LeadsHere() && word->counts >= 0 && word->counts < LastIn(from) && !SwitchOn(TestSwitch::kCutWordUnnamed)) {
        Tell("row: link gone old player=" + std::to_string(word->player.number()) + " from=" + std::to_string(from.number()) + " counts=" +
             std::to_string(word->counts) + " in=" + std::to_string(LastIn(from)) + " next=" + std::to_string(next_));
        return; // (a cut from before that copy's last In: it is back since, or on its way; parted by it, it was apart anew just after)
    }
    if (settings_.own.Has(word->player) && LeadsHere()) {
        // This copy plays the group's leader (at the time: s7-join-edges, B4; before, the session's first player, which a group
        // led by another after a handover let void the leader's own verdict and split the session): the copy that named one of
        // its players gone went apart (it waited for this copy past the gone rule), and comes back to this one (link). Its world
        // is not the group's from the first frame of this player's its word gives otherwise than this copy did: its totals from
        // there are not compared, its players named gone.
        Tick apart = word->out + 1;
        for (std::size_t i = 0; i < word->inputs.size(); ++i) {
            const Tick  frame = word->first + static_cast<Tick>(i);
            const Slot *mine = Held(frame, word->player);
            if (mine == nullptr || !(mine->input == word->inputs[i])) {
                apart = frame;
                break;
            }
        }
        const wire::PlayerSet copy = ctl_.CopyOf(from); // (its players, and nobody else this copy reaches by the same link)
        bool                  said = false;
        for (PlayerNo player : AllPlayers()) {
            if (!copy.Has(player)) {
                continue;
            }
            said = said || apart < apart_from_[player.row()];
            SetApart(player, apart);
            // (s9-drop-kept; DC1 coop_worlds.cpp DropApart: a drop is a split in place on both sides) That copy was cut off from this group at
            // the frame after its out: its players part in place, out as parted, and what this group did from that frame is told them. One
            // parted already by a door while held is told the first of its frames this group lacked.
            if (const Departure &gone = departed_[player.row()]; InNow().Has(player) && gone.out < 0) {
                silence_said_[player.row()] = true;
                Drop(player, 0, SwitchOn(TestSwitch::kCutOneSided) ? std::nullopt : std::optional(OutWhy::kParted), word->out + 1);
            } else if (PartsAfter(player, word->out + 1); gone.why == OutWhy::kParted && gone.lacks >= 0) {
                SendGoneWord(player, wire::PlayerSet::Of(player), gone.out);
            }
        }
        if (said) {
            Tell("row: link gone void player=" + std::to_string(word->player.number()) + " from=" + std::to_string(from.number()) + " apart=" +
                 std::to_string(apart) + " next=" + std::to_string(next_));
            coop::LogLine("session: lockstep: player %d's copy named this copy's player %d gone from frame %lld: void (this copy plays "
                          "the group's leader); that copy is apart from frame %lld\n",
                          from.number(), word->player.number(), static_cast<long long>(word->out), static_cast<long long>(apart));
        }
        return;
    }
    if (settings_.own.Has(word->player) && word->out < settings_.own_from) {
        return; // (its own player named gone before its own input counts: the log's past, a copy that comes back)
    }
    if (settings_.own.Has(word->player)) { // named gone while it lives (stalled past the rule): it goes on alone
        Cut("player " + std::to_string(from.number()) + "'s copy named this copy's player " + std::to_string(word->player.number()) +
                " gone from frame " + std::to_string(word->out),
            next_, word->lacks >= 0 ? std::optional(word->lacks) : std::nullopt, ApartBy(*word));
        return;
    }
    // The decider's word holds for the gone player's frames: every copy takes them as it does (one copy decides).
    for (std::size_t i = 0; i < word->inputs.size(); ++i) {
        const Tick frame = word->first + static_cast<Tick>(i);
        if (frame >= next_ && frame < next_ + kKept) {
            SlotOf(frame, word->player) = Slot{frame, true, word->inputs[i], word->commands[i]};
        }
    }
    Departure &gone = departed_[word->player.row()];
    // Its copy's totals from the decider's bound on are no comparison here either (twin gone-totals-compared). Not by a word older than its In:
    // `taken` is new then.
    if (word->apart >= 0 && (word->out >= next_ || gone.taken == word->out) && !SwitchOn(TestSwitch::kGoneTotalsCompared)) {
        SetApart(word->player, word->apart);
    }
    if (gone.out < word->out && word->out >= next_) { // (a frame taken already: its out with it, and maybe its In again since)
        gone.out = word->out;
        gone.decided = false;
        Tell("row: link gone heard player=" + std::to_string(word->player.number()) + " out=" + std::to_string(word->out) + " from=" +
             std::to_string(from.number()));
    }
}

std::optional<std::uint64_t> Lockstep::TotalOf(Tick frame) const {
    const Kept &kept = kept_[static_cast<std::size_t>(frame % kKept)];
    if (kept.frame != frame || kept.parts.empty()) {
        return std::nullopt;
    }
    return kept.total;
}
