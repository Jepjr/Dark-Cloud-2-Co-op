// link_words.ipp: the world's words between groups apart, on the link (part of link.cpp, included in place: no unit of its
// own; s9-world-words, s9-words-kept). Jep, 2026-12-16. DC1's answer: coop_worlds.cpp's QueueProgress (its own copy's changes,
// found by comparing), kCmdProgress (put in by a copy of the hearing group, applied by all on one tick), and who keeps a word
// and how long: coop_items_tell.cpp (g_known, TellAll, Compare, ItemsJoinTake).
// Finding: while a player is apart from this copy's group, the record is compared after each step (sync-world Changes) by every
// copy of the group alike: the same words under the same numbers on the same frame (core words_had.hpp). Keeping: every copy keeps
// every word, found or heard, until each player has it in (session kept_words.hpp), over a return and a change of leader too.
// Saying: the copy that plays the group's leader tells each player apart what that player has not said is in, on the control
// words' channel (wire::Kind::kWorldWords). Hearing: a copy of the hearing group puts a kept word its group lacks into its input
// (kWorld), every copy puts it into the record on that frame (sync-world PutWords: twice is once), and then says so (kWorldHad).
// A town's things (sync-items; s9-items-by-id) go the same way, one to a command: in once they wait in the shared table.

constexpr int kWordsAFrame = 2;                   // commands of words a frame at most, so a full bag's take the world's input some 20 frames
constexpr std::size_t kCommandsAFrame = 8;        // (the words fill a frame to here and no further; its bound: session kFrameCommandsMost)
// A large thing's parts (core world_word.hpp; s9-photos-apart), beside those: as many as fit where nobody else's copy waits for the frames.
constexpr int kLargeAFrame = 4;
constexpr int kLargeBytes = 2 + static_cast<int>(session::kMaxCommandBytes); // ... one's bytes in a frame
constexpr int kFrameRoom = 900;                                             // ... what a frame message has for its players' frames, less a margin
constexpr int kInputRoom = 64;                                              // ... and a frame's own input in it
constexpr session::Tick kSlowWordsFrames = 15;    // the heroes' numbers said twice a second

// The players apart from this copy's group by a parting (they went to another place: G1; Lockstep::Part, s9-part-house): out as
// parted, as the group's own commands said it (the words table's `apart`: a copy that arrived since took none of those outs itself, its
// lockstep knows nothing of them), or, on a copy that went itself, everyone else: read from the one record (core apart.hpp). A copy cut off is parted from them in place (s9-drop-kept; DC1
// coop_worlds.cpp DropApart): what it does is told, and its return takes their world as a meeting does. The copies it lost hold its players in
// their own world, which is the one taken, so what they do is in it without a word.
wire::PlayerSet PartedFrom(const Link &l) {
    if (!l.lockstep) {
        return {};
    }
    wire::PlayerSet quit;
    for (PlayerNo player : AllPlayers()) {
        quit = l.lockstep->Quit(player) ? quit.With(wire::PlayerSet::Of(player)) : quit;
    }
    return session::ApartOf(sync::Had(), l.start.own, quit);
}

// A cut copy's parted, as its lockstep has the cut (the change's input, put in the record by FollowApart's cut step): every player of the
// session but its own and those who quit and were let go for it. Not from the quit's word on: the record was then without a player its group's
// leader had not named left yet, so nobody ever did (LeftElsewhere; s14-cut-then-quit). Who it tells and meets asks Quit itself (PartedFrom).
wire::PlayerSet CutParted(const Link &l) {
    wire::PlayerSet parted;
    for (PlayerNo player : AllPlayers()) {
        const bool named = l.lockstep->Quit(player) && !roster::In(player);
        if (l.start.session.Has(player) && !l.start.own.Has(player) && !named) {
            parted = parted.With(wire::PlayerSet::Of(player));
        }
    }
    return parted;
}

// The player of this copy that leads its group now, or nothing (nor in a frame it replays: who led then told its words then).
std::optional<PlayerNo> LeadsHere(const Link &l) {
    const bool                    leads = l.lockstep && !Replays(l, l.lockstep->Next() - 1);
    const std::optional<PlayerNo> leader = leads ? l.lockstep->members().Now().leader : std::nullopt;
    return leader && l.start.own.Has(*leader) ? leader : std::nullopt;
}

wire::PlayerSet PlayersOf(std::uint32_t bits) {
    return wire::PlayerSet::FromBits(bits).value_or(wire::PlayerSet());
}

// Whether finds are named as they are made, players apart or not (session KeptWords::ForMore): with three or more a find may have been told a third player
// before one cut off asks for it. With two, only while the other is apart.
bool NamesFinds(const Link &l) {
    return session::MoreThanTwo(l.start.session) || sync::Had().apart.Any();
}

// Whether the player comes to this group by a meeting, till its copy stands with it (session ComesByMeeting).
bool ComesByMeeting(const Link &l, PlayerNo player) {
    const session::Group group = l.lockstep->members().Now();
    return session::ComesByMeeting(sync::Had(), player, group.in.Has(player), group.pads_from[player.row()], l.lockstep->HeardNext(player));
}

// The players this copy steps frames with: its group's members at the frame but those apart already (one gone by a door is a member until
// its out is taken, some frames on), or its own alone where it is cut off.
wire::PlayerSet GroupAt(const Link &l, session::Tick frame) {
    if (l.lockstep->CutOff()) {
        return l.start.own;
    }
    const std::optional<session::Group> group = l.lockstep->members().At(frame);
    return (group ? *group : l.lockstep->members().Now()).in.Without(PlayersOf(sync::Had().apart.Parted()));
}

// The players of other copies in this copy's group.
wire::PlayerSet Elsewhere(const Link &l) {
    return GroupAt(l, l.lockstep->Next()).Without(l.start.own);
}

std::optional<PlayerNo> LowestOf(wire::PlayerSet set) {
    for (PlayerNo player : AllPlayers()) {
        if (set.Has(player)) {
            return player;
        }
    }
    return std::nullopt;
}

// A player's words found by this copy's group: in its record already, numbered on from `last` in the epoch, so many to a command,
// and kept by every copy of it.
void FindWords(Link &l, PlayerNo player, const std::vector<WorldWord> &words, std::uint32_t epoch, std::uint32_t last, wire::PlayerSet has) {
    for (std::size_t at = 0; at < words.size();) {
        session::WorldCommand some{player, epoch, ++last, 0, {}, {}};
        while (at < words.size() && some.count < kWorldWordsMost) {
            some.words[static_cast<std::size_t>(some.count++)] = words[at++];
        }
        some.more = at < words.size();
        l.words.said += some.count;
        l.words.kept.Found(some, has);
    }
}

// The towns' things the group found (sync-items things.hpp; s9-items-by-id), each a command of its own in the stream of the group's
// lowest player (any of its members would do: the group is in the table, so a copy that arrives numbers alike before it has a
// lockstep). Numbered as they are found, so none waits unsaid beside the table an arriver takes.
// has: who has them where that is not the group in the table yet (a parting in place, before its own frame: TellKeptFrom).
void NumberThings(Link &l, const sync::ThingsSaid &things, std::optional<wire::PlayerSet> has = std::nullopt) {
    WordsHad                     &had = sync::Had();
    const wire::PlayerSet         group = has.value_or(PlayersOf(had.group));
    const std::optional<PlayerNo> player = LowestOf(group);
    if ((!NamesFinds(l) && !has) || !player) {
        return; // (nobody is apart: everyone has them)
    }
    for (const WorldThing &thing : things) {
        const std::uint32_t epoch = LargeThing(thing.say) ? WordsHad::LargeEpoch(had.epoch) : had.epoch; // (no plain word waits behind its parts)
        const std::uint32_t number = had.NumberOf(*player, epoch) + 1;
        had.Put(*player, epoch, number);
        ++l.words.said;
        l.words.kept.Found(session::WorldCommand{*player, epoch, number, 0, {}, thing}, group);
    }
}

void          KeepLook(Link &l, sync::Changed changed, sync::ThingsSaid things, const WordsHad::Numbers &before); // (link_cut.ipp)
void          LookTogether(Link &l, bool slow);                                                                  // (link_cut.ipp)
double        MsSince(std::chrono::steady_clock::time_point from);                                               // (link_pages.ipp)
bool          Told(const Link &l, session::Tick step);                                                           // (link_cut.ipp)
void          WithoutDoubles(Link &l, session::Tick step, sync::Changed &changed);                         // (link_cut.ipp)
void          WithoutDoubles(Link &l, session::Tick step, sync::ThingsSaid &things);                       // (link_cut.ipp)
bool          FirstCut(const Link &l);                                                                           // (link_cut.ipp)
void          TellAside(Link &l);                                                                                // (link_cut.ipp)
void          TellSinceCut(Link &l);                                                                             // (link_cut.ipp)
void          TellKeptFrom(Link &l, session::Tick from, wire::PlayerSet group);                                  // (link_cut.ipp)
void          TellCut(Link &l, PlayerNo player, session::Tick from);                                              // (link_cut.ipp)
WordsHad::Numbers NumbersNow(bool large = false);                                                                // (link_cut.ipp)

// What changed in the towns and the parts held: looked at by every copy alike, players apart or not.
// open: with the Georama mode open too (a copy cut off goes back out of it).
void FindThings(Link &l, bool open = false) {
    sync::ThingsSaid things;
    open ? sync::LookThingsOpen(things) : sync::LookThings(things);
    const WordsHad::Numbers before = NumbersNow();
    KeepLook(l, {}, things, before);
    if (Told(l, l.words.kept_looks.step())) {
        WithoutDoubles(l, l.words.kept_looks.step(), things);
        NumberThings(l, things);
    }
}

// Words found, under their players' numbers: the world's under the group's leader, each member's own under that member (`group`'s alone), then what
// of the world's comes after those (Changed::after).
void NumberWords(Link &l, const sync::Changed &changed, wire::PlayerSet group) {
    WordsHad  &had = sync::Had();
    const auto find = [&](PlayerNo player, const std::vector<WorldWord> &words) {
        const std::uint32_t last = had.NumberOf(player, had.epoch);
        FindWords(l, player, words, had.epoch, last, group);
        for (std::size_t i = 0; i * static_cast<std::size_t>(kWorldWordsMost) < words.size(); ++i) {
            had.Put(player, had.epoch, last + static_cast<std::uint32_t>(i) + 1);
        }
    };
    if (const std::optional<PlayerNo> leader = l.lockstep->members().Now().leader; leader && !changed.world.empty()) {
        find(*leader, changed.world);
    }
    for (PlayerNo player : AllPlayers()) {
        if (group.Has(player) && !changed.own[player.row()].empty()) {
            find(player, changed.own[player.row()]);
        }
    }
    if (const std::optional<PlayerNo> leader = l.lockstep->members().Now().leader; leader && !changed.after.empty()) {
        find(*leader, changed.after);
    }
}

// What changed since the last look, found: the world's under the group's leader, each member's own under that member. By every
// copy of the group alike, so the table they are numbered in stays the same on each (where it stands too: state PlaceNow reads the
// step's own values alone).
void LookWords(Link &l, bool slow) {
    COOP_ZONE("link: looks said");
    if (!l.words.shadow) {
        LookTogether(l, slow);
        return;
    }
    const auto    from = std::chrono::steady_clock::now();
    sync::Changed changed;
    sync::Changes(*l.words.shadow, changed, slow, StandsNow(l));
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
    ++l.words.looks;
    l.words.look_us += us;
    l.words.look_us_most = std::max(l.words.look_us_most, us);
    if (changed.empty()) {
        return;
    }
    const WordsHad::Numbers before = NumbersNow();
    KeepLook(l, changed, {}, before);
    if (Told(l, l.words.kept_looks.step())) {
        WithoutDoubles(l, l.words.kept_looks.step(), changed);
        NumberWords(l, changed, PlayersOf(sync::Had().group).Without(PlayersOf(sync::Had().apart.Parted())));
    }
}

// The same where the record is written or begun anew after it, or a group ends with it: the key items the last step found and spent are
// in the list only from here (players key_items.hpp: else from the next step's start, past this look; each of two groups that part would
// tell the other of the one they both had, and a return or another's words would lose it: s9-floors-land).
void LookWordsLast(Link &l) {
    keys::Count(); // (never Moved: a find later in this frame, before the step settles, would be taken back)
    LookWords(l, true);
}

// Where this copy's last look lies behind the record now, for an arriver (RowsBytes, BesideState).
std::vector<unsigned char> LookBehind(const Link &l) {
    if (!l.words.shadow) {
        return {};
    }
    const auto                 from = std::chrono::steady_clock::now();
    std::vector<unsigned char> behind = sync::ShadowBehind(*l.words.shadow);
    coop::LogLine("link: the last look at the world for an arriver: %zu bytes behind, compared in %.2f ms; %zu commands kept\n", behind.size(),
                  std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(), l.words.kept.size());
    return behind;
}

// The kept words told to each player apart that has not said they are in, so many commands to a datagram: by the leader's copy, or
// by any (a copy on its way back, whose own last words nobody else of its group has). What was told long ago goes again only once
// the channel owes that player nothing.
void TellKept(Link &l, bool any = false) {
    COOP_ZONE("link: kept words told");
    if (l.words.to.empty() || (!any && !LeadsHere(l))) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (!l.words.to.Has(player)) {
            continue;
        }
        const wire::PlayerSet                    to = wire::PlayerSet::Of(player);
        const std::vector<session::WorldCommand> tell = l.words.kept.ToTell(player, l.lockstep->Next(), l.ctl->Answered(to));
        unsigned char                            bytes[session::kCtlWordMost];
        for (std::size_t at = 0; at < tell.size();) {
            wire::Writer out(bytes);
            while (at < tell.size() && out.size() + 2 + session::kMaxCommandBytes <= sizeof bytes) {
                session::WriteCommand(out, session::Make(tell[at++]));
            }
            l.ctl->Say(to, wire::Kind::kWorldWords, out);
        }
    }
}

// A stream's words through this one are in here: said to the players apart, and to who told them, once a frame (SayIn).
// At most one a stream of the record (WordsHad::kMost, with those a frame's commands add): only a word that is in is marked, never an epoch
// a datagram names alone (HeardWords asks Has first).
void MarkIn(Link &l, const session::WordsMark &mark) {
    const auto at = std::ranges::find_if(l.words.in, [&](const session::WordsMark &one) { return one.player == mark.player && one.epoch == mark.epoch; });
    if (at == l.words.in.end()) {
        l.words.in.push_back(mark);
    } else {
        at->number = std::max(at->number, mark.number);
    }
}

void SayIn(Link &l) {
    const wire::PlayerSet to = l.words.to.With(l.words.tellers);
    unsigned char         bytes[session::kCtlWordMost];
    for (std::size_t at = 0; !to.empty() && at < l.words.in.size();) {
        wire::Writer out(bytes);
        while (at < l.words.in.size() && out.size() + session::kWordsMarkBytes <= sizeof bytes) {
            session::WriteWordsMark(out, l.words.in[at++]);
        }
        l.ctl->Say(to, wire::Kind::kWorldHad, out);
    }
    l.words.in.clear();
}

// The finds among words just put in, told to this copy's players (s9-notices-apart; DC1 TakeProgressNow's kWhatNotice): once, as a
// word goes in once; never on a replayed frame, whose words were in on the copies that played it then.
void TellFinds(PlayerNo finder, std::span<const WorldWord> words) {
    for (const WorldWord &word : words) {
        if (word.what == WorldWhat::kFound) {
            ShowFindNotice(finder, word.index, word.value);
        }
    }
}

void EndWords(Link &l, const char *why);
void HeardWhere(Link &l, const session::WorldCommand &words); // (link_meet.ipp)

// Who is in this copy's group from this frame, and the look at its record, begun with the first player apart: where the group stands
// is said anew to a group that changed (one that just went knows it of nobody).
// in_step: a door's, within the step before that frame.
void LookFrom(Link &l, wire::PlayerSet group, session::Tick frame, bool in_step = false) {
    WordsHad  &had = sync::Had();
    const bool changed = had.Group(group.bits(), frame);
    l.words.kept.ForMore(session::MoreThanTwo(l.start.session));
    l.words.kept.Epoch(had.epoch, in_step ? frame - 1 : frame);
    if (NamesFinds(l) && !l.words.shadow) {
        l.words.shadow = sync::ShadowStart();
        if (l.words.shadow && !sync::ShadowPutBehind(*l.words.shadow, l.words.behind.data(), l.words.behind.size())) {
            coop::LogLine("FAULT: link: the group's last look at the world, checked as it came, does not go in: this copy's begins here\n");
        }
        coop::LogTold(g_told, "row: world words apart frame=" + std::to_string(frame) + " from=" + std::to_string(had.apart.Parted()));
    }
    if (changed && l.words.shadow) {
        sync::ShadowSayWhere(*l.words.shadow);
    }
}

// The one change of who is apart (core apart.hpp): the steps a frame's commands, a step's door or this copy's cut said, on every copy of the
// group on one frame. `before` sees what the record becomes while it is still what it was (the old group's last look); the first parting
// begins the floors' count (Parts). DC1 coop_worlds.cpp ApartLeaveRun. It alone holds the record's key, so a Take anywhere else does not
// compile; it is named in core, so it is link's own, not this file's anonymous namespace's (apartlint: named here alone, by ChangeApart).
} // namespace
class ApartChange {
public:
    template <typename Before>
    static void Change(Link &l, const std::vector<ApartStep> &steps, session::Tick frame, Before before) {
        WordsHad   &had = sync::Had();
        ApartRecord next = had.apart;
        for (const ApartStep &step : steps) {
            next.Take(step, ApartKey{});
        }
        before(next);
        if (!had.apart.Any() && next.Any()) {
            had.Parts(frame);
        }
        for (PlayerNo player : AllPlayers()) { // (its out or its in was taken: should it go and quit there again, it is named left again)
            const bool same = next.Of(player) == had.apart.Of(player) && (next.Of(player) == Apart::kParted || next.Of(player) == Apart::kDropped);
            l.left_said[player.row()] = l.left_said[player.row()] && same;
        }
        had.apart = next;
    }
};
namespace {

template <typename Before>
void ChangeApart(Link &l, const std::vector<ApartStep> &steps, session::Tick frame, Before before) {
    ApartChange::Change(l, steps, frame, before);
}

// Who went to another place and who came back, as the frame's commands say it (every copy of the group reads the same, so the look
// begins and ends on one frame and the numbers stay alike); a copy cut off is a group of its own.
// anchored: FollowWords'.
void FollowApart(Link &l, const session::Due &due, bool anchored) {
    WordsHad                    &had = sync::Had();
    const bool                   cut = FirstCut(l);
    const wire::PlayerSet        were = PlayersOf(had.apart.Parted()); // (who stood elsewhere already: their words are of now)
    std::optional<session::Tick> told_from; // (a cut's parting in place: the first of this group's frames its copy lacks)
    const bool                   named = session::MoreThanTwo(l.start.session);
    std::vector<std::pair<PlayerNo, session::Tick>> lack; // (three or more: each player whose cut is known, and that frame of its own)
    std::vector<ApartStep>       steps = session::ApartSteps(*l.lockstep, due, l.start.own, CutParted(l));
    if (!l.lockstep->CutOff()) {
        for (const session::Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<session::Outcome>{}) {
            const std::optional<session::OutCommand> out = outcome.refusal == session::Refusal::kNone ? session::AsOut(outcome.command) : std::nullopt;
            if (const std::optional<session::Tick> from = out ? session::ToldFrom(had.apart, *out) : std::nullopt) {
                if (named) {
                    lack.emplace_back(out->player, *from);
                } else {
                    told_from = std::min(told_from.value_or(*from), *from);
                }
            }
        }
        if (l.held_parts) { // (a test's: by the group's frame, on every copy that steps it)
            steps.push_back(ApartStep{ApartStep::Kind::kTestHold, wire::PlayerSet::Of(*l.held_parts).bits()});
        } else if (l.held_was) {
            steps.push_back(ApartStep{ApartStep::Kind::kTestRelease, wire::PlayerSet::Of(*l.held_was).bits()});
        }
        l.held_was = l.held_parts;
    }
    ChangeApart(l, steps, due.frame, [&](const ApartRecord &next) {
        for (PlayerNo player : AllPlayers()) { // (named gone first, what it had kept as it was only elsewhere: over as it is known to have quit)
            if (l.lockstep->CutOff() && next.Of(player) == Apart::kQuit && had.apart.Of(player) != Apart::kQuit) {
                roster::Apply(roster::Leave{player, true}); // (kNotIn: its leave ran)
            }
        }
        if (!anchored && had.group != 0 && (next.Parted() & ~had.apart.Parted()) != 0) { // (one more apart: what the last step found is the old group's, in on both sides)
            LookFrom(l, PlayersOf(had.group), due.frame); // (a copy that comes back by a state has its look from here: it numbers as the others do)
            LookWordsLast(l);
            if (told_from) { // (under the group that stays, which alone has them: the parted lack them, and their own are their copy's to tell)
                TellKeptFrom(l, *told_from, PlayersOf(had.group).Without(PlayersOf(next.Parted())));
            }
        }
    });
    for (const auto &[player, from] : lack) { // (after the last look: what it found is among it)
        TellCut(l, player, from);
    }
    if (had.closed != 0 && had.apart.Away() == 0) {
        had.Opens(); // (everybody is here or quit: nobody is left to say how that epoch stood)
    }
    if (cut) {
        l.newcomers.Elsewhere();
        sync::ThingsCut(); // (a town being built: what stands in it by now is in both worlds)
        for (PlayerNo player : AllPlayers()) { // (its offers were its old group's: who was coming comes to that one, or asks anew)
            if (l.offers && l.offers->Offered(player)) {
                l.offers->Done(player);
            }
        }
        for (PlayerNo player : AllPlayers()) {
            const PlayerAway &away = SessionRow(player).away;
            l.said_before[player.row()] = were.Has(player) ? session::SaidPlace{} : session::SaidPlace{away.stands, away.number};
        }
        // (a cut numbers nobody, DC1 DropApart: whoever was there first is so still, on either side. Its world judged wrong, it left the group: DC1 SplitTo)
        if (l.lockstep->CutAt().stale) {
            DoorNumbers(l.start.own, SessionRow(*LowestOf(l.start.own)).away.door);
        }
    }
    if (cut && named) {
        had.closed = had.epoch;
    }
    LookFrom(l, GroupAt(l, due.frame), due.frame);
    if (cut && l.words.shadow) {
        TellSinceCut(l);
    }
    if (!NamesFinds(l) && l.words.shadow) {
        EndWords(l, "together again");
    }
    l.words.behind.clear();
}

// A door takes `go` out of the group within a step, the same one on every copy (link_seams.ipp CoopSeamTownDoorTaken): what the step
// changed before it is found by all of them alike, so in on both sides; from here each side finds its own, though the rest's
// commands name the goer out some frames later. Called with the group as it was (before Lockstep::Part).
// A town being built counts as it stands: whoever goes leaves it while another's Georama mode is open, and what was built by then is in both.
void DoorWords(Link &l, wire::PlayerSet go, bool here) {
    FindThings(l, true);
    LookWordsLast(l);
    WordsHad             &had = sync::Had();
    const session::Tick   next = l.lockstep->Next();
    const wire::PlayerSet group = GroupAt(l, next); // (the goers among them still, so none of them is parted)
    ChangeApart(l, {ApartStep{.kind = ApartStep::Kind::kParts, .players = (here ? group.Without(go) : go).bits()}}, next, [](const ApartRecord &) {});
    LookFrom(l, here ? go : group.Without(go), next, true);
    sync::FollowThings(had.group);
}

// The players, as bits, whose bags may be given something between two steps: of this group, none apart; its own input counts, so its copy
// stands here with its last words said (LastWords); no menu of its own holds the bag's places, and no act of one comes in this frame.
std::uint32_t BagsFree(const session::Due &due) {
    const WordsHad &had = sync::Had();
    std::uint32_t   free = 0;
    for (PlayerNo player : AllPlayers()) {
        const session::Due::Player &one = due.players[player.row()];
        free |= one.counted && (one.input.held & session::kHeldAll) == 0 ? 1u << player.row() : 0u;
    }
    for (const session::Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<session::Outcome>{}) {
        free &= session::AsAct(outcome.command) ? ~(1u << outcome.sender.row()) : ~0u;
    }
    return free & had.group & ~had.apart.Parted();
}

// Each frame taken: who is apart, then the words it carries into the record, on every copy of the group, and said to be in; then what
// every player has is let go.
// anchored: an arriver takes the frame its anchor was made in: the look at the things, and the town's settling, were before that.
void FollowWords(Link &l, const session::Due &due, bool anchored = false) {
    COOP_ZONE("link: words followed");
    if (!anchored) {
        FindThings(l); // (the last step's, with the group it was made in)
    }
    FollowApart(l, due, anchored);
    sync::FollowThings(sync::Had().group);
    l.words.to = PartedFrom(l);
    l.words.kept.At(due.frame);
    bool told = false;
    for (const session::Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<session::Outcome>{}) {
        const std::optional<session::WorldCommand> world = session::AsWorld(outcome.command);
        if (world && outcome.refusal == session::Refusal::kNone && world->thing && world->thing->say == ThingSay::kTalkSilent) {
            if (world->thing->id < static_cast<std::uint64_t>(kMaxPlayers)) { // (this group's leader's own to it: TalkOfSilent)
                const PlayerNo talks = *PlayerNo::FromRow(static_cast<int>(world->thing->id));
                PlayerAway &away = SessionRow(talks).away;
                if (std::exchange(away.half, 0) != 0) {
                    coop::LogLine("link: frame %lld: player %d's half-done talk elsewhere holds no save here: its copy answers nothing\n",
                                  static_cast<long long>(due.frame), talks.number());
                }
                if (const std::uint32_t part = std::exchange(away.last_part, 0); part != 0) {
                    coop::LogLine("link: frame %lld: player %d's part %u of the town is held for it no more: its copy answers nothing\n",
                                  static_cast<long long>(due.frame), talks.number(), static_cast<unsigned>(part));
                }
            }
            continue;
        }
        if (world && outcome.refusal == session::Refusal::kNone && session::KeptWords::PutStood(*world, sync::Had())) {
            continue; // (the epoch this group was cut off in: its waiting words go in from here)
        }
        if (world && outcome.refusal == session::Refusal::kNone && world->thing && OwnThing(world->thing->say) && world->thing->say != ThingSay::kApart) {
            if (world->player == outcome.sender) { // (a player's own pictures, its own word in its own input: s9-photos-together)
                sync::PutOwnPicture(world->player, *world->thing);
            }
            continue;
        }
        if (world && outcome.refusal == session::Refusal::kNone && world->thing && world->thing->say == ThingSay::kApart) {
            sync::PutThing(*world->thing); // (this group's leader's own to it, in no stream: WordsAsCommands)
            continue;
        }
        // (none: in already, given twice, or an arriver takes a frame its anchor was made in; or held till its look's last: no look for it, on any copy)
        const std::vector<session::WorldCommand> in =
            world && outcome.refusal == session::Refusal::kNone ? l.words.kept.Arrives(*world, sync::Had()) : std::vector<session::WorldCommand>{};
        if (in.empty()) {
            continue;
        }
        if (!std::exchange(told, true)) {
            l.words.kept.At(l.words.kept_looks.step());
            LookWordsLast(l); // (this group's own changes first: the record is the shadow's after, so none of these is told back)
            l.words.kept.At(due.frame);
        }
        for (const session::WorldCommand &one : in) {
            const auto words = std::span(one.words).first(static_cast<std::size_t>(one.count));
            if (!sync::PutWords(one.player, one.epoch, one.number, words)) {
                break; // (the rest is given again)
            }
            if (one.thing) {
                sync::PutThing(*one.thing); // (in from here: it waits in the table, every copy's and an arriver's, or is refused for good)
            }
            l.words.put += one.thing ? 1 : one.count;
            if (!Replays(l, due.frame)) { // (said in by the group's copies as they took the frame)
                MarkIn(l, session::WordsMark{one.player, one.epoch, one.number});
                TellFinds(one.player, words);
            }
            if (one.number == 1 && !(one.thing && LargeThing(one.thing->say))) {
                coop::LogTold(g_told, "row: world words in player=" + std::to_string(one.player.number()) + " frame=" + std::to_string(due.frame));
            }
        }
    }
    if (told && (l.words.shadow || l.words.beside)) {
        sync::ShadowAgain(l.words.shadow ? *l.words.shadow : *l.words.beside);
    }
    sync::ThingsSaid settled;
    if (!anchored) {
        sync::SettleClock(); // (another group's clock, where it is further than this one's)
        keys::Refund(BagsFree(due)); // (a thing made apart that gave way to another group's: its maker's materials)
        bool menu = false; // (a player of this group with a menu open, by the frame's input: the tick rows have it only from PutDue, after this)
        for (PlayerNo player : AllPlayers()) {
            menu = menu || ((sync::Had().group >> player.row() & 1) != 0 && (due.players[player.row()].input.held & session::kHeldMenu) != 0);
        }
        sync::SettleTown(settled, menu, AnyTownChest()); // (the group's, on this frame, is in the anchor; what it left to the next frame is this copy's there too)
    }
    NumberThings(l, settled);
    TellAside(l);
    SayIn(l);
    TellKept(l);
    if (const std::size_t over = l.words.kept.LetGo(sync::Had(), l.words.to); over > 0) {
        l.lockstep->ToldThrough(l.words.kept.Gone()); // (one cut off before that can no longer be told all)
        coop::LogLine("link: frame %lld: %zu of the world's words let go unheard: over %zu kept, a player apart answers none\n",
                      static_cast<long long>(due.frame), over, session::KeptWords::kMost);
    }
}

// The shadow ends: what it cost and the most words kept at one time, in the log.
void EndWords(Link &l, const char *why) {
    l.words.shadow.reset();
    const std::size_t kept = l.words.kept.size(), most = l.words.kept.TakeMost();
    char              line[200];
    std::snprintf(line, sizeof line, "row: world words over said=%lld looks=%lld us=%.1f most=%.1f kept=%zu kept_most=%zu", l.words.said, l.words.looks,
                  l.words.look_us / static_cast<double>(std::max(1LL, l.words.looks)), l.words.look_us_most, kept, most);
    coop::LogTold(g_told, line);
    coop::LogLine("link: the world's words end (%s): %lld found, %lld of others put in, %zu commands kept, %zu at most\n", why, l.words.said,
                  l.words.put, kept, most);
    l.words.said = l.words.looks = 0;
    l.words.look_us = l.words.look_us_most = 0.0;
    l.words.last = false;
}

// A datagram from a player apart: its group's words, or its word that ours are in its group's record. Words of any player of the
// session: whoever keeps them tells them. One in here already is answered again (the first answer, or its sayer, is gone).
void HeardWords(Link &l, const transport::Received &received) {
    // (its copy's players: what one copy has in, another behind the same link may not have)
    const std::optional<PlayerNo> sender = received.datagram.header().from;
    const wire::PlayerSet         from = sender ? CopyOf(*sender) : wire::PlayerSet();
    if (received.datagram.header().kind == wire::Kind::kLoadRecord) { // (a copy's record of its loads: link_floor.ipp; an arriver's before its lockstep too: ArrivalPump)
        wire::Reader reader = received.datagram.payload("load record");
        const std::optional<state::LoadRecordWord> word = state::ReadLoadRecordWord(reader);
        if (word && sender && l.start.session.Has(*sender)) {
            l.records[sender->row()].Heard(*word, received.datagram.header().session);
        }
        return;
    }
    if (received.datagram.header().kind == wire::Kind::kWorldHad) {
        wire::Reader reader = received.datagram.payload("words had");
        for (const session::WordsMark &mark : session::ReadWordsMarks(reader).value_or(std::vector<session::WordsMark>{})) {
            l.words.kept.HasThem(from, mark);
        }
        return;
    }
    if (received.datagram.header().kind == wire::Kind::kStanding) {
        StandingHeard(l, received);
        return;
    }
    wire::Reader                                            reader = received.datagram.payload("world words");
    const std::optional<std::vector<session::WorldCommand>> words = session::ReadWorldWords(reader);
    if (!words || !std::ranges::all_of(*words, [&](const session::WorldCommand &one) {
            return reader.fits(l.start.session.Has(one.player), "world words: whose", one.player.number()) &&
                   reader.fits(!one.thing || !OwnThing(one.thing->say) || one.thing->say == ThingSay::kStood, "world words: a group's own word", one.player.number());
        })) {
        return;
    }
    l.words.tellers = l.words.tellers.With(from);
    for (const session::WorldCommand &one : *words) {
        if (one.thing && one.thing->say == ThingSay::kStood) { // (to this copy alone: its own word to its group from here)
            l.words.stood.push_back(one);
            continue;
        }
        HeardWhere(l, one);
        if (sync::Had().In(one.player, one.epoch, one.number)) {
            MarkIn(l, session::WordsMark{one.player, one.epoch, one.number});
        } else {
            l.words.kept.Heard(one);
        }
    }
}

// How many of a large thing's parts go into this frame's input: with nobody else in the group kLargeAFrame; else what a frame message has
// left once every frame another copy has not said it holds has its share. A message that could not hold them all would leave the newest
// frames out, and the group would stand for them: so the farther the link, the fewer a frame, down to one in many.
int LargeNow(Link &l) {
    const wire::PlayerSet elsewhere = Elsewhere(l);
    if (elsewhere.empty()) {
        return kLargeAFrame;
    }
    session::Tick frames = 1;
    int           own = 0;
    for (PlayerNo player : AllPlayers()) {
        own += l.start.own.Has(player) ? 1 : 0;
        if (elsewhere.Has(player)) {
            const std::optional<session::Tick> at = l.lockstep->HeardNext(player);
            if (!at) {
                return 0; // (its copy is not heard yet: an arriver's)
            }
            frames = std::max(frames, l.lockstep->Next() + l.lockstep->delay() - *at + 1);
        }
    }
    constexpr session::Tick kLeast = 8; // (... a part in some eight frames)
    const session::Tick     spare = std::clamp<session::Tick>(kFrameRoom / (std::max(own, 1) * frames) - kInputRoom, kLeast, 2 * kLargeBytes);
    l.words.large_credit = std::min(l.words.large_credit + static_cast<int>(spare), 2 * kLargeBytes);
    const int now = l.words.large_credit / kLargeBytes;
    l.words.large_credit -= now * kLargeBytes;
    return now;
}

// How many more commands of words the frame takes: to kCommandsAFrame, and by their bytes no further than its message holds.
std::size_t WordsLeft(const Link &l, const std::vector<session::Command> &commands) {
    const std::size_t room = l.lockstep->CommandRoom(), used = session::CommandBytes(commands) - 1;
    const std::size_t fit = room > used ? (room - used) / session::CommandWire(session::kMaxCommandBytes) : 0;
    return commands.size() < kCommandsAFrame ? std::min(kCommandsAFrame - commands.size(), fit) : 0;
}

// A player's own pictures (players PlayerPictures; s9-photos-together; DC1: a local input that changes the world is a command every copy
// applies on one frame) into its own input: its shot's record at once (its store waits for it), then its changes of the album in their
// order, a picture as a large thing's head and parts at the large things' pace (`large` at most), before any other group's. Every copy
// puts them in on one frame (FollowWords: sync-items PutOwnPicture). The large parts given.
int OwnPicturesAsCommands(Link &l, PlayerNo player, std::vector<session::Command> &commands, int large) {
    PlayerPictures          &own = OwnRow(player).pictures;
    Link::Words::OwnPicture &going = l.words.own_pictures[player.row()];
    const auto give = [&](const WorldThing &thing) { commands.push_back(session::Make(session::WorldCommand{player, 1, 1, 0, {}, thing})); };
    if (own.shot.made) {
        give(sync::SayOwnShot(own.shot));
        own.shot = {};
    }
    int given = 0;
    for (int small = 0; WordsLeft(l, commands) > 0;) {
        if (going.next < going.things.size()) {
            if (given >= large) {
                break;
            }
            give(going.things[going.next++]);
            ++given;
            if (going.next < going.things.size()) {
                continue;
            }
            going = {};
            break; // (what follows may be of this picture: it is in the album by the next frame)
        }
        if (own.asks.empty() || small >= kWordsAFrame) {
            break;
        }
        const PlayerPictures::One &one = own.asks.front();
        if (one.picture.empty()) {
            give(sync::SayOwnAsk(one.ask));
            ++small;
        } else { // (its id: none this player's copy gave before, this run of it or another)
            const auto serial = (static_cast<std::uint64_t>(transport::Endpoint::NowMs()) << 12 | (++l.words.own_serials & 0xFFF)) + 1;
            sync::SayOwnPicture(going.things, player, serial, one.ask.act, one.picture.front());
        }
        own.asks.erase(own.asks.begin());
    }
    return given;
}

// The kept words this copy's group lacks into its player's input, in their order, a few a frame: after its own asks, and never
// past what a frame's message holds (the rest wait for the next).
void WordsAsCommands(Link &l, PlayerNo player, std::vector<session::Command> &commands) {
    COOP_ZONE("link: words into commands");
    if (WordsLeft(l, commands) == 0) {
        return;
    }
    if (player == l.lockstep->members().Now().leader) {
        if (const std::optional<WorldThing> apart = sync::ApartToSay(PartedFrom(l).bits()); !apart) {
            l.words.apart_given.reset();
        } else if (l.words.apart_given != apart->id) { // (once: it goes in some frames later)
            l.words.apart_given = apart->id;
            commands.push_back(session::Make(session::WorldCommand{player, 1, 1, 0, {}, *apart}));
        }
    } else if (!LeadsHere(l)) {
        l.words.apart_given.reset(); // (another copy's to give now: given anew should this one lead again)
    }
    while (!l.words.stood.empty() && WordsLeft(l, commands) > 0) {
        commands.push_back(session::Make(l.words.stood.front()));
        l.words.stood.erase(l.words.stood.begin());
    }
    if (WordsLeft(l, commands) == 0) {
        return;
    }
    const int large_now = LargeNow(l);
    const int own = OwnPicturesAsCommands(l, player, commands, std::min(large_now, static_cast<int>(WordsLeft(l, commands)) - kWordsAFrame));
    if (WordsLeft(l, commands) == 0) {
        return;
    }
    const int room = std::min(kWordsAFrame, static_cast<int>(WordsLeft(l, commands)));
    wire::PlayerSet floor_waits; // (the test's: whose words wait behind that of the floor it stands on)
    const int large = sync::LargeMayCome() ? std::min(large_now - own, static_cast<int>(WordsLeft(l, commands)) - room) : 0;
    for (const session::WorldCommand &words : l.words.kept.ToGive(player, l.lockstep->members().Now().leader, GroupAt(l, l.lockstep->Next()), sync::Had(),
                                                                  l.lockstep->Next(), room, sync::ThingsMayCome(), large)) {
        const bool where = !words.thing && std::all_of(words.words.begin(), words.words.begin() + words.count, [](const WorldWord &word) {
            return SaysWhere(word.what);
        });
        const std::uint32_t own_floor = SessionRow(player).away.floor;
        if (!words.thing && std::any_of(words.words.begin(), words.words.begin() + words.count, [&](const WorldWord &word) {
                return word.what == WorldWhat::kFloorStood && word.index != own_floor &&
                       std::find(l.floor_words_wait.begin(), l.floor_words_wait.end(), word.index) != l.floor_words_wait.end();
            })) {
            floor_waits = floor_waits.With(wire::PlayerSet::Of(words.player));
        }
        if (floor_waits.Has(words.player)) {
            continue;
        }
        // (the test's busy hearer: each player's stream stands for good at its first word that is not where one stands)
        l.words_held = l.words_wait && !where ? l.words_held.With(wire::PlayerSet::Of(words.player)) : l.words_held;
        if (!l.words_wait || !l.words_held.Has(words.player)) {
            commands.push_back(session::Make(words));
        }
    }
}

// Whether this copy's group is its own players alone.
bool Alone(const Link &l) {
    return GroupAt(l, l.lockstep->Next()).Without(l.start.own).empty();
}

// Whether a return may go on: the words said so far heard by every copy apart from this one (heard, not in: what is not in goes
// along and is put in there). The last look at the heroes' numbers is said once as the return is ready (they change each frame:
// said again here, it would never be done); not in a group with others, whose looks it would leave behind. Never for one whose link is
// silent (its game died): what it lacks stays in this copy's list, which goes along.
bool WordsAnswered(Link &l) {
    if (l.return_waits) {
        return false;
    }
    if (!l.words.shadow) {
        return true;
    }
    if (Alone(l)) {
        // (the Georama mode is open: with somebody apart, what it changed is found as it ends, or here, once, and what is built from here on by the last look)
        const bool open = !sync::ThingsLooked() && !l.words.last;
        const auto began = std::chrono::steady_clock::now();
        FindThings(l, open);
        if (open) {
            coop::LogLine("link: coming back: the town looked at as it is being built, in %.2f ms\n", MsSince(began));
        }
        if (!std::exchange(l.words.last, true)) {
            LookWords(l, true);
        }
        TellKept(l);
    }
    return l.ctl->AnsweredByHeard(l.words.to);
}

// A return's end of its own group, before the group's record is taken: the last frames' changes said. No answer is waited for: answered or
// not they are kept, go along (MovedWords) and are put in there by this copy, each number once (core words_had.hpp).
// In a group with others this copy's own players' alone, looked at aside and under an epoch of their own: the rest of that group goes on
// finding its words, and its numbers, without it.
void LastWords(Link &l) {
    if (!l.words.shadow) {
        return;
    }
    if (Alone(l)) {
        const bool open = !sync::ThingsLooked();
        const auto began = std::chrono::steady_clock::now();
        FindThings(l, true);
        if (open) {
            coop::LogLine("link: coming back: the town looked at as it is being built, in %.2f ms\n", MsSince(began));
        }
        LookWordsLast(l);
        TellAside(l);
    } else { // (the towns' things are the group's, and its other copies have them)
        sync::Changed         changed;
        const sync::ShadowPtr aside = sync::ShadowCopy(*l.words.shadow);
        const std::uint32_t   epoch = sync::Had().Aside(l.start.own.bits(), l.lockstep->Next());
        sync::Changes(*aside, changed, true, StandsNow(l));
        for (PlayerNo player : AllPlayers()) {
            if (l.start.own.Has(player)) {
                FindWords(l, player, changed.own[player.row()], epoch, 0, {});
            }
        }
    }
    l.words.last = false;
    TellKept(l, true);
}

// This copy's old group is over: its look ends, and what it keeps goes along, to be told and given anew where it comes in.
void MovedWords(Link &l) {
    if (l.words.shadow) {
        EndWords(l, "this copy comes back");
    }
    l.words.kept.Moved();
    for (Link::Words::OwnPicture &going : l.words.own_pictures) {
        going.next = 0; // (told from its head: a group that has some of it goes on from there)
    }
    l.words.beside.reset();
    for (const Link::Words::Maybe &one : std::exchange(l.words.aside, {})) {
        coop::LogLine("link: cut off: a change of frame %lld that adds up is not told: its group never said whether it has that frame\n",
                      static_cast<long long>(one.step));
    }
    l.words.in.clear();
    l.words.stood.clear();
    l.words.to = l.words.tellers = {};
    coop::LogLine("link: coming back: %zu of the world's words go along\n", l.words.kept.size());
    coop::LogTold(g_told, "row: world words go along kept=" + std::to_string(l.words.kept.size()));
}

// The leader's copy: a player in another place, or named dropped, whose copy said it quits there, or died there and was started again, is named left; one of the
// group this copy was cut off from, heard of by nothing past the gone rule, is named gone (Lockstep::Lost),
// once, so every copy of the group lets it go on one tick (its row, its hero, the house it was in; a group takes no out of a player by
// that player's word alone once it is out).
void LeftElsewhere(Link &l, std::vector<session::Command> &commands) {
    const wire::PlayerSet in = l.lockstep->members().Now().in;
    for (PlayerNo player : AllPlayers()) {
        // (one that went before this copy arrived is in the group's table of who is apart, its out in none of this copy's rows)
        const bool went = l.went[player.row()] || sync::Had().apart.Of(player) == Apart::kParted;
        const bool lost = l.lockstep->Lost(player); // (cut off, nothing of its group past the gone rule: gone, not quit)
        // (one that dropped here and said it quits after: left, so its hero is kept no more; DC1 netplay_hold.cpp:218.)
        const roster::Entry row = roster::Of(player);
        const bool          kept = row.state == roster::Member::kGone && !row.said_quit && l.lockstep->Quit(player);
        if ((went || kept) && !l.left_said[player.row()] && !l.start.own.Has(player) && !in.Has(player) && (l.lockstep->Quit(player) || lost)) {
            l.went[player.row()] = false;
            l.left_said[player.row()] = true;
            commands.push_back(session::Make(session::OutCommand{player, lost ? session::OutWhy::kDropped : session::OutWhy::kLeft}));
        }
    }
}
