// lockstep_cut.ipp: a copy cut off from its group, and which of its frames that group lacks (part of lockstep.cpp, included in place: no
// unit of its own). Jep, 2026-12-17.
// This copy was named gone by another copy while it lives: it is no longer in that group's step, so it plays on as a group of
// its own players from `from` (G1); its way back is the one way in (stage 8). Nothing of the old group is read or waited for.
// lacks: the first frame of its players' that group has not, where its word says it; else from what its leader said last it holds to
// the newest this copy gave (CutAt).
void Lockstep::Cut(const std::string &why, Tick from, std::optional<Tick> lacks, std::optional<Tick> apart) {
    if (cut_.off) {
        return;
    }
    const std::optional<Group> group = members_.At(next_);
    // (cut from its company before the first group's word of it was in: that it was named gone there is kept, so its way back is a rejoin still. The frames
    // that group lacks are not: one range can be settled, the newest; what the link set aside for the first it lets go: TellSinceCut)
    const bool dropped = cut_.company && cut_.dropped;
    cut_ = CutFrames{.off = true, .own = from, .apart = from, .lacks_from = lacks.value_or(from), .lacks_to = lacks.value_or(from), .leader = group ? group->leader : std::nullopt, .session = settings_.session};
    cut_.in = group ? group->in : wire::PlayerSet{};
    cut_.catch_up = lacks.has_value();
    cut_.dropped = dropped;
    if (const std::optional<PlayerNo> first = OwnFirst()) { // (cut in its replay: the In it came by, which the group's table there may not have yet)
        cut_.counts = std::max(settings_.own_from, group && group->in.Has(*first) ? group->pads_from[first->row()] : Tick{-1});
    }
    for (PlayerNo player : AllPlayers()) {
        if (lacks || !settings_.own.Has(player) || !group || !group->leader || settings_.own.Has(*group->leader)) {
            continue;
        }
        const Tick given = own_last_[player.row()] + 1; // (before own_from its frames are the group's log's: they have them)
        const Tick said = std::clamp(acked_[group->leader->row()][player.row()] + 1, std::min(settings_.own_from, given), given);
        cut_.lacks_from = std::min(cut_.lacks_from, said);
        cut_.lacks_to = std::max(cut_.lacks_to, given);
    }
    OwnGroup(from);
    // (cut in its replay: the frames of its own that the log gave are kept, but for who they take in or out: WithoutMembers. Those that come later: Put)
    for (PlayerNo player : AllPlayers()) {
        for (Tick frame = next_; settings_.own.Has(player) && frame < std::min(settings_.own_from, next_ + kKept); ++frame) {
            if (Held(frame, player) != nullptr) {
                SlotOf(frame, player).commands = WithoutMembers(SlotOf(frame, player).commands);
            }
        }
    }
    // (its old group apart, as a parting by a door has it: the session stays, an In of one of them ends the cut; lockstep_tick.ipp. Before,
    // the session became its own players, which no In undid: a cut copy asked by an arriver took it in and never read or said a frame
    // to it again, both copies waiting for each other's next frame for good: job 00639331415659060715-74648)
    away_ = away_.With(settings_.session.Without(settings_.own));
    OwnWorld(apart ? *apart : lacks.value_or(from)); // (the gone word's `apart`: past a hold it played as the group did)
    Tell("row: link cut next=" + std::to_string(next_) + " from=" + std::to_string(from) + " lacks=" +
         std::to_string(cut_.lacks_from) + ".." + std::to_string(cut_.lacks_to));
    coop::LogLine("session: lockstep: %s: this copy is cut off: its players a group of their own from frame %lld (G1); the way back "
                  "is the one way in\n",
                  why.c_str(), static_cast<long long>(from));
    EndOwnHolds("cut");
}

// A copy cut off took this player in, or a friend new in its seat: it is a host as any other from here, with company. Whom it was cut from stands on,
// till one of these: that group's leader is the one taken in, or nobody of that group is left outside (CutOver); a copy that led that group itself has no
// word of a leader's to wait for. Before, any In ended both: that group's word that it had named this copy gone was never heard, and neither
// asked the other (s9-drop-kept:93; twin cut-ends-any-in).
void Lockstep::CutMeets(PlayerNo took, Tick frame) {
    const bool leads = cut_.leader == took;
    cut_.in = cut_.in.Without(wire::PlayerSet::Of(took)); // (it is out of that group: here, or a new player in its seat)
    cut_.gone = cut_.gone.Without(wire::PlayerSet::Of(took));
    cut_.off = cut_.lost = cut_.restarted = cut_.catch_up = false;
    cut_.company = true;
    if (leads || CutOver() || SwitchOn(TestSwitch::kCutEndsAnyIn)) {
        cut_ = CutFrames{};
        Tell("row: link cut ended player=" + std::to_string(took.number()) + " frame=" + std::to_string(frame));
        coop::LogLine("session: lockstep: frame %lld: player %d taken in by this copy's group: its cut is over\n", static_cast<long long>(frame), took.number());
        return;
    }
    Tell("row: link cut company player=" + std::to_string(took.number()) + " frame=" + std::to_string(frame) + " leader=" + std::to_string(cut_.leader->number()));
    coop::LogLine("session: lockstep: frame %lld: player %d taken in by this copy's group: cut off no more, and player %d's group, which it was cut from, may still "
                  "say what it did with this copy\n",
                  static_cast<long long>(frame), took.number(), cut_.leader->number());
}

wire::PlayerSet Lockstep::StepsWith() const {
    return SwitchOn(TestSwitch::kStepsWithCut) ? Company() : InNow();
}

wire::PlayerSet Lockstep::Company() const {
    return CutFrom() ? InNow() : wire::PlayerSet{};
}

// Nobody is left outside this copy's group of the one it was cut from (each in it, quit, or another in its seat since), or that one's leader is in it.
bool Lockstep::CutOver() const {
    if (!cut_.leader || settings_.own.Has(*cut_.leader) || InNow().Has(*cut_.leader)) {
        return true;
    }
    for (PlayerNo player : AllPlayers()) {
        if (cut_.in.Has(player) && !settings_.own.Has(player) && !InNow().Has(player) && !Quit(player)) {
            return false;
        }
    }
    return true;
}

// A copy that was cut off and came to another player as the arriver: its lockstep is new, whom it was cut from is not. In this lockstep's frames from here.
// Not one that came back to it: that group's leader then is in the one it comes to; or it is that very group, led by another since, for its old leader quit or
// is out of it: one of it takes this copy in and was not cut from that leader itself (OfferHead::cut_from; twin home-unknown). Taken in by another,
// it has all that still: that group names it gone or did, and never comes to meet it (twin dropped-forgotten). One of that old group may be who takes it in,
// cut off as it was: no return either (twin mate-ends-cut).
void Lockstep::CutGoesOn() {
    const CutFrames &was = settings_.cut;
    const wire::PlayerSet here = InNow().With(settings_.with).Without(settings_.own);
    const bool            rejoins = was.dropped || was.lost || was.catch_up;
    const bool            home = was.leader && !settings_.giver_cut.Has(*was.leader) && !here.Only(was.in).empty() && !SwitchOn(TestSwitch::kHomeUnknown);
    const bool            back = (was.leader && here.Has(*was.leader)) || home || (rejoins && !here.Only(was.in).empty() && SwitchOn(TestSwitch::kMateEndsCut));
    if (!(was.off || was.company) || was.restarted || back || (rejoins && SwitchOn(TestSwitch::kDroppedForgotten)) || SwitchOn(TestSwitch::kCutEndsAnyIn)) {
        return;
    }
    cut_ = CutFrames{false, next_, next_, next_, next_, was.leader, was.session};
    cut_.in = was.in.Without(here);
    cut_.heard = was.heard;
    cut_.dropped = rejoins;
    cut_.gone = was.gone.Only(cut_.in); // (gone from here yet: nobody to ask till it is heard again)
    for (PlayerNo player : AllPlayers()) {
        cut_.from[player.row()] = was.from[player.row()];
        cut_.from[player.row()].at = next_;
    }
    cut_.company = true;
    if (CutOver()) {
        cut_ = CutFrames{};
        return;
    }
    Tell("row: link cut goes on leader=" + std::to_string(cut_.leader->number()) + " next=" + std::to_string(next_));
}

// What a cut copy still takes of its old group's hold and gone words: which frame of its players' that group lacks first.
void Lockstep::HeardCutOff(const wire::Datagram &datagram) {
    wire::Reader        reader = datagram.payload("hold or gone word, cut off");
    std::optional<Tick> lacks, apart;
    if (datagram.header().kind == wire::Kind::kSilenceHold) {
        ++counts_.silence_words;
        if (const std::optional<SilenceWord> word = ReadSilenceWord(reader); word && !word->answer && settings_.own.Has(word->player)) {
            lacks = word->from;
        }
    } else {
        ++counts_.gones;
        if (const std::optional<GoneWord> word = ReadGoneWord(reader); word && settings_.own.Has(word->player)) {
            lacks = word->lacks >= 0 ? std::optional(word->lacks) : std::nullopt;
            apart = ApartBy(*word);
            cut_.past_gone = cut_.past_gone || !word->parted;
            if (!word->parted && !std::exchange(cut_.dropped, true)) { // (past its hold: named gone there, the way back a rejoin)
                Tell("row: link cut dropped next=" + std::to_string(next_));
            }
            // (out as parted there after all, its leader's game stood still past this copy's rule: it goes on so, and they meet)
            // (Not with company: its group has that leader as gone, so nobody there would meet it, and its own ask is the one way back; twin company-parted-stays)
            if (word->parted && (!cut_.company || SwitchOn(TestSwitch::kCompanyPartedStays)) && !SwitchOn(TestSwitch::kDroppedStaysGone)) {
                cut_.dropped = false; // (... or named gone there first: this copy's own word turned that into a parting, PartsAfter)
            }
            if (word->parted && cut_.lost && !SwitchOn(TestSwitch::kCutLostStays)) {
                cut_.lost = false;
                Tell("row: link cut lost no more next=" + std::to_string(next_));
            }
        }
    }
    cut_.heard = true;
    if (lacks) {
        HeardLacks(*lacks, *datagram.header().from, apart.value_or(*lacks));
    }
}

// A cut copy tells its old group's leader's copy, on the channel that says it until it is answered: its leader's player is gone from here after
// frame `from` - 1, so `from` is the first of that group's frames it lacks (DC1 coop_worlds.cpp DropApart: both sides of a drop count each other
// apart). That copy parts this one's players in place on it (OnGone) and tells them its world from `from`. Said only by a cut this copy took
// while that group held its players, undecided there (its leader silent, or a hold it is past): a cut that group decided (an out taken, a
// gone word, a catch-up) is no news there, and its word, said until answered, could come after this copy is in again and part it anew.
void Lockstep::SayCut(Tick from) {
    const std::optional<PlayerNo> leader = cut_.leader;
    if (!leader || settings_.own.Has(*leader) || SwitchOn(TestSwitch::kCutOneSided)) {
        return;
    }
    // Parted in place by this word, no rejoin: its ask waits till the word is answered (link Apart). Asked at once, it was in again and
    // then parted by the word, each copy waiting for the other for good (s14-three-copies; twin cut-asks-early).
    cut_.catch_up = cut_.catch_up && SwitchOn(TestSwitch::kCutAsksEarly);
    GoneWord word{*leader};
    word.out = word.first = std::max(from - 1, Tick{0});
    word.lacks = word.out + 1;
    word.counts = cut_.counts;
    if (const Slot *slot = Held(word.out, *leader); slot != nullptr) {
        word.inputs.push_back(slot->input);
        word.commands.push_back(slot->commands);
    }
    unsigned char buffer[kCtlWordMost];
    wire::Writer  w(buffer);
    WriteGoneWord(w, word);
    ctl_.Say(wire::PlayerSet::Of(*leader), wire::Kind::kGone, w);
    Tell("row: link cut said leader=" + std::to_string(leader->number()) + " lacks=" + std::to_string(word.lacks));
}

// Whether what this group did from `lacks` on cannot be told one player alone any more: PartsAfter says why.
bool Lockstep::ToldAlready(Tick lacks) const {
    bool told = lacks <= told_through_;
    for (PlayerNo came : AllPlayers()) {
        told = told || (InNow().Has(came) && members_.Now().pads_from[came.row()] > lacks);
    }
    return told && !SwitchOn(TestSwitch::kLatePartsTold);
}

// One this copy named gone lives: its copy was cut off and went on alone past the gone rule, and says so now that the link is back. It parts in place
// after all, as one whose word came in time does (OnGone): a second out, as parted, from the first of this group's frames its copy lacks. As dropped
// it was told nothing of what this group did, and came back to it in a world of its own (s14-named-gone; twin dropped-stays-gone). DC1's answer: a drop
// is a split in place however long it lasts, and the relink a merge (coop_worlds.cpp DropApart).
void Lockstep::PartsAfter(PlayerNo player, Tick lacks) {
    Departure &gone = departed_[player.row()];
    if (gone.why != OutWhy::kDropped || gone.left || !(gone.decided || gone.taken >= 0) || SwitchOn(TestSwitch::kDroppedStaysGone)) {
        return;
    }
    // Not where those frames cannot be told it alone: what was found in them was told another player already, under numbers of its own, or a copy came
    // since that has none of them. Told anew, a kill counted twice for the third (measured: 9 or 12 for 6), and this one waited for a number that
    // never comes. It stays gone then, as before, its way back a rejoin: a bound, no mend (ledger; twin late-parts-told).
    if (ToldAlready(lacks)) {
        Tell("row: link gone stays player=" + std::to_string(player.number()) + " lacks=" + std::to_string(lacks) + " told=" + std::to_string(told_through_) + " next=" + std::to_string(next_));
        return;
    }
    gone.why = OutWhy::kParted; // (gone.lacks stays: the first of its own frames this group lacks)
    // (heard before that first out rode any frame: it is this out. Both on one frame, the second was refused, its player still in, and this group had it
    // as dropped while its copy was told that it parted)
    const auto waits = std::ranges::find_if(decided_, [&](const Command &command) { return AsOut(command)->player == player; });
    if (waits != decided_.end()) {
        *waits = Make(OutCommand{player, OutWhy::kParted, lacks});
    } else {
        decided_.push_back(Make(OutCommand{player, OutWhy::kParted, lacks}));
    }
    Tell("row: link gone parts player=" + std::to_string(player.number()) + " lacks=" + std::to_string(lacks) + " next=" + std::to_string(next_));
}

// An out by its leader's word or the silence rule here, or a command that is to ride or rides, in any frame held from the next on. A copy served
// before its own out is taken got the state from before that frame and took the out itself, with none of the looks its group told the parting
// from (kept_looks.hpp): the tables of words had differed, and it was out and in once more (twin offer-before-out). And one that let an offer go
// before that offer's In was taken got a second one that named another frame than the In the group goes by, and its own In was refused, its
// player in already (twin offer-over-in).
bool Lockstep::Decided(PlayerNo player) const {
    const bool outs = !SwitchOn(TestSwitch::kOfferBeforeOut), ins = !SwitchOn(TestSwitch::kOfferOverIn);
    const auto of = [&](const Command &command) {
        const std::optional<OutCommand> out = AsOut(command);
        const std::optional<InCommand>  in = AsIn(command);
        return (outs && out && out->player == player) || (ins && in && in->player == player);
    };
    const auto among = [&](const std::vector<Command> &commands) { return std::any_of(commands.begin(), commands.end(), of); };
    bool       decided = (outs && departed_[player.row()].out >= next_) || among(decided_);
    for (PlayerNo sayer : AllPlayers()) {
        for (Tick frame = next_; const Slot *slot = Held(frame, sayer); ++frame) {
            decided = decided || among(slot->commands);
        }
        decided = decided || std::any_of(carried_[sayer.row()].begin(), carried_[sayer.row()].end(), among);
    }
    return decided;
}
bool Lockstep::Serves(PlayerNo player) {
    AskedBack(player);
    return !Decided(player);
}

wire::PlayerSet Lockstep::CutOutside() const {
    wire::PlayerSet outside;
    for (PlayerNo player : AllPlayers()) {
        outside = CutFrom() && cut_.in.Has(player) && !settings_.own.Has(player) && !InNow().Has(player) && !Quit(player) ? outside.With(wire::PlayerSet::Of(player)) : outside;
    }
    return outside;
}

bool Lockstep::Lost(PlayerNo player) const {
    return cut_.gone.Has(player) && !Quit(player);
}

// A player in no group with this copy may have nothing to say to it for minutes (it plays on in another place), and what its copy says to others is not
// heard here behind the host. So its copy is asked while it is quiet (C6: ask before deciding), and its reader thread answers, in a load too: quiet past the
// gone rule's time is then a copy that is gone (Silent), never one that had nothing to say. A member's is asked by its own rule (Judge). Twin quiet-unasked.
void Lockstep::AskQuiet() {
    const long long now = NowMs();
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player) || !settings_.session.Has(player) || InNow().Has(player) || Quit(player) || (!CutFrom() && SwitchOn(TestSwitch::kQuietUnasked))) {
            continue;
        }
        // (its game's own word: a hung one's reader thread may talk all the while, in answers to an arriver's asks)
        const std::optional<transport::LinkStatus> link = ctl_.StatusTo(player);
        if (const std::optional<long long> quiet = Quiet(player, now); quiet && (*quiet >= kQuietMs || now - link->last_game_ms >= kQuietMs) && now - quiet_asked_ms_[player.row()] >= kQuietMs) {
            quiet_asked_ms_[player.row()] = now;
            counts_.probes += ctl_.ProbeTo(player, ++probe_nonce_) == transport::Sent::kSent ? 1 : 0;
        }
    }
}

// The gone rule from a cut copy's side: a player's copy heard by nothing for kHoldMost frames of this one's, as long as that group holds a silent
// player before it names it gone (Drop): it is gone from here too (DC1 netplay_link.cpp SilentHostGoneNotice: "has left"). Counted from the cut till
// a word of its group is here (a copy cut in its replay hears none though its link talks: it asks anew by this rule), then from the last its copy
// was heard: it may die all the same (twin cut-heard-once: that word ended the count for good). It is asked while it is quiet: AskQuiet.
void Lockstep::CutLost() { // (its probes: AskQuiet)
    if (!CutFrom() || cut_.lost || (cut_.heard && SwitchOn(TestSwitch::kCutHeardOnce))) {
        return;
    }
    bool all = true;
    for (PlayerNo player : AllPlayers()) {
        if (settings_.own.Has(player) || !cut_.session.Has(player) || Quit(player) || (cut_.company && !(cut_.in.Has(player) && !InNow().Has(player)))) {
            continue; // (with company: those of the old group still outside alone)
        }
        CutFrames::Heard           &from = cut_.from[player.row()];
        const long long             count = ctl_.StatusTo(player).value_or(transport::LinkStatus{}).heard;
        if (count == 0 && !SwitchOn(TestSwitch::kGoneMarkKept)) {
            continue; // (a seat nobody came to yet: nobody there to be gone)
        }
        if (from.count != count) {
            from.at = from.count < 0 ? cut_.own : next_; // (the first look: the cut's own frame)
            from.count = count;
            if (cut_.heard && cut_.gone.Has(player) && !SwitchOn(TestSwitch::kGoneMarkKept)) { // (its cable is back: to meet, as before)
                cut_.gone = cut_.gone.Without(wire::PlayerSet::Of(player));
                Tell("row: link cut back player=" + std::to_string(player.number()) + " next=" + std::to_string(next_));
            }
        }
        if (cut_.gone.Has(player)) {
            continue; // (asked on: only an answer tells that it is back)
        }
        const Tick since = cut_.heard || from.anew ? from.at : cut_.own;
        if (next_ - since <= kHoldMost) {
            all = false;
            continue;
        }
        cut_.gone = cut_.gone.With(wire::PlayerSet::Of(player));
        cut_.past_gone = true;
        Tell("row: link cut gone player=" + std::to_string(player.number()) + " next=" + std::to_string(next_) + " since=" + std::to_string(since));
        coop::LogLine("session: lockstep: frame %lld: nothing of player %d's copy, of the group this copy was cut off from, for %lld frames: gone\n",
                      static_cast<long long>(next_), player.number(), static_cast<long long>(kHoldMost));
    }
    // Nobody of it is left to meet: the way back a rejoin, as that group, which heard nothing of this copy either, names it gone too. Not once a word of
    // that group came: then its word says what it has this copy as (named gone: `dropped`), and out as parted in place it goes on so for good, however
    // long the link is out after. Rejoining alone, this copy asked it as it came to meet this one, and neither took the other in (twin cut-deaf-rejoins).
    if (all && cut_.off && !cut_.gone.empty() && (!cut_.heard || SwitchOn(TestSwitch::kCutDeafRejoins))) {
        cut_.lost = true;
        Tell("row: link cut lost next=" + std::to_string(next_));
    }
}

// The old group's leader's copy says the first frame of this copy's players' it has not: which of those the cut left open (CutAt).
void Lockstep::HeardLacks(Tick frame, PlayerNo from, Tick apart) {
    if (!cut_.leader || !ctl_.CopyOf(from).Has(*cut_.leader) || frame < cut_.lacks_from || frame > cut_.lacks_to ||
        cut_.lacks_from == cut_.lacks_to) {
        return;
    }
    cut_.lacks_from = cut_.lacks_to = frame;
    OwnWorld(apart);
    Tell("row: link cut lacks=" + std::to_string(frame) + " own=" + std::to_string(cut_.own) + " next=" + std::to_string(next_));
}

// Whether no copy of the session is left that could take this one in: every other player quit (its copy died and started anew, too), was put out, by whoever led
// then, as dropped or to catch up (its copy only asks, as this one would), or parted in place and is silent past the gone rule. Such a copy is a host again
// (DC1 netplay_link.cpp Close: left alone, it plays on and listens; coop_worlds.cpp ApplyLeadOut: a leader's order to leave does nothing once its link is down).
// One still in the group this copy is out of may serve it however long it is silent: that group goes on without it, and would never meet it.
// Nor does this copy's own gone rule say a word of it (Lost; lockstep_tick.ipp): what its group did with it stands. A cut whose leader restarted asks on: that player's new copy is who it waits for. A seat nobody came to yet is in the session too: never heard from.
bool Lockstep::NobodyServes() const {
    if (cut_.restarted || SwitchOn(TestSwitch::kOutvotedAsksOn)) {
        return false;
    }
    for (PlayerNo player : AllPlayers()) {
        const Departure &gone = departed_[player.row()];
        if (settings_.own.Has(player) || !settings_.session.Has(player) || Quit(player)) {
            continue;
        }
        const bool out = gone.decided || gone.taken >= 0;
        if (!out && !InNow().Has(player) && !cut_.in.Has(player) && !heard_from_[player.row()]) {
            continue; // (cut in its replay it heard no frame of those in its group yet: they are there all the same)
        }
        const bool asks = out && (gone.why == OutWhy::kDropped || gone.why == OutWhy::kCatchUp);
        const bool silent = out && gone.why == OutWhy::kParted && Silent(player);
        if (!asks && !silent) {
            return false;
        }
    }
    return true;
}

// A copy cut off whose way back is a rejoin: named gone by its old group, gone from here past the gone rule, or its leader's copy restarted
// (that group is gone with it: a new copy knows nothing of a meeting), or put out to catch up (its group counts it out, not parted, so
// neither side would ever meet the other; twin catch-up-meets). No longer once nobody is left that could serve it (NobodyServes): a host as any
// other, so a friend who comes is taken in. One cut off within the gone rule is parted in place, a group apart as
// any other: it offers, keeps anchors and meets as they do, and may be the one there first (s9-drop-kept). Nor once the copy whose restart it waits for
// comes by the lobby (leader_comes; link Link::newcomer): it has no game but the one it is given here (twin newcomer-cut-on).
bool Lockstep::RejoinsOnly(bool leader_comes, wire::PlayerSet there) const {
    if (cut_.restarted && leader_comes && !SwitchOn(TestSwitch::kNewcomerCutOn)) {
        return false;
    }
    if (cut_.company) {
        // (named gone there: that group will never come to meet it, so it asks, and takes nobody in meanwhile; but only while somebody of it is there to ask,
        // or its company would be led by a copy that serves nobody for good; and in one place alone, link RejoinsOnly)
        for (PlayerNo player : AllPlayers()) {
            if (cut_.dropped && (there.Has(player) || SwitchOn(TestSwitch::kCompanyAnywhere)) && cut_.in.Has(player) && !settings_.own.Has(player) && !InNow().Has(player) && !Quit(player) && !cut_.gone.Has(player) &&
                (!Silent(player) || SwitchOn(TestSwitch::kCompanyAsksHung))) { // (a hung game's program answers on, so `gone` never has it)
                return true;
            }
        }
        return false;
    }
    return cut_.off && !NobodyServes() && (cut_.dropped || cut_.lost || cut_.restarted || (cut_.catch_up && !SwitchOn(TestSwitch::kCatchUpMeets)));
}

// One of the group a copy with company was cut from asks this copy to be taken in: it is out of that group as this one is, or that group's leader itself, who
// comes with it. It serves nobody while it asks, so this copy waits for it no more, and serves it. Before, each asked the other for good (twin askers-asked).
void Lockstep::AskedBy(PlayerNo from) {
    if (!cut_.company || !cut_.dropped || !cut_.in.Has(from) || InNow().Has(from) || SwitchOn(TestSwitch::kAskersAsked)) {
        return;
    }
    cut_.in = cut_.leader == from ? wire::PlayerSet{} : cut_.in.Without(wire::PlayerSet::Of(from));
    Tell("row: link cut asked by=" + std::to_string(from.number()) + " left=" + std::to_string(cut_.in.bits()) + " next=" + std::to_string(next_));
    if (CutOver()) {
        cut_ = CutFrames{};
    }
}

// Those this copy asked say they leave (offer.hpp kGivenUp: their link closes): they quit, as their Leave says a frame or more later, or never, if that
// is lost. From the first of the two words on nobody waits for them. Before, the ask alone was given up, for as long as the link was open: a host
// again once the Leave came, this copy asked nobody ever after, not the friend back whom it came to meet (twin give-up-unread).
void Lockstep::HeardLeaves(wire::PlayerSet leaving) {
    for (PlayerNo player : AllPlayers()) {
        if (!leaving.Has(player) || settings_.own.Has(player) || InNow().Has(player) || departed_[player.row()].left || SwitchOn(TestSwitch::kGiveUpUnread)) {
            continue;
        }
        departed_[player.row()].left = true;
        cut_.restarted = cut_.restarted && cut_.leader != player; // (its new copy, which this one waited for)
        Tell("row: link leaves heard player=" + std::to_string(player.number()) + " next=" + std::to_string(next_));
    }
}

// Nothing heard of the player's copy past the gone rule's time: it serves nobody, and nobody meets it. So does one whose program answers while its game
// stands: a hang past the same time (twin hung-alive), a load past DC1's load wait (twin load-as-hang). It ends as that game goes on.
bool Lockstep::Silent(PlayerNo player) const {
    const std::optional<transport::LinkStatus> link = ctl_.StatusTo(player);
    if (QuietMs(player).value_or(0) > settings_.unheard_gone_ms) {
        return true;
    }
    if (!link || link->last_game_ms < 0 || SwitchOn(TestSwitch::kHungAlive)) {
        return false;
    }
    return NowMs() - link->last_game_ms > (link->loads && !SwitchOn(TestSwitch::kLoadAsHang) ? settings_.load_gone_ms : settings_.unheard_gone_ms);
}

// A cut copy hears a player who quit play again: a frame, or a word of its world, under its copy's new session. It is back with the group this copy is
// out of, or alone from there on, and may serve this one: no longer one that quit (twin back-still-quit: two hosts for good once the last of the others quit).
void Lockstep::HeardAgain(const transport::Received &received) {
    const wire::Header &h = received.datagram.header();
    Departure          &gone = departed_[h.from->row()];
    if (!CutFrom() || !gone.restarted || (h.kind != wire::Kind::kFrame && h.kind != wire::Kind::kWorldWords) || SwitchOn(TestSwitch::kBackStillQuit)) {
        return;
    }
    gone.left = gone.restarted = false;
    gone.leave = -1;
    cut_.gone = cut_.gone.Without(wire::PlayerSet::Of(*h.from)); // (nor one gone by its earlier copy's silence)
    cut_.from[h.from->row()] = CutFrames::Heard{.count = 0, .at = next_, .anew = true};
    Tell("row: link plays again player=" + std::to_string(h.from->number()) + " next=" + std::to_string(next_));
}

// A row's outvoted leader (testhooks lobby_row.cpp DC2_LOBBY_QUIT_FILE "outvoted"): two copies make no minority. Its own out to catch up, taken with the frame
// just stepped, as every other player has said it quits: the order went before their word came. False till then.
bool Lockstep::OutvotedForTest() {
    for (PlayerNo player : AllPlayers()) {
        if (!settings_.own.Has(player) && heard_from_[player.row()] && !Quit(player)) {
            return false;
        }
    }
    const std::optional<PlayerNo> own = OwnFirst();
    if (!own || !LeadsHere() || cut_.off || next_ == 0) {
        return false;
    }
    CatchUpTaken(*own, next_ - 1, true);
    return cut_.off;
}

// The cut copy's world and its old group's are apart from its first frame alone, or from the first of its frames that group lacks, if that is before it (it
// took those past its hold: that group has its players at rest there). From there neither copy's totals are the other's (Send; twins cut-totals-told,
// cut-past-totals-told), till one is in with the other.
void Lockstep::OwnWorld(Tick from) {
    cut_.apart = SwitchOn(TestSwitch::kCutPastTotalsTold) ? cut_.own : std::min(cut_.apart, from);
    for (PlayerNo player : AllPlayers()) {
        if (!settings_.own.Has(player) && !(cut_.company && InNow().Has(player)) && !SwitchOn(TestSwitch::kCutTotalsTold)) { // (its company's world is its own)
            SetApart(player, cut_.apart);
        }
    }
}

// This copy's players a group of their own from a frame: cut off, or gone to another place.
void Lockstep::OwnGroup(Tick from) {
    std::erase_if(decided_, [](const Command &command) { return AsOut(command)->why == OutWhy::kCatchUp; }); // (its old group's)
    lead_out_ = false;
    for (HoldSaid &said : hold_said_) {
        said = HoldSaid{}; // (its old leader's)
    }
    members_ = Members(settings_.own, from);
    // The others' frames held from there are their old group's. Kept, one was taken for that player's own once it was in again, and the
    // two copies stepped different inputs (OnFrame keeps the frame it has; twin cut-keeps-frames).
    for (PlayerNo player : AllPlayers()) {
        for (Tick frame = from; !settings_.own.Has(player) && !SwitchOn(TestSwitch::kCutKeepsFrames) && frame < next_ + kKept; ++frame) {
            if (Held(frame, player) != nullptr) {
                SlotOf(frame, player) = Slot{frame, false, {}, {}};
            }
        }
    }
}

Tick Lockstep::LastIn(PlayerNo player) const {
    const Group        &now = members_.Now();
    Tick                counts = now.in.Has(player) ? now.pads_from[player.row()] : -1;
    for (PlayerNo own : AllPlayers()) {
        for (Tick frame = next_; settings_.own.Has(own) && frame <= own_last_[own.row()]; ++frame) {
            const Slot *slot = Held(frame, own);
            for (const Command &command : slot != nullptr ? slot->commands : std::vector<Command>{}) {
                if (const std::optional<InCommand> in = AsIn(command); in && in->player == player) {
                    counts = std::max(counts, in->pads_from);
                }
            }
        }
    }
    return counts;
}

// A held copy's own hold ends (cut off, or its holder's out taken: lockstep.hpp, under the gone rule): its players at rest through
// the frame before its next own input's, so no frame of theirs is missing, their own input counting from there. Called within
// the frame `next_` (its wait or its take): this frame's own input (next_ + delay) came under the hold, so it is the hold's too;
// the next one is next_ + 1 + delay.
void Lockstep::EndOwnHolds(const char *why) {
    for (PlayerNo player : AllPlayers()) {
        const int    row = player.row();
        SilenceHold &hold = silence_[row];
        if (!settings_.own.Has(player) || hold.from < 0) {
            continue;
        }
        const Tick through = std::max(hold.through, next_ + delay());
        hold = SilenceHold{}; // (first: RestThrough goes on to `through` alone)
        RestThrough(player, through, AtRest(OwnLastInput(player)));
        released_[row] = std::max(released_[row], own_last_[row]);
        Tell("row: link silence own end player=" + std::to_string(player.number()) + " next=" + std::to_string(next_) + " through=" +
             std::to_string(own_last_[row]) + " why=" + why);
    }
}
