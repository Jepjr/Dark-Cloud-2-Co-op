// link_loads.ipp: joins, catch-ups and loads: roster, offers, arrival, return, the open and the offer's take (part of link.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// A player into the Roster as its pick, by the link (the leader's own at its open, an applied In, an arriver's anchor rows),
// seated on this PC's next free pad when this copy plays it: the link joins it to the place (JoinTaken).
void TakeIntoRoster(Link &l, PlayerNo player, std::optional<Character> pick) {
    const std::optional<Character> character = pick ? pick : roster::FreeCharacter(player, Character::Hero(GameHeroNow()));
    roster::Refusal                refusal = character ? roster::Apply(roster::TakeIn{player, *character}) : roster::Refusal::kCharacterTaken;
    if (const std::optional<Character> free = refusal == roster::Refusal::kCharacterTaken ? roster::FreeCharacter(player, Character::Max()) : std::nullopt) {
        // (another took it since its coming was said: the other hero, on every copy the same)
        coop::LogLine("link: player %d's hero %d is another player's by now: it comes in as hero %d\n", player.number(), character ? character->number() : -1, free->number());
        refusal = roster::Apply(roster::TakeIn{player, *free});
    }
    if (refusal != roster::Refusal::kNone && refusal != roster::Refusal::kAlreadyIn) { // (HeroToOffer lets nobody come to this: a hero is free as each is said)
        coop::LogLine("FAULT: link: player %d comes in and no hero is free (refusal %d)\n", player.number(), static_cast<int>(refusal));
        return;
    }
    // (one that went by a door and comes back is the session's all along: its body joins the place again)
    l.took[player.row()] = refusal == roster::Refusal::kNone || l.took[player.row()] || SessionRow(player).away.away || BodyOf(player) != nullptr; // (or still stands here in its event)
    if (!l.start.own.Has(player) || OwnRow(player).seat) {
        return;
    }
    for (int pad = 0; pad < kMaxPlayers; ++pad) { // (this PC's pads in the order of its own players)
        bool used = false;
        for (PlayerNo each : AllPlayers()) {
            used = used || OwnRow(each).seat == Seat::FromPadIndex(pad);
        }
        if (!used) {
            OwnRow(player).seat = Seat::FromPadIndex(pad);
            return;
        }
    }
}

// The Roster follows every In the member table took with a pick (every copy alike, at the frame's take, before its step); one
// with none (-1) is a copy's own table's only (the link rows' start: the test hooks seat theirs). And every out of a player
// another copy plays: the one leave step by its why, its word on a live frame (leave_release.hpp, s7-leave-release). This
// copy's own player's out on a live frame is its own leave (its world goes with it, or it lived through a drop and plays on);
// below its own_from it is the log's past (a copy that comes back replays it): taken as every copy took it.
void FollowApplied(Link &l, const session::Due &due) {
    if (due.frame == l.lockstep->settings().start) { // (a lockstep's first frame: this copy came to a group, or began one)
        l.newcomers.Elsewhere();
    }
    // The session's leader as the table holds it from this frame (the one that judges a leader's command): every leader's rule
    // in players asks it (SessionLeader; DCO2-NEW-coop-s7-host-settings)
    SetSessionLeader(std::optional<std::optional<PlayerNo>>{l.lockstep->members().Now().leader});
    // ... and who the group is: whose pad the game reads outside a pass (OutsidePlayer; DCO2-NEW-coop-s14-old-list-floor)
    SetLinkGroup(l.lockstep->members().Now().in.bits());
    for (const session::Outcome &outcome : due.applied ? due.applied->outcomes : std::vector<session::Outcome>{}) {
        if (const std::optional<session::SeatedCommand> who = l.newcomers.Follow(outcome, due.frame)) {
            SeatedHeard(l, *who, outcome.sender);
        }
        // (one that never came gave up: the table has no such player and refuses it, on this one frame on every copy. session Newcomers::Say)
        if (const std::optional<session::OutCommand> over = session::AsOut(outcome.command);
            over && over->why == session::OutWhy::kGaveUp && outcome.refusal == session::Refusal::kNotIn && roster::PickOf(over->player)) {
            roster::ComesNoMore(over->player);
            coop::LogLine("link: frame %lld: player %d comes no more: its hero is free\n", static_cast<long long>(due.frame), over->player.number());
        }
        if (const std::optional<session::InCommand> in = session::AsIn(outcome.command); in && outcome.refusal == session::Refusal::kNone && in->hero) {
            NameProfile(in->player, in->name); // (before it is in: its bag is its profile's, on this frame on every copy)
            TakeIntoRoster(l, in->player, in->hero);
            StandsWhere(in->player, in->stood);
            l.dropped_on[in->player.row()].reset(); // (it is back: who goes and comes again comes as any)
            RecordToArriver(l, in->player, due.frame);
            if (l.offers && !l.offers->Offered(in->player)) {
                l.offers->Done(in->player); // (another copy's offer: the ask this one noted is answered)
            }
        }
        if (const std::optional<session::OutCommand> out = session::AsOut(outcome.command); out && outcome.refusal == session::Refusal::kNone && out->hero) {
            NewcomerTaken(l, *out, due.frame);
        } else if (out && outcome.refusal == session::Refusal::kNone) {
            lobby::SessionLine("player " + std::to_string(out->player.number()) + " gone at frame " + std::to_string(due.frame));
            const bool live = due.frame >= l.lockstep->settings().own_from;
            for (PlayerNo player : AllPlayers()) {
                if (l.first == out->player && out->why != session::OutWhy::kParted && out->why != session::OutWhy::kCatchUp) {
                    roster::ComesNoMore(player); // (the lobby they come by was that player's: nobody is left who hears that one of them gave up)
                }
            }
            if (!l.start.own.Has(out->player) || !live) {
                const bool ended = live && out->why == session::OutWhy::kEnded && l.first == out->player;
                if (out->why != session::OutWhy::kParted && out->why != session::OutWhy::kCatchUp) {
                    l.endpoint->Gone(out->player); // (it quit or was dropped: a new address is no longer taken for it)
                    NoteDroppedOn(l, *out);
                }
                if (ReleaseOut(*out, due.frame, ended) && live) {
                    SayGone(*out, ended);
                }
                if (session::SaidQuit(out->why) && l.newcomers.Of(out->player) == session::Coming::kOffered) {
                    l.newcomers.Done(out->player); // (it quit before it stood anywhere: its offer goes with it, or an anchor is made for it at each area start)
                    l.offers->Done(out->player);
                }
                if (const std::optional<session::OfferHead> offered = l.offers ? l.offers->Offered(out->player) : std::nullopt; offered && !offered->town && offered->pads_from <= due.frame) {
                    l.offers->OutAgain(out->player); // (after the In of that offer: it is over, or this group would ask nobody for good)
                }
                if (const roster::Entry row = roster::Of(out->player); out->why == session::OutWhy::kParted && row.state == roster::Member::kGone && !row.said_quit) { // (named gone, and its copy lives:
                    TakeIntoRoster(l, out->player, std::nullopt); // the session's again, as the hero kept for it, in a place of its own; Lockstep::PartsAfter)
                    StepOut(out->player, true);
                    l.went[out->player.row()] = true;
                }
                const bool parted = out->why == session::OutWhy::kParted; // (a body refused at its In too: it comes by its next one)
                l.took[out->player.row()] = l.took[out->player.row()] && !parted && roster::In(out->player); // (a return's In takes it again)
                l.went[out->player.row()] = l.went[out->player.row()] && !session::SaidQuit(out->why); // (named left once: LeftElsewhere)
                if (parted && BodyOf(out->player) != nullptr && !l.stands.Has(out->player)) { // (by no door of this step: it went to
                    l.went[out->player.row()] = true;                                         // meet another group, or its state did not
                    StepOutOrStand(l, out->player, true, true, out->lacks >= 0 || l.lockstep->CutOff()); // go in); its event here first
                }
            }
        }
    }
}

// The players the link took in join the place once a step left it able to take them (players JoinPlace: the game body's player first, the
// others beside it), on every copy at the same frame. A body loads at a place's start, or at the end of the frame before (FrameDrawn).
void JoinTaken(Link &l) {
    for (int round = 0; round < kMaxPlayers; ++round) {
        bool joined = false;
        for (PlayerNo player : AllPlayers()) {
            if (l.took[player.row()] && roster::In(player) && JoinPlace(player)) {
                joined = true;
                ChaseJoined(player);
                lobby::SessionLine("player " + std::to_string(player.number()) + " in the game at frame " + std::to_string(l.ran.value_or(-1)));
            }
        }
        if (!joined) {
            return;
        }
    }
}

// The players a first arrival asks (s7-join-edges; B4, DC1 v0.4: the group's leader at the time serves): every other copy's, the
// one whose player leads answering with its offer (the others note the ask: whichever leads next serves it).
wire::PlayerSet AskedOf(const Link &l) {
    return l.start.session.Without(l.start.own);
}

// The player whose input carries the offers' In commands: the group's leader now (the member table's: handed over by a Lead command, or to the
// lowest left when it goes out); nothing when this copy does not play it, or its group asks another (session who_serves.hpp).
std::optional<PlayerNo> OfferingPlayer(const Link &l) {
    if (!l.lockstep || !l.offers || l.lockstep->LeadsOut()) {
        return std::nullopt;
    }
    const std::optional<PlayerNo> leader = l.lockstep->members().Now().leader;
    return leader && l.start.own.Has(*leader) && !MeetingWith(l) ? leader : std::nullopt; // (one that comes to another takes nobody in)
}

// The leader's anchor is wanted while a player of the session is not in its group (one may arrive), an offer is open (its
// arriver taking it, or waiting for its anchor to come), or a copy asks to come back with none it may take (s7-drop-hold: its
// player held, waiting for the next area start's): a full group's area starts make none (s8-join), nor one whose member is
// only held (its anchor, 7-11 ms on the load path, would cost that load: the load-time bar; DC1's held copy needs none).
bool AnchorWanted(const Link &l) {
    if (!l.offers || !l.lockstep) {
        return false;
    }
    bool open = std::ranges::any_of(l.offers->Waiting(), [&](PlayerNo player) { return l.newcomers.Of(player) == Newcomer::kNone && !SaidFirst(l, player); });
    for (PlayerNo player : AllPlayers()) {
        const std::optional<session::OfferHead> offered = l.offers->Offered(player);
        open = open || (offered && !offered->state && !offered->town); // (a state's offer reads no anchor, nor a town's)
        open = open || (AsksAnchors(l, player) && !l.lockstep->members().Now().in.Has(player)); // (a seat nobody took asks for none)
    }
    return open;
}

// An arriver's word from its offer's head on, said by its reader thread (session ArrivalWord): set as it starts to arrive.
// `refused`, `before`: after an offer whose state did not go in here (session ArrivalWord).
void StartArrivalWord(Link &l, PlayerNo own, std::uint32_t refused = 0, std::shared_ptr<session::LoadWord> before = nullptr) {
    l.arrival_word = std::make_shared<session::ArrivalWord>(*l.endpoint, l.start.own, own, l.leader, std::clamp(l.start.delay, 0, session::kMaxDelay),
                                                             refused, std::move(before), l.lockstep ? l.lockstep->TripFramesToAll() : std::nullopt);
    std::shared_ptr<session::ArrivalWord> word = l.arrival_word;
    l.endpoint->SetAnswer(transport::Endpoint::Duty::kRest, [word](const transport::Received &received) { word->Heard(received); });
}

void SetWord(Link &l);

// An arriver before its lockstep: its asks, the pieces it heard, the others' load records (said once, at its In: nothing else is its own
// yet, the leader's frame messages are its replay's, from the log), and its word set as soon as its head says its commanded frame.
void ArrivalPump(Link &l) {
    session::Arrival &arrival = *l.arrival;
    arrival.Ask();
    while (const std::optional<transport::Received> received = l.ctl->Receive()) { // (its leader's give-up by the channel: ctl.hpp)
        if (received->datagram.header().kind == wire::Kind::kLoadRecord) {
            HeardWords(l, *received);
        } else {
            arrival.Heard(*received);
        }
    }
    SetWord(l);
}

// An arriver's word, its player at rest from its commanded frame, set as its Endpoint's answer once its head says the frame.
void SetWord(Link &l) {
    session::Arrival &arrival = *l.arrival;
    if (!arrival.head() || arrival.head()->town || l.word) {
        return;
    }
    if (l.arrival_word) { // (its reader thread made it as the head came: the same word, taken here)
        l.word = l.arrival_word->Word();
        if (l.word) {
            coop::LogLine("link: arriving: offer %u: its word from frame %lld, said by its reader thread since the head came\n",
                          arrival.head()->number, static_cast<long long>(arrival.head()->pads_from));
        }
        return;
    }
    const session::OfferHead        &head = *arrival.head();
    std::vector<session::LoadWord::Own> own;
    for (PlayerNo player : AllPlayers()) {
        if (l.start.own.Has(player)) {
            own.push_back(session::LoadWord::Own{player, head.pads_from, session::AtRest(head.before[player.row()])});
        }
    }
    l.word = std::make_shared<session::LoadWord>(*l.endpoint, l.start.own, session::RestMovedBy(head, l.start.own), session::RestToldTo(l.start.own), std::move(own), l.start.delay,
                                                 head.pads_from + session::kKept - 1, l.lockstep ? l.lockstep->TripFramesToAll() : std::nullopt, head.pads_from);
    std::shared_ptr<session::LoadWord> word = l.word;
    l.endpoint->SetAnswer(transport::Endpoint::Duty::kRest, [word](const transport::Received &received) { word->Heard(received); });
    coop::LogLine("link: arriving: offer %u: this copy's players at rest by its word from frame %lld while it arrives\n", head.number,
                  static_cast<long long>(head.pads_from));
}

// An arriver's replay: the leader's log's frames into its lockstep as its room allows (its own player's from its commanded
// frame are its word's; before it, a copy that comes back played in the group: its frames there are the log's).
void Feed(Link &l) {
    if (!l.arrival || !l.lockstep || l.rejoin || !l.arrival->head()) {
        return; // (a return's offer: its old lockstep is not the offer's)
    }
    const session::Tick own_from = l.arrival->head()->pads_from;
    for (const session::LoggedFrame &frame : l.arrival->TakeFrames(l.lockstep->Next() + session::kKept)) {
        ++l.replayed;
        for (PlayerNo player : AllPlayers()) {
            if (frame.counted.Has(player) && (!l.start.own.Has(player) || frame.frame < own_from)) {
                l.lockstep->Put(frame.frame, player, frame.inputs[player.row()], frame.commands[player.row()]);
            }
        }
    }
}

// The leader's copy: an offer to each arriver that asked, its In (with its pick) with this own player's input for the frame
// `delay` ahead, its own input counting kOfferLead frames after that (room for its head and its first word to arrive).
void MakeOffers(Link &l, std::vector<session::Command> &commands) {
    session::Lockstep &lockstep = *l.lockstep;
    // A copy that comes back to the place it stands in, the leader's too, is offered the state as it is now (s8-state-offer): taken as
    // it asked, whatever any anchor's age, no wait for a place's start.
    // Any other that comes back (its player in the group, held, or out of it before: s7-drop-hold) is offered only a kept anchor
    // no older than kAnchorKeptFrames (its replay fits its word's cap at half again the group's pace: the review's root D),
    // never one to come (its player would stand in the group at rest by its word to the next area start, past its word's
    // cap): else its ask waits, the old anchor kept while it does, for the leader's next area start's. A fresh arriver takes
    // the anchor kept for it at any age, as s8-join's (an old one's replay can reach the cap: the ledger), or the next area
    // start's when none is kept (it waits at its boot, behind the game's loading card).
    const std::optional<session::Tick> kept = l.offers->AnchorFrom();
    const bool young = kept && lockstep.Next() - *kept <= kAnchorKeptFrames;
    for (PlayerNo arriver : l.offers->Waiting()) {
        if (!session::ComingFits(commands, std::popcount(lockstep.settings().own.bits()))) {
            break; // (this frame has no room for another who comes: the next one's)
        }
        if (NewcomerSaid(l, arriver, commands)) {
            continue; // (it comes by a town: link_newcomer.ipp)
        }
        const bool into_scene = l.newcomers.Of(arriver) == Newcomer::kAsks;
        // Its pick, or the hero its gone row kept for it (a drop keeps it, s7-leave-release's leave step; DC1 DCO-516), else a free one.
        const std::optional<Character> character = HeroToOffer(l, arriver);
        if (!character) {
            continue; // (both heroes are other players': it waits, as a newcomer does, and never comes in with no body)
        }
        const std::uint32_t arrival = SessionRow(arriver).away.number;
        if (lockstep.IsNotComing(arriver) || lockstep.Silent(arriver) || (((sync::Had().apart.Away() >> arriver.row() & 1u) != 0) && l.comings.WentOn(arriver, arrival))) {
            continue; // (its copy quit; or its game died since it asked; or it went on, and is out again, or its word of it in, before it is offered anew: s9-meet-leave)
        }
        if (!lockstep.Serves(arriver)) { // (in the group: its copy is apart, its missing frames held at once)
            continue; // (its out, or the In of an offer it let go, is not taken yet: offered from after it, its player out first)
        }
        const bool in = lockstep.members().Now().in.Has(arriver);
        if (!in && sync::ThingsMayCome() && l.words.kept.LacksWhere(sync::Had(), arriver)) {
            continue; // (it asked once we had heard all it had to say, and that is still going in, some frames' worth: by where it stood before, its part of
        }             // the town is let go here and the state made without it. A thing no room is for now holds its words: nobody waits for those)
        const bool back = in || (!into_scene && lockstep.DepartureOf(arriver).taken >= 0); // (its seat's last player's going is not its own)
        const session::Tick               pads_from = lockstep.Next() + lockstep.delay() + 1 + session::kOfferLead;
        const std::uint64_t               place = l.offers->PlaceOf(arriver);
        // (one that comes by a meeting is out as parted until it is in: it is told the world's words, and is served in this place alone)
        const bool meets = ComesByMeeting(l, arriver), apart = (sync::Had().apart.Away() >> arriver.row() & 1u) != 0;
        l.went[arriver.row()] = l.went[arriver.row()] || sync::Had().apart.Of(arriver) == Apart::kParted;
        const session::OutWhy why_out = meets ? session::OutWhy::kParted : session::OutWhy::kCatchUp;
        // (elsewhere: by its standing, or an ask from another place a state goes in. mode_open, a special (s9-drop-kept): stands here by its word, asks
        // from no place: at a floor's list, or cut off as it builds in its town (PlaceStood), where no state goes: served the anchor)
        // One whose copy says no standing yet has no group: a first arrival, brought here wherever it is. Any other is taken in where this group stands alone (MayMeet).
        const session::StandingWord &there = l.standings.Of(arriver), &own = l.standings.own();
        const bool fresh = l.offers->SaidBy(arriver).standing.count == 0;
        const bool walks_in = l.scene_kept && place != 0 && place == l.scene_kept->place; // (it walks the town where a kept scene runs here)
        const bool elsewhere = fresh ? place != PlaceHere() : there.place != own.place || (place != 0 && place != PlaceHere() && !walks_in);
        const Apart was = sync::Had().apart.Of(arriver);
        const bool by_load = fresh || was == Apart::kDropped || was == Apart::kComesUntold; // (one that lacks all this group did takes it whole, as a first arrival does)
        // (before its In is in force: kept, then out; refused there, or gone in and that arrival over: either way its offer is done with)
        const session::LetGo let_go = in || !apart || !elsewhere ? l.offers->TakeLetGo(arriver) : session::LetGo::kNone;
        const bool           over = let_go != session::LetGo::kNone, refused = session::CountsAsRefused(let_go, lockstep.DepartureOf(arriver).why);
        if (over && in && elsewhere) { // (no state can go in there now, so it is no try either: out until it stands here)
            commands.push_back(session::Make(session::OutCommand{arriver, why_out}));
            continue;
        }
        if (!fresh && (!l.standings.Takes(arriver) || elsewhere) && PassedOver(l, arriver, place)) {
            // (by its own word this copy is the one that asks, or the two may not meet: it went to another place, whence no load of ours takes it)
            continue;
        }
        std::optional<session::OfferHead> head;
        const session::Barred barred = StateMayFit(l, arriver, refused && !elsewhere);
        if (walks_in && barred.scene && !barred.refused && SceneServes(l)) { // (into the scene, by the state it began from and every frame since)
            head = l.offers->MakeKept(arriver, pads_from, lockstep.members().Now().in, FarLink(l, arriver));
        }
        if (!head && place != 0 && !l.state_off && !barred.any() && place == PlaceHere() && OfferState(l, arriver, pads_from, &head) && !head) {
            continue; // (soon: a menu opening, another's being packed)
        }
        if (!head && in && (over || meets)) { // (in by that offer, at rest by its word: out until the next one)
            commands.push_back(session::Make(session::OutCommand{arriver, why_out}));
            continue;
        }
        if (!head && back && l.offers->AnchorFrom() && !young) {
            NotServed(l, arriver, "no state goes in and the anchor is too old", elsewhere, barred);
            continue;
        }
        const bool mode_open = session::AnchorServes(apart, place, elsewhere, barred);
        if (!head && ((meets && !mode_open && !by_load) || (back && !l.offers->AnchorFrom()))) {
            NotServed(l, arriver, meets && !mode_open && !by_load ? "it meets and no state goes in" : "no state goes in and no anchor is kept", elsewhere, barred);
            continue; // (one that meets comes by a load only as by_load says, or mode_open: else it waits for a state that may go in)
        }
        // Still in the group, its player goes out first, on the same tick (the one order: out, then in), as a catch-up's out (B6).
        if (in) {
            commands.push_back(session::Make(session::OutCommand{arriver, why_out}));
            if (g_told) {
                g_told("row: link rejoin out player=" + std::to_string(arriver.number()) + " next=" + std::to_string(lockstep.Next()));
            }
        }
        if (!head && !back && ComesByTown(l, arriver)) {
            continue;
        }
        head = head ? head : l.offers->Make(arriver, pads_from, lockstep.members().Now().in, FarLink(l, arriver));
        l.passed_over[arriver.row()] = nullptr; // (its next ask says its reasons anew)
        l.start.heroes[arriver.row()] = character;
        l.comings.Offered(arriver, arrival, l.offers->ArrivalOf(arriver));
        const std::optional<StoodAt> stood = FloorAgain(l, arriver) ? coop::StandsAt(*LowestOf(l.start.own)) // (back after a crash: beside the one it left)
                                             : meets && !fresh && !elsewhere && !into_scene ? l.offers->SaidBy(arriver).stood : std::nullopt;
        commands.push_back(session::Make(session::InCommand{arriver, pads_from, character, stood ? std::string() : l.start.names[arriver.row()], into_scene, stood})); // (one that meets is named already)
        l.offer_from = head->state && head->anchor_bytes == 0 ? lockstep.Next() : head->anchor_bytes > 0 ? head->from : -1;
        coop::LogLine("link: offer %u to player %d at frame %lld: its own input from frame %lld, hero %d, %s\n", head->number,
                      arriver.number(), static_cast<long long>(lockstep.Next()), static_cast<long long>(pads_from), character->number(),
                      head->state && head->anchor_bytes > 0 ? ("the state kept before frame " + std::to_string(head->from) + ", where the scene here began").c_str()
                      : head->state            ? "the state as it is now"
                      : head->anchor_bytes > 0 ? ("the anchor of frame " + std::to_string(head->from)).c_str()
                                               : "its anchor to come");
    }
}

// A player back with its group, in its row: from another place, or from a drop, or new.
void SayBack(Link &l, PlayerNo player) {
    if (std::exchange(l.went[player.row()], false)) {
        SayArea(player, true);
    } else {
        SayJoined(player);
    }
}

// The leader's copy: an offer let go once its arriver's copy says it stands where the group does, past its commanded frame (its
// frames from here are the group's frame messages'; a copy that comes back said frames before its return, and a leader's own
// stand, a freeze, can leave them near the group's: only its frames past the offer's commanded frame are its arrival's).
// On every other copy who came by a meeting is back then too (ComesByMeeting).
void OffersDone(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<session::OfferHead> offered = l.offers->Offered(player);
        const std::optional<session::Tick>      next = l.lockstep->HeardNext(player);
        if (offered && next && l.lockstep->With(player) && *next > offered->pads_from && offered->anchor_bytes > 0) {
            l.offers->Done(player);
            HasMet(l, player, false);
            SayBack(l, player);
            coop::LogLine("link: offer %u done: player %d's copy is with the group at frame %lld\n", offered->number, player.number(),
                          static_cast<long long>(*next));
        } else if (!offered && l.went[player.row()] && !l.arrival && l.lockstep->members().Now().in.Has(player) && !ComesByMeeting(l, player)) {
            HasMet(l, player, false);
            SayBack(l, player);
        }
    }
}

// Whether this copy's group asks to be taken in: another it hears, and may meet, stands before it by the one rule (session who_serves.hpp; MeetingWith), however
// the two came apart; once all it had to say is told that one's copy (WorldAllTold: a cut's own word among it, which would part it anew once it is in), and
// while no offer of its own is open. Not in the link rows' all-in start (no offers there: the one way in is the leader's, s8-join).
bool Apart(const Link &l) {
    if (!l.lockstep || (l.start.all_in && !l.start.returns) || (l.offers && l.offers->Open())) {
        return false;
    }
    const std::optional<PlayerNo> met = MeetingWith(l);
    return met && WorldAllTold(*met) && !OwnEventHere(l);
}

// A copy apart asks its leader's copy for an offer at once, as an arriver (the one way in): it plays on alone meanwhile, its
// word set once its head says the commanded frame. Not in a load (its load's word would be its group's: its next frame asks).
// Where the player that asks stands and is to stay, a late world or something of its own first: not at rest at a door, nor on a floor (core stood_at.hpp).
std::optional<StoodAt> StoodNow(const Link &l) {
    return l.returning && l.hold.Walks() && CurrentPlace() == Place::kTown ? StandsAt(*l.returning) : std::nullopt;
}

void SayLoaded(Link &l, bool now); // (link_state.ipp)

void RejoinAsk(Link &l) {
    const PlayerNo met = *MeetingWith(l); // (Apart)
    l.leader = CopyOf(met); // (the one copy that serves, so no two take it in; that its player rests is told to everybody: session RestToldTo)
    PlayerNo own = *l.first;
    for (PlayerNo player : AllPlayers()) {
        own = l.start.own.Has(player) && !l.start.own.Has(own) ? player : own;
    }
    l.arrival = std::make_unique<session::Arrival>(*l.endpoint, own, l.leader);
    l.arrival->Knows(&l.known_paces);
    l.arrival->StandsIn(StandsHere(l));
    l.arrival->StandsBy(SessionRow(own).away.number);
    l.arrival->Stands(l.standings.own());
    l.arrival->Over(l.had_offer);
    AheadSaid(l);
    SayLoaded(l, true); // (from its first ask on: said later, it would look like a change)
    l.arrival_began_ms = transport::Endpoint::NowMs();
    StartArrivalWord(l, own, l.had_offer);
    l.returning = own;
    l.arrival->StoodAlready(StoodNow(l));
    l.rejoin = true;
    l.mode_left = false;
    MeetingBegins(l, met);
    ++l.rejoins;
    if (g_told) {
        g_told("row: link rejoin asks player=" + std::to_string(own.number()) + " next=" + std::to_string(l.lockstep->Next()) + " cut=" +
               (l.lockstep->CutFrom() ? "1" : "0"));
    }
    coop::LogLine("link: frame %lld: this copy's group is apart from player %d's, which serves: it asks for an offer, the one way in, and plays on meanwhile\n",
                  static_cast<long long>(l.lockstep->Next()), met.number());
    l.arrival->Ask();
}

// A frame's end: the word that speaks for this copy if its game stands before the next (session StandWord), where no other word does. Not while it
// is apart, or alone, or catches up from a hold: nobody waits for it there, or its leader's hold speaks for it.
void StandArmed(Link &l) {
    if (l.stand || l.load || l.arrival || l.loading != 0 || l.behind || !l.lockstep || l.lockstep->CutOff() || l.lockstep->HeldHere() ||
        l.lockstep->members().Now().in.Without(l.start.own).empty()) {
        return;
    }
    l.stand = session::StandWord(*l.endpoint, *l.lockstep);
}

// Its game goes on (the next frame, a load's start, a way out): a word that spoke is a load's from here on, its replay and its end with it.
void StandOver(Link &l) {
    const std::shared_ptr<session::LoadWord> word = std::exchange(l.stand, nullptr);
    if (!word) {
        return;
    }
    if (!word->Woke()) {
        l.endpoint->SetAnswer(transport::Endpoint::Duty::kRest, nullptr);
        return;
    }
    l.load = std::make_unique<session::Load>(*l.endpoint, *l.lockstep, word);
    l.lockstep->Pump(); // (what the group sent meanwhile: whether this copy is behind it)
    l.load->Keep();
    coop::LogTold(g_told, "row: link stand over next=" + std::to_string(l.lockstep->Next()) + " from=" + std::to_string(l.load->From()) + " through=" +
                              std::to_string(word->Through()));
    coop::LogLine("link: frame %lld: this copy's game stood: its players at rest by its own word from frame %lld through %lld, the others played on\n",
                  static_cast<long long>(l.lockstep->Next()), static_cast<long long>(l.load->From()), static_cast<long long>(word->Through()));
}

// A return's old group ended: its load's word, its Leave, its lockstep and what hangs on it (the link's start on the game's frame goes on).
void OldGroupOver(Link &l) {
    StandOver(l);
    if (l.load) {
        l.load->Stop();
        l.load.reset();
    }
    // Its old group's other copies, whatever their count, take its players out by its Leave (none when it is cut off: a group of
    // its own players): nobody waits for a copy that comes back (the review's root D). Its why: went on (DC1's, DCO-961): a
    // parted out, nothing released, never a quit (s7-leave-release).
    MovedWords(l); // (what it keeps goes along, said last before this: LastWords)
    (void)l.lockstep->GoOn();
    l.ctl->ClearButLeave(); // (its old group's words end with it: none is said again into the group it comes back to)
    PaceBehind(false);
    l.cut = l.lockstep->CutAt(); // (whom it was cut from goes along: StartAtHead)
    l.offers.reset(); // (its old group's anchor and log: its arrival's start anew, AreaStart)
    l.lockstep.reset();
    l.due.reset();
    l.ran.reset();
    l.total = 0;
    l.behind = false;
    l.rejoin = false;
    l.meeting.reset();
    for (bool &took : l.took) {
        took = false;
    }
    l.stands = {}; // (who stood in an event here did so in that group; a state brings the giver's after this: StateReturn)
}

// A return at its mode change, its offer whole: its old lockstep and frames stopped (nothing said: it is a group of its own, and
// its leader's copy took its player out), the Roster as at a session's start for the anchor's rows, then the offer taken as an
// arriver's (TakeOffer); from its area's start it replays the leader's frames to live (AreaStart).
bool Return(int *loop_no, INIT_LOOP_ARG *arg) {
    Link &l = g_link;
    coop::LogLine("link: frame %lld: coming back: this copy's own group ends here (%lld ms after its ask), its offer's anchor next\n",
                  static_cast<long long>(l.lockstep->Next()), transport::Endpoint::NowMs() - l.arrival_began_ms);
    if (g_told) {
        g_told("row: link rejoin takes next=" + std::to_string(l.lockstep->Next()) + " ms=" + std::to_string(transport::Endpoint::NowMs() - l.arrival_began_ms));
    }
    LastWords(l);
    OldGroupOver(l);
    SetLockstepInputs(false);
    SetFrameStartHook(nullptr);
    state::HoldReset();
    state::StepTimeEnd();
    SoundOutEnd();
    l.frames_started = false;
    return TakeOffer(loop_no, arg); // (the session's records start again there, as every arriver's: RecordsAnew)
}

// An arriver with its group: its replay's frames are the group's frame messages from here; its offer and word let go.
void ArrivalOver(Link &l) {
    coop::LogLine("link: arrived: with the group at frame %lld, %lld ms after its open\n", static_cast<long long>(l.lockstep->Next()),
                  transport::Endpoint::NowMs() - l.arrival_began_ms);
    if (g_told) {
        g_told("row: link level ms=" + std::to_string(transport::Endpoint::NowMs() - l.arrival_began_ms));
    }
    HasMetGroup(l, false);
    l.arrival->StopFrames();
    l.arrival.reset();
    l.word.reset();
    l.arrival_word.reset();
    if (const std::optional<PlayerNo> leader = l.lockstep->members().Now().leader) {
        SayBack(l, *leader);
    }
    if (const std::string late = ViewPlayer() ? seal::LateWord(*ViewPlayer()) : ""; !late.empty()) { // (it missed the seal picture: limited-floor 03, DCO-12)
        ShowNotice(late);
    }
}

// A load's word ended (Load::End: this copy with its group again): said and counted.
void LoadOver(Link &l) {
    const session::LoadWord &word = l.load->word();
    l.rest_words += word.words();
    coop::LogLine("link: with the group: the load's word said frames through %lld in %lld words%s; this copy's own input counts again "
                  "from frame %lld\n",
                  static_cast<long long>(word.Through()), word.words(), word.capped() ? " (stopped at the frames it can hold: the group waited)" : "",
                  static_cast<long long>(std::max<session::Tick>(word.Through() + 1, l.lockstep->Next() + l.lockstep->delay())));
    l.load.reset();
    l.lockstep->Moved(); // (the load's frames held its clock: its frames start elsewhere from here; delay.hpp, s7-input-delay)
    if (l.arrival && !l.rejoin) {
        ArrivalOver(l);
    }
}

// The link's own start on the game's frame (the world's hold, its tick rows, its sound and step time): at the open, or an
// arriver's at its lockstep's start (its title's last frames before then run as the plain game's).
void StartFrames() {
    state::HoldReset();       // (no hold from before the link: the frames decide it from the first)
    (void)TakeMenuOnlyFrame(); // (a menu frame before the link is none of its)
    SetLockstepInputs(true);  // the tick rows are the lockstep's: a player's own asks go with its input
    SetFrameStartHook(&FrameStart); // (room for a shrink to come, moved at a frame's start)
    SoundOutStart();          // this copy's sound plays what the step's ticks render (view sound_out.cpp)
    state::StepTimeStart();   // the step's time is the frames' from here (step_time.hpp)
}

// A join that ends before this copy is in: the link closed, the join's word kept for the title's join window. The title is the caller's.
void JoinEnds(const char *why, const char *words) {
    Close(why);
    LobbyTalkEnd(); // (else its room stood begun: the title's lobby page would begin a New Game at once, unlinked: the review)
    lobby::JoinGivenUp(words);
}

// An arrival given up before its anchor was taken (s7-join-edges; DC1 coop-joingiveup and its first wait): said, the link
// closed, the join's word kept for the title's join window (lobby JoinGivenUp), and the copy's next mode its title (DC1: a
// session's end returns the copy to its title, its session reset to a booted copy's, coop-quittitle: it may join again).
bool GiveUpJoin(Link &l, int *loop_no, INIT_LOOP_ARG *arg) {
    const bool      left = l.arrival->GivenUp() == session::Arrival::End::kLeft;
    const long long ms = transport::Endpoint::NowMs() - l.arrival_began_ms;
    g_gave_up = GiveUp{left ? "left" : "silent", ms};
    coop::LogLine("link: arriving: the join given up %lld ms after the open: %s\n", ms,
                  left ? "its leader's copy left (its word)" : "nothing heard from its leader's copy for a minute while asking (DC1's first wait)");
    JoinEnds(left ? "the join given up: its leader left" : "the join given up: its leader silent",
             left ? "The host left before you joined." : "The host stopped answering.");
    SessionForget(loop_no, arg); // (a copy that had come back to its session has its records still)
    return false;
}

// The leader's save did not load here (DC1 DCO-4165, JoinLoadUnread): this copy never came in, so the group is told that its player leaves, as
// one who quits, and its seat and its hero are free at once; heard by nobody, its silence says it, as before. Then the join ends as one given
// up; the title is the caller's.
void SaveUnread(Link &l, const char *why) {
    if (l.ctl && l.arrival && l.arrival->head()) {
        const session::OfferHead &head = *l.arrival->head();
        const wire::PlayerSet     group = head.group.in.With(head.in_now).Without(l.start.own);
        unsigned char             buffer[32];
        wire::Writer              w(buffer);
        session::WriteLeaveWord(w, session::LeaveWord{l.start.own, std::max<session::Tick>(head.from, 0), session::LeaveWhy::kLeft});
        l.ctl->Say(group, wire::Kind::kLeave, w);
        const long long until = transport::Endpoint::NowMs() + kFlushMs;
        while (!l.ctl->AnsweredByHeard(group) && transport::Endpoint::NowMs() < until) {
            while (l.ctl->Receive()) { // (what else comes is for a copy that arrives: nobody's now)
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        coop::LogLine("link: arriving: its players leave, said to the group %02x: %s\n", static_cast<unsigned>(group.bits()),
                      l.ctl->Answered(group) ? "heard" : "not answered");
    }
    g_gave_up = GiveUp{"unread", transport::Endpoint::NowMs() - l.arrival_began_ms};
    JoinEnds(why, "Your game could not load the host's save.");
}

// A verdict of the lockstep's or the desync files' (its writer thread's too), once, in one file: the row's log while a row
// listens (asked as the line is said: a row's hook may set its listener after the link opens), else the game's log.
void SayVerdict(const std::string &line) {
    coop::LogTold(g_told, line);
}

session::LockstepSettings Settings(const Start &start) {
    session::LockstepSettings settings;
    settings.own = start.own;
    settings.session = start.session;
    settings.delay = std::clamp(start.delay, 0, session::kMaxDelay);
    settings.frame_ms = [] { return WorldFrameRate() * 1000.0 / 60.0; }; // (the world's frame: mgFrameRate clock ticks of 60 a second)
    settings.parts = state::PartNames();
    settings.desync_files = g_link.desync_files.get();
    settings.told = SayVerdict;
    settings.repairs = !start.all_in || start.returns; // (as Apart: no offers in the link rows' all-in start)
    // The offer's pieces to this copy's arrival (an arriver's, or a return's while its old lockstep plays on: s7-drop-hold)
    settings.offer = [](const transport::Received &received) {
        if (received.datagram.header().kind == wire::Kind::kOfferOver) {
            OfferRefused(g_link, received);
        }
        if (received.datagram.header().kind != wire::Kind::kOfferPiece) {
            return; // (an ask is the reader thread's)
        }
        StrayOffer(g_link, received);
        AheadHeard(g_link, received);
        if (g_link.arrival) {
            g_link.arrival->Heard(received);
            Feed(g_link);
        }
    };
    settings.words = [](const transport::Received &received) { HeardWords(g_link, received); }; // (theirs, or that ours are in)
    settings.lobby = [](const transport::Received &received) { // (a friend in the room of the game under way; that room, to one who plays)
        HostPlayHeard(received);
        JoinerPlayHeard(*g_link.endpoint, received);
    };
    settings.waiting = [] {
        if (g_link.arrival) {
            g_link.arrival->Ask();
        }
        if (g_link.offers && g_link.lockstep) { // (a copy that asks to come back as this one waits: held at once, s7-drop-hold)
            for (PlayerNo player : g_link.offers->Waiting()) {
                g_link.lockstep->AskedBack(player);
            }
        }
        // (a friend's long load, or a stop its word does not speak for, holds this wait for seconds: its player's closed window ends it, as the port's
        // own look does, main.cpp PumpHost; the exit handler says the Leave: CloseAtExit)
        if (WindowCloses()) {
            coop::LogTold(g_told, "row: link window closed in a wait next=" + std::to_string(g_link.lockstep ? g_link.lockstep->Next() : -1));
            coop::LogLine("link: the window was closed while this copy waited for its group: the game ends\n");
            std::exit(0);
        }
    };
    return settings;
}

void StartAtHead(Link &l, const session::OfferHead &head); // (link_state.ipp)

} // namespace

bool Open(const Start &start, std::string *why) {
    return Open(start, nullptr, why);
}

bool Open(const Start &start, std::unique_ptr<transport::Endpoint> endpoint, std::string *why) {
    if (g_link.lockstep) {
        *why = "a link is open already";
        return false;
    }
    std::optional<PlayerNo> first;
    for (PlayerNo player : AllPlayers()) {
        first = !first && start.session.Has(player) ? std::optional<PlayerNo>(player) : first;
    }
    if (!first || start.own.bits() == 0 || start.own.Without(start.session).bits() != 0) {
        *why = "no player of the session plays here";
        return false;
    }
    ResetOwnStaticsPending(); // (an earlier session's anchor values not handed in are not this one's)
    if (start.peers.size() > static_cast<std::size_t>(kMaxPlayers)) {
        *why = "more copies than link rows";
        return false;
    }
    if (!endpoint) {
        transport::Options options;
        options.ports = start.ports;
        options.loopback_only = start.loopback_only;
        endpoint = transport::Endpoint::Open(options, why);
        if (!endpoint) {
            return false;
        }
    }
    g_link.test_lag_ms = std::max(0, start.test_lag_ms);
    g_link.test_loss_pct = std::max(0, start.test_loss_pct);
    g_link.test_jitter_ms = std::max(0, start.test_jitter_ms);
    if (g_test_line.kbit > 0) { // (a test copy's whole line, from its open)
        g_link.test_lag_ms = g_test_line.ms;
        g_link.test_jitter_ms = g_test_line.jitter_ms;
        g_link.test_rate_kbit = g_test_line.kbit;
    }
    endpoint->SetShape(ShapeNow(g_link)); // (whichever Endpoint: before anything is sent on the link)
    // (new each time this copy links, on whichever Endpoint: a copy that comes back is a new one; DC1 NewSession)
    const std::uint32_t session = transport::NewSession();
    endpoint->SetSession(session);
    coop::LogLine("link: this copy's session %08x\n", static_cast<unsigned>(session));
    endpoint->SetOwn(start.own);
    // This copy's Hello, answered to every copy that asks before it joins, on the reader thread (s7-hello, design-principles C5)
    PutHello(*endpoint);
    SetLinks(*endpoint, start);
    sync::StoryStart(), state::WorldPartsStart(); // the world's parts, then the link's own, then each player's: one order on every copy
    if (!AddLinkParts(why)) {
        return false;
    }
    if (!g_exit_set) {
        g_exit_set = true;
        std::atexit(CloseAtExit);
    }
    Link &l = g_link;
    l.start = start;
    l.first = first;
    l.newcomers.Begin(start.own, start.open);
    l.parts = state::PartNames().size();
    state::PartsCounted();
    session::DesyncFiles::Settings files; // (beside this copy's log, else its saves: started at the first desync, joined at Close)
    files.save_folder = state::SaveFolder();
    files.told = SayVerdict;
    files.slow_ms = g_desync_slow_ms;
    files.build = std::string(kBuildCommit) + " release " + kRelease;
    l.desync_files = std::make_unique<session::DesyncFiles>(std::move(files));
    const int delay = std::clamp(start.delay, 0, session::kMaxDelay);
    const bool leads = start.own.Has(*first) && !start.arrives; // (a copy that comes back to a session another copy leads arrives)
    coop::LogLine("link: open on port %d, %zu copies elsewhere; input delay %d frames, the session's setting (its start, %d, is over "
                  "M8's worst menu frame on the test PC, 59.9 ms); %s\n",
                  endpoint->port(), start.peers.size(), delay, session::kDefaultDelay,
                  start.all_in ? "every player in at frame 0" : leads ? "this copy leads: every other player arrives by its offer" : "this copy arrives by its leader's offer");
    l.endpoint = std::move(endpoint);
    l.ctl = std::make_unique<session::Ctl>(*l.endpoint, start.own);
    KnowCopies(*l.ctl, start);
    if (!start.all_in && !leads) { // an arriver: its offer asked from here; its lockstep from its anchor's frame (AreaStart)
        l.leader = AskedOf(l);
        PlayerNo own = *first;
        for (PlayerNo player : AllPlayers()) {
            own = start.own.Has(player) && !start.own.Has(own) ? player : own;
        }
        l.arrival = std::make_unique<session::Arrival>(*l.endpoint, own, l.leader);
        l.arrival->Knows(&l.known_paces);
        l.arrival_began_ms = transport::Endpoint::NowMs();
        StartArrivalWord(l, own);
        ArrivalPump(l);
        return true;
    }
    l.lockstep = std::make_unique<session::Lockstep>(*l.endpoint, *l.ctl, session::Members(*first, delay), Settings(start));
    if (!start.all_in) { // the leader: its own players in the Roster as their picks, seated here; its offers served from here
        l.offers = std::make_unique<session::Offers>(*l.endpoint, start.own, start.session);
        for (PlayerNo player : AllPlayers()) {
            if (start.own.Has(player)) {
                TakeIntoRoster(l, player, start.heroes[player.row()]);
            } else if (start.session.Has(player)) {
                roster::ComesAs(player, start.heroes[player.row()]);
            }
        }
    } else if (start.returns) { // (whichever leads next serves: StartAtHead's rule)
        l.offers = std::make_unique<session::Offers>(*l.endpoint, start.own, start.session);
    }
    StartFrames();
    if (start.all_in) { // before frame 0: every copy met, one first delay from the trips between them (s7-link-start)
        l.lockstep->StartTogether();
        SayRecord(l, RecordHearersAtStart(l)); // (all in from frame 0: none comes in by an offer)
    }
    return true;
}

bool TakeOffer(int *loop_no, INIT_LOOP_ARG *arg) {
    Link &l = g_link;
    if (!l.arrival || l.lockstep || l.taken) {
        return false;
    }
    coop::LogLine("link: arriving: waiting for the leader's offer whole (its loading card the game's own)\n");
    long long say_at = 1000;
    // Until it is whole and unpacked, or given up: its leader's copy left (its word, Offers::GiveUp) or was silent a minute while asked
    // (DC1's first wait; s7-join-edges: before, no limit, a leader gone mid-offer left the arriver on its loading card for good).
    while (!AnchorUnpacked(l) && (l.arrival->Whole() || l.arrival->GivenUp() == session::Arrival::End::kNone)) {
        ArrivalPump(l);
        if (const long long waited = transport::Endpoint::NowMs() - l.arrival_began_ms; waited >= say_at) {
            say_at = std::min(say_at * 2, waited + 16000); // (at least each 16 s: a row's log hears the wait, its HANG watch 60 s)
            coop::LogLine("link: arriving: %lld ms, %s\n", waited, l.arrival->head() ? "its anchor coming" : "no offer yet");
            if (g_told) {
                g_told("row: link join wait ms=" + std::to_string(waited) + (l.arrival->head() ? " head=1" : " head=0"));
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!l.arrival->Whole() && l.arrival->GivenUp() != session::Arrival::End::kNone) { // (whole: its anchor here, taken whatever
        return GiveUpJoin(l, loop_no, arg);                                             // came after it; a return's too)
    }
    ArrivalPump(l); // (its word set, from the head)
    state::LoadRecordCounts(nullptr); // (the load under way goes to the anchor's place: none of the one it was for)
    RecordsAnew(); // (before its anchor's document: its load takes the save's bags into them)
    const session::OfferHead     &head = *l.arrival->head();
    std::optional<state::Anchor> anchor = AnchorOfArrival(l);
    std::string                  why = "its bytes are not an anchor";
    if (head.town && anchor) {
        TownRecordTaken(l, anchor->coop);
    }
    // The world's time is the step's from before its document is taken, as on every copy of the group: else the platform's clock
    // ticks this copy's world (its play time, a floor's timer) between the document and the lockstep's first frame (s8-join: the
    // lobby's arriver three ticks of play time ahead at the anchor's frame).
    StartFrames();
    l.frames_started = true;
    const std::optional<lead::Globals> globals = anchor && state::TakeAnchorMode(*anchor, loop_no, arg, &why) ? TakeRows(l, anchor->coop) : std::nullopt;
    if (!globals) {
        coop::LogLine("link: arriving: offer %u not taken: %s\n", head.number, anchor ? why.c_str() : "its bytes are not an anchor");
        SaveUnread(l, "the leader's anchor did not load");
        SessionForget(loop_no, arg); // (its next mode the title, whatever the anchor's document set)
        return false;
    }
    TakeGlobals(*globals);
    const session::Arrival::Counts asked = l.arrival->counts();
    l.join_ms = transport::Endpoint::NowMs() - l.arrival_began_ms;
    l.join_asks = asked.asks;
    l.join_again = asked.again;
    coop::LogLine("link: arriving: offer %u taken: the anchor of frame %lld (%u bytes, its document %zu) whole %lld ms after the open; "
                  "mode %d; its own input from frame %lld; %lld asks, %lld again (answers in %lld ms, overdue at %lld, window %d)\n",
                  head.number, static_cast<long long>(head.from), head.anchor_bytes, anchor->document.size(), l.join_ms, *loop_no,
                  static_cast<long long>(head.pads_from), asked.asks, asked.again, asked.answer_ms, asked.overdue_ms, asked.window);
    if (head.town) {
        NewcomerRows(l);
    }
    l.taken = std::move(anchor);
    return true;
}

void FrameDrawn() {
    Link &l = g_link;
    if (!l.lockstep || l.loading != 0) {
        return;
    }
    GoneBodiesOut();
    ComersLook();
    for (PlayerNo player : AllPlayers()) {
        if (l.took[player.row()] && roster::In(player) && LoadJoinersBody(player)) {
            return; // (one a frame: two who came at once would make the frame late)
        }
    }
}

void AreaStart(int loop_no) {
    EntriesSeen(); // (what lies in the scene as the place starts, before anything of it is let go: players EndEntries)
    Link &l = g_link;
    if (l.taken) { // an arriver at its anchor's area: its random state and pads the anchor's, its lockstep from its frame
        const session::OfferHead head = *l.arrival->head();
        l.taken->pad = head.town ? state::PadText() : l.taken->pad; // (its own pad: nothing is replayed)
        state::TakeAnchorArea(*l.taken);
        if (!head.town && !TakeSwapValues(l.taken->coop)) { // (a town's save starts a place of its own: nobody's values go with it)
            SaveUnread(l, "the leader's anchor did not load: its players' values are not this copy's");
            EndSession("the leader's anchor did not load"); // (the place is loaded: its mode ends for the title)
            return; // (else it would play on with the group and part from it at once)
        }
        const bool floor = state::StartsOnFloor(*l.taken);
        l.taken.reset(); // (its frames started as it took the anchor's document: TakeOffer)
        head.town ? StartInTown(l, head, floor) : StartAtHead(l, head);
        return;
    }
    if (l.lockstep && !l.due && state::AreaMode(loop_no)) {
        // A link opened at an area's start (no frame taken yet): its first frame is taken here, before the area's first step,
        // as an arriver's is, so the area's first step is a frame of the group's on every copy (and its anchor's frame).
        ::CoopSeamFramePads();
    }
    // Every copy that keeps offers (s7-join-edges: whichever leads next serves at once, B4) makes its area start's anchor while
    // one is wanted, as the leader's does: its log trimmed to it (before, a copy not leading kept the anchor it arrived by and
    // logged every frame after it, unbounded while a seat stayed out, and served that old anchor once it led: the review).
    l.scene_anchor = false;
    SceneKeptOver(l);
    if (!l.due || !state::AreaMode(loop_no) || MeetingWith(l) || (!AnchorWanted(l) && !KeepsForScene(l, loop_no))) {
        return;
    }
    const std::optional<session::Group> group = l.lockstep->members().At(l.due->frame);
    if (!group) { // (none before the table's first tick: members.hpp, never at a frame the lockstep took)
        coop::LogLine("link: frame %lld: no anchor: the member table has no group there\n", static_cast<long long>(l.due->frame));
        return;
    }
    const long long              began = transport::Endpoint::NowMs();
    std::string                  why;
    std::optional<state::Anchor> anchor = state::MakeAnchor(&why);
    if (!anchor) {
        coop::LogLine("link: frame %lld: no anchor: %s\n", static_cast<long long>(l.due->frame), why.c_str());
        return;
    }
    anchor->coop = RowsBytes(l, sync::AwayBytes(), nullptr);
    session::FrameInput before[kMaxPlayers];
    for (PlayerNo player : AllPlayers()) {
        before[player.row()] = l.due->players[player.row()].before;
    }
    std::vector<unsigned char> bytes = state::AnchorBytes(*anchor);
    const std::size_t          size = bytes.size();
    l.offers->Anchor(std::move(bytes), session::LogOf(*l.due), *group, before); // (its frame taken before the area began)
    ++l.anchors;
    l.anchor_left = false;
    l.scene_anchor = true; // (till a look finds no scene: SceneLook)
    l.anchor_from = l.due->frame;
    coop::LogLine("link: anchor of frame %lld: %zu bytes (its document %zu), made in %lld ms\n", static_cast<long long>(l.due->frame), size,
                  anchor->document.size(), transport::Endpoint::NowMs() - began);
}
