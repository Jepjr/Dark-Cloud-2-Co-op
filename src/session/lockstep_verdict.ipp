// lockstep_verdict.ipp: the lockstep: the sums compared, the leader's verdict and the copy that differs out to catch up (part of
// lockstep.cpp, included in place: no unit of its own). Jep, 2026-12-15. DC1's (netplay_checksum.cpp SumsHeard, SayVerdict,
// CatchUpOne, LeadOut, Judge; DCO-899, design-principles B6): the group's leader's copy weighs each copy's sum of a frame once,
// when every copy's is in, or kVerdictFrames later by the ones heard; the most common sum is the group's, a tie (two copies) the
// leader's side; a copy that differs is out by the leader's command at one frame on every copy, not gone (its seat, hero and bag
// its own), goes apart where it stands and comes back by the one way in (link RejoinAsk). The others play on.

void Lockstep::Compare(Kept &kept, PlayerNo copy) {
    if (kept.parts.empty() || !kept.theirs_has[copy.row()] || kept.compared[copy.row()] || kept.frame >= apart_from_[copy.row()] ||
        kept.frame <= in_again_[copy.row()]) {
        return; // (gone to another place in that frame: a total of it heard before is no comparison either; nor one of its world before its In, come late)
    }
    kept.compared[copy.row()] = true;
    const bool equal = kept.theirs[copy.row()] == kept.total;
    ++(equal ? counts_.checked : counts_.differ);
    if (!equal && counts_.differ <= 3) {
        coop::LogLine("session: lockstep: frame %lld: player %d's copy's sum %016llx, this copy's %016llx\n",
                      static_cast<long long>(kept.frame), copy.number(), static_cast<unsigned long long>(kept.theirs[copy.row()]),
                      static_cast<unsigned long long>(kept.total));
    }
    if (!equal && !SwitchOn(TestSwitch::kSumsTotalOnly) && kept.frame > repaired_ && (!first_desync_ || kept.frame < first_desync_->frame)) {
        Ask(copy, kept.frame);
    }
    Weigh(kept.frame, false);
    Weigh(kept.frame - kVerdictFrames, true);
}

// A frame's verdict, the leader's: once every copy's sum of it is in, or (`late`) by the ones heard. Weighed only of a copy whose
// own input counted at that frame (one named out is not till it is back: DC1's g_catching, DCO-733), by the table of that frame,
// its leader's alone (DC1: a frame another led is not judged by the one that leads now).
void Lockstep::Weigh(Tick frame, bool late) {
    Kept *const kept = frame >= 0 ? &kept_[static_cast<std::size_t>(frame % kKept)] : nullptr;
    const std::optional<Group> at = members_.At(frame);
    if (kept == nullptr || kept->frame != frame || kept->parts.empty() || kept->judged || lead_out_ || !at || !at->leader ||
        !settings_.own.Has(*at->leader) || !LeadsHere() || !settings_.repairs || SwitchOn(TestSwitch::kDesyncPlaysOn)) {
        return;
    }
    std::vector<PlayerNo> differ; // (the player that speaks for each copy whose sum is not this copy's)
    wire::PlayerSet       waiting;
    int                   agree = 1, copies = 1, most = 0;
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player) || !Counted(at, player, frame) || frame <= catch_out_[player.row()]) {
            continue;
        }
        if (departed_[player.row()].decided && SwitchOn(TestSwitch::kDroppedNoVote)) {
            continue; // (the twin: a copy named out votes no more on a frame it was in)
        }
        if (!kept->said.Has(player)) {
            waiting = waiting.With(wire::PlayerSet::Of(player));
        } else if (kept->theirs_has[player.row()]) {
            ++copies;
            if (kept->theirs[player.row()] == kept->total) {
                ++agree;
            } else {
                differ.push_back(player);
            }
        }
    }
    if (differ.empty() || (!waiting.empty() && !late)) {
        return;
    }
    for (PlayerNo one : differ) {
        most = std::max(most, static_cast<int>(std::count_if(differ.begin(), differ.end(), [&](PlayerNo each) {
                            return kept->theirs[each.row()] == kept->theirs[one.row()];
                        })));
    }
    kept->judged = true;
    const bool minority = most > agree;
    Tell("row: link verdict frame=" + std::to_string(frame) + " next=" + std::to_string(next_) + " agree=" + std::to_string(agree) + " of=" +
         std::to_string(copies) + " minority=" + (minority ? "1" : "0"));
    coop::LogLine("session: lockstep: frame %lld: the copies differ: %d of %d agree with the leader's%s (sums not in yet: %02x)\n",
                  static_cast<long long>(frame), agree, copies,
                  minority ? ": the leader in the minority" : most == agree ? ": a tie, the leader's side" : "", static_cast<unsigned>(waiting.bits()));
    if (minority) { // DC1's LeadOut: the leader leaves its group where it stands and catches up as an arriver; the lowest left leads
        lead_out_ = true;
        ComersOut();
        for (PlayerNo player : AllPlayers()) {
            if (settings_.own.Has(player)) {
                CatchUpOut(player, frame);
            }
        }
        return;
    }
    for (PlayerNo speaker : differ) { // every player of its copy, once till it is back
        const wire::PlayerSet copy = ctl_.CopyOf(speaker);
        for (PlayerNo player : AllPlayers()) {
            if (departed_[player.row()].decided && !SwitchOn(TestSwitch::kDroppedOutAgain)) {
                continue; // (named out already: its sum counts, as DC1's roster of the tick has it, but it is not put out a second time)
            }
            if (player == speaker || (copy.Has(player) && at->in.Has(player))) {
                CatchUpOut(player, frame);
            }
        }
    }
}

// The leader's word that a player's copy catches up: its out rides this copy's next own frame (Input).
void Lockstep::CatchUpOut(PlayerNo player, Tick frame) {
    catch_out_[player.row()] = std::numeric_limits<Tick>::max();
    decided_.push_back(Make(OutCommand{player, OutWhy::kCatchUp}));
    Tell("row: link catch up player=" + std::to_string(player.number()) + " frame=" + std::to_string(frame) + " next=" + std::to_string(next_) +
         " own=" + (settings_.own.Has(player) ? "1" : "0"));
    coop::LogLine("session: lockstep: frame %lld: player %d's copy differs at frame %lld: it alone catches up, the others play on\n",
                  static_cast<long long>(next_), player.number(), static_cast<long long>(frame));
}

// A catch-up's out this copy said, as the member table took it at `frame` (or refused it: weighed again). A copy that is out sends
// its old group nothing more and that group takes its frames to its out, so the gone word gives them to a copy that may lack one.
void Lockstep::CatchUpTaken(PlayerNo player, Tick frame, bool taken) {
    if (!taken) {
        catch_out_[player.row()] = frame;
        lead_out_ = false;
        return;
    }
    if (!settings_.own.Has(player)) {
        SendGone(player);
        return;
    }
    if (cut_.off) {
        return; // (its copy's first player's did it)
    }
    for (PlayerNo own : AllPlayers()) { // the leader in the minority: its own
        if (settings_.own.Has(own)) {
            departed_[own.row()].out = frame;
            SendGone(own);
            departed_[own.row()] = Departure{};
            catch_out_[own.row()] = -1;
        }
    }
    lead_out_ = false;
    Cut("this copy, its group's leader, differs from most of it: out at frame " + std::to_string(frame) + " to catch up as an arriver", frame + 1, frame + 1);
    cut_.stale = true;
}
