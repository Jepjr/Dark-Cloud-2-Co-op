// link_seams.ipp: the seams the game calls: the frame's pads and the loads' starts and ends (part of link.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// The main frame's pad read, after CGamePad::UpDate (CoopSeamPadRead made each seat's read into its player's tick row) and the
// port's quick-loadout pad (its panel, the drawn player's own part, took the face buttons it used off that player's read and
// asked its slot: both reach this copy's input here), before the frame's end: the lockstep's frame for the next step (link.hpp).
void CoopSeamFramePads() {
    COOP_ZONE("link: the frame's pads");
    if (link::g_pads_watch != nullptr) {
        link::g_pads_watch();
    }
    if (link::g_link.put_off && !(link::g_link.lockstep && link::g_link.goers.waits()) && AskAgain(*link::g_link.put_off)) { // (nobody to come in to: it starts here, as a spot's)
        link::g_link.put_off.reset();
        link::g_link.spot_held = link::g_link.event_held = true;
    }
    if (std::exchange(link::g_link.event_held, false)) {
        AskHeldEvent(); // (before the step is summed or a state taken, and with no link too: the scene is not to be lost)
    }
    link::Link &l = link::g_link;
    l.frame_waited = PaceOnClock();
    PaceFree(false); // (the frame that gave its clock's wait up is over: link_state.ipp StateReturn)
    link::PartsStart(l); // (a join's frames over 30 ms said by their parts: link_frame_parts.ipp)
    link::SteamLinkFrame(); // (this copy's Steam friends: a friend's code picked is asked below, theirs punched)
    link::JoinAskFrame(); // (the joiner's ask, its lobby, and the host's Endpoint before any link: s7-lobby)
    link::JoinerTalkFrame();
    link::HostListenFrame();
    link::LocalPlayersFrame(); // (the players on this PC past the first: local_players.cpp)
    link::LogLinkFrame(l.endpoint.get(), l.start.own); // (each copy's log to the others' PCs, arriving, linked or apart)
    if (l.lockstep) { // (the host's door to a friend on another network goes on in play: DC1 netplay_tick.ipp, until that friend is in)
        link::DoorPlayFrame(*l.endpoint);
    }
    if (l.endpoint) {
        link::HelloFrame(*l.endpoint); // (the settings in force may have changed: a later joiner is told today's)
        link::Part(l, link::FramePart::kTalk);
        if (l.lockstep) {
            link::HostPlayFrame(*l.endpoint); // (the host's room in its game under way: a friend seated as it plays on, s8-drop-in)
            link::JoinerPlayFrame(*l.endpoint); // (... and a joiner's asks for the players beside it)
            link::Part(l, link::FramePart::kRoom);
        }
    }
    if (!l.lockstep) {
        if (link::QuitAsked()) { // (alone, or still on its way in)
            return;
        }
        if (l.arrival) {
            link::ArrivalPump(l); // (an arriver before its anchor's area: its asks; the game's frames its own, the plain game's)
        }
        link::LeaveFrame(l);
        link::StoryNeeds(l);
        return;
    }
    session::Lockstep &lockstep = *l.lockstep;
    link::StandOver(l);
    if (TakeMenuOnlyFrame() && l.due) { // the world did not step in this loop: the frame not stepped yet goes in again
        link::PutDue(*l.due, true);
        link::StandArmed(l);
        return;
    }
    if (l.due) { // the step just ran it
        const session::Tick              frame = lockstep.Next() - 1;
        const auto                       walk = std::chrono::steady_clock::now();
        const std::vector<std::uint64_t> sums = state::PartSumsHeld(l.held); // (its bytes held: a desync's files, DCO-843)
        const double                     walk_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - walk).count();
        if (sums.size() != l.parts && !l.parts_said) {
            l.parts_said = true; // (a part registered after the link opened: a bug of the parts' start, said once)
            state::PartsFault("link: the checksum has " + std::to_string(sums.size()) + " parts at frame " + std::to_string(frame) + ", " + std::to_string(l.parts) +
                              " when the link opened: frames not summed");
        }
        lockstep.Ran(frame, l.unsummed ? std::vector<std::uint64_t>{} : sums); // (no sums: a frame not compared)
        l.desync_files->Hold(frame, l.held, walk_us);
        if (const std::optional<std::uint64_t> total = lockstep.TotalOf(frame)) {
            l.ran = frame;
            l.total = *total;
        }
        link::SceneLook(l);
        link::FrameTicks(); // its ticks (the play time, the mixer: the streams), summed in the next frame's
        link::Part(l, link::FramePart::kSum);
        link::JoinTaken(l);  // (after the step and its sum: every copy at the same frame)
        link::Part(l, link::FramePart::kBodies);
        l.words.kept_looks.Step(frame);
        link::LookWords(l, frame % link::kSlowWordsFrames == 0);
        link::SayFloorsHeard(l);
        link::TellKept(l); // what the step changed, to the players apart (s9-world-words)
        link::LeaveFrame(l); // a way out asked in the step: its taker goes alone (link_leave.ipp)
        link::StoryNeeds(l); // a story scene held for its hero's player elsewhere: told (link_tick.ipp)
        link::Part(l, link::FramePart::kWords);
    }
    link::StatePacked(l);
    link::AheadGives(l);
    link::AheadFrame(l);
    link::FormsBack(l);
    link::EditorsBack(l);
    if (link::StateReturn(l)) { // (back where it stood, by the group's state: the frame in the tick rows is the group's)
        l.hold.WorldIn();
        return;
    }
    if (link::SessionCloseDue()) { // its first player's ended taken, the frame that freed it stepped (s7-leave-release); an ending's movie played
        link::CloseEnded(l);
        return;
    }
    if (link::QuitAsked()) { // (the frame just stepped is the last this copy gives)
        return;
    }
    link::Feed(l);
    l.endpoint->SetShape(link::ShapeNow(l)); // (a row's shaping is held until its moment's tick)
    if (l.load && l.loading == 0) {
        l.load->Keep(); // (its replay: its players at rest through its word, their pads' input for those frames not given)
    }
    link::KeepScene(l); // (between two steps, before anything of the next frame is said)
    link::SayReached(l);
    link::StandingFrame(l); // (first: who offers and who asks goes by it)
    link::HoldArrival(l);
    for (PlayerNo player : AllPlayers()) {
        if (!l.start.own.Has(player)) {
            continue;
        }
        if (!lockstep.Takes(player)) { // its load's word gave this frame (its replay: at rest): its own asks stay in its own row for
            link::ActsWaitLong(lockstep, player); // the first frame it gives, never taken here to be dropped with the frame
            continue;
        }
        std::vector<session::Command> commands;
        if (player == lockstep.members().Now().leader) { // (a cut copy's too: it names its old group gone there, Lockstep::Lost)
            link::LeftElsewhere(l, commands);
            link::EventsOfSilent(l, player);
        }
        if (player == link::LowestOf(l.start.own)) { // (whom this copy's lobby seated, or that such a one comes no more: whoever leads takes it in)
            if (const std::optional<session::Command> word = l.newcomers.Say(lockstep.Next(), link::GroupAt(l, lockstep.Next()))) {
                commands.push_back(*word);
            }
        }
        if (player == link::OfferingPlayer(l)) { // the leader's offers, made as asked: each In with its input (s7-join-edges: the
            link::Part(l, link::FramePart::kFeed);
            { // group's leader at the time, not the session's first player)
                const stands::Doing offers("making offers");
                link::MakeOffers(l, commands);
            }
            link::Part(l, link::FramePart::kOffers);
        }
        if (l.start.all_in && !l.took_in && player == l.first) { // the link rows' start: the first player takes the rest in, at its first tick
            for (PlayerNo each : AllPlayers()) {
                if (l.start.session.Has(each) && each != player) {
                    commands.push_back(session::Make(session::InCommand{each, lockstep.Next() + lockstep.delay() + 1}));
                }
            }
        }
        link::TradeWithSilent(l, player);
        link::TalkOfSilent(l, player, commands);
        const PlayerAsks asks = link::TakeOwnAsks(player); // (none on a loop of a menu alone: they wait for the next frame's input)
        link::AsksAsCommands(asks, commands);
        link::ReadyAsCommand(player, commands);
        link::WordsAsCommands(l, player, commands);
        const session::FrameInput read = link::FromRow(OwnRow(player).read, asks);
        lockstep.Input(player, l.hold.on() ? session::AtRest(read) : read, commands);
    }
    l.took_in = true;
    lockstep.Send();
    if (l.arrival) {
        if (l.rejoin) {
            link::NeverHoldLook(l);
            l.arrival->StandsIn(link::StandsHere(l));
            l.arrival->StoodAlready(link::StoodNow(l));
            link::SayLoaded(l, false);
        }
        l.arrival->Ask();
    }
    link::AgainFrame(l);
    link::Part(l, link::FramePart::kInput);
    const long long waited = [&] {
        const stands::Doing wait("waiting for the group's input");
        return lockstep.Wait();
    }();
    l.due = lockstep.Take();
    link::Part(l, link::FramePart::kWait);
    link::FollowApplied(l, *l.due);
    link::FollowWords(l, *l.due);
    link::Part(l, link::FramePart::kFollow);
    link::NewcomerBytes(l); // (the record, the words and the Roster of this one frame: s8-drop-in)
    link::Part(l, link::FramePart::kSave);
    // (a member held for its silence, a leader apart from; one in another place is waited for by nobody)
    link::WaitingWord(lockstep, lockstep.CutOff() && !lockstep.Parted() ? l.first : std::nullopt);
    const bool host_apart = lockstep.CutOff() || link::PartedFrom(l).Has(*l.first) || !lockstep.members().Now().in.Has(*l.first);
    link::HeardEnded(lockstep, host_apart ? l.first : std::nullopt);
    link::HeardEnding(lockstep, l.first);
    link::HeardHostLost(lockstep, *l.first); // (after the host's own words: a quit or an ending it told goes first)
    if (l.offers) {
        l.offers->Log(session::LogOf(*l.due));
        link::OffersDone(l);
        link::NewcomersDone(l);
        const std::optional<session::Tick> anchor = l.offers->AnchorFrom();
        if (!link::AnchorWanted(l) && !l.scene_anchor && !(anchor && l.due->frame - *anchor < link::kAnchorKeptFrames)) {
            l.offers->Drop(); // (a young anchor kept: a copy that comes back takes it at once)
        }
    }
    link::SayApplied(*l.due);
    link::PutDue(*l.due);
    link::StoryTaken(*l.due);
    HoldFrame(); // the world's hold at the frame, from its members' inputs, on every copy here (players.hpp)
    // Behind the group (out of a load): its frames are here, taken at once, at no clock's pace, until this copy is with it.
    if (const bool behind = l.load && l.loading == 0 ? l.load->Behind() : lockstep.Behind(); behind != l.behind) {
        l.behind = behind;
        const long long now = transport::Endpoint::NowMs();
        if (behind) {
            l.behind_from = l.due->frame;
            l.behind_began_ms = now;
            l.behind_slow = false;
            coop::LogLine("link: frame %lld: behind the group: its frames taken at once until this copy is with it\n",
                          static_cast<long long>(l.due->frame));
        } else {
            coop::LogLine("link: frame %lld: with the group again after %lld frames taken at once in %lld ms, %d of them drawn\n",
                          static_cast<long long>(l.due->frame), static_cast<long long>(l.due->frame - l.behind_from), now - l.behind_began_ms,
                          PaceDrawn());
        }
        COOP_SAY(behind ? std::string("behind the group") : "with the group again, drawn " + std::to_string(PaceDrawn()));
        PaceBehind(behind);
        lockstep.Moved(); // (its clock unbounded, or anchored again: its frames start elsewhere; delay.hpp, s7-input-delay)
    } else if (const long long ms = behind ? transport::Endpoint::NowMs() - l.behind_began_ms : 0; ms >= 1000 && !l.behind_slow) {
        // No PC measured comes near this (the Deck's slowest 2.8 times); nothing is done about one that does (DC1's kFallbackCloseMs: DCO2-NEW-coop-comer-slow).
        if (const double pace = static_cast<double>(l.due->frame - l.behind_from) * lockstep.FrameMs() / static_cast<double>(ms); pace < 2.0) {
            l.behind_slow = true;
            coop::LogLine("link: frame %lld: this copy catches up slowly: %lld frames in %lld ms, %.1f times the game's pace\n", static_cast<long long>(l.due->frame),
                          static_cast<long long>(l.due->frame - l.behind_from), ms, pace);
        }
    }
    link::Rephase(l, waited);
    if (l.load && l.loading == 0 && l.load->End()) {
        link::LoadOver(l);
    } else if (!l.load && l.arrival && !l.rejoin && l.arrival->head() && !l.behind) {
        const std::optional<session::Tick> next = lockstep.HeardNext(l.arrival->Server().value_or(*l.first));
        if (next && *next > l.arrival->head()->from) { // (who served it, whoever leads: the session's first player may stand elsewhere)
            link::ArrivalOver(l); // (no word: with the group once its leader's copy is not past it)
        }
    }
    // The return (s7-drop-hold): a copy apart asks at once (not in a load); its word set from its head; its offer whole, its
    // mode asked to end (CoopSeamModeLeave).
    if (!l.arrival && !l.load && l.loading == 0 && link::Apart(l)) {
        link::RejoinAsk(l);
    }
    if (l.arrival && l.rejoin) {
        lockstep.HeardLeaves(l.arrival->TakeLeaving());
    }
    link::TownFrame(l);
    link::MeetDeclined(l);
    link::MeetingFrame(l);
    if (l.arrival && l.rejoin) {
        link::SetWord(l);
    }
    // A return's arrival given up (s7-join-edges): every copy it asked left (their word): nobody to come back to, it plays on
    // alone, they quit (Lockstep::HeardLeaves); or nobody answered for a minute (a cable out, a far copy's load): it asks anew from the next frame,
    // as on its first ask (a return is a copy apart playing on, never a joiner on its loading card: DC1's first wait bounds only
    // that; the review: asked no more, a 70 s cable cut left the copy apart for good).
    if (l.arrival && l.rejoin && l.arrival->GivenUp() != session::Arrival::End::kNone) {
        const bool left = l.arrival->GivenUp() == session::Arrival::End::kLeft;
        coop::LogLine("link: frame %lld: the return's ask given up (%s)\n", static_cast<long long>(lockstep.Next()),
                      left ? "every copy it asked left: it plays on alone" : "nobody answered a minute: it asks anew");
        link::AskOver(l);
    }
    link::Part(l, link::FramePart::kAfter);
    link::StandArmed(l);
    coop::GameFramePartsBegin(); // (the town frame's own parts from here: link_frame_parts.ipp)
}

// The town's event's result, before the game acts on it (EditLoop): a door goes to its opener alone (s9-part-house; DC1
// coop_worlds.cpp CoopWorldsTakeInterior, SplitTo). Every copy knows its taker on this same step. The players of the opener's
// copy step out of the place on every other copy, whose door event is over (nothing loads); on the opener's copy the others
// step out, it parts from the group (Lockstep::Part) and the game takes it in. With nobody else in the place: the game's own.
// In a frame this copy replays its own player's door is one of the group's (DC1 netplay_api.ipp NetplayStarLeaverOut: a replay
// makes the split as the group did, by the schedule, the copy itself in neither side): it stays, as every copy did then.
// A door with a story scene still to come behind it asked everyone first (s9-ready-box; sync-story): those who said yes go with the opener,
// each copy of one that goes as the opener's does (with two such copies and one that stays, each goes in alone and they meet inside).
void CoopSeamTownDoorTaken(int &event_result) {
    link::Link &l = link::g_link;
    const bool asks = l.lockstep && !l.doors_for_all;
    const std::optional<wire::PlayerSet> story = asks ? sync::StoryDoorStepped(event_result) : std::nullopt; // (who goes to the scene)
    const std::optional<PlayerNo> goer = DoorGoer(event_result);
    if (!goer || !l.lockstep || l.doors_for_all) {
        return;
    }
    const wire::PlayerSet goes = story.value_or(wire::PlayerSet::Of(*goer));
    // Everyone said yes to the story scene (SD 144; DC1 FEATURES.md:99 "Story doors ask first"): the game takes every copy in together.
    // (Somebody besides the opener's copy goes: one on its way back is in no body here yet, and its offer is judged in TakeWay.)
    if (story && link::EveryCopyGoes(l, goes) && !link::EveryCopyGoes(l, wire::PlayerSet::Of(*goer))) {
        coop::LogTold(link::g_told, "row: link door player=" + std::to_string(goer->number()) + " takes everyone: a story scene is still to come");
        link::AllGo(l, DoorTo(event_result));
        return;
    }
    // On a copy that stays the opener's body stands until its door's event is over here (DoorStays: the game's END, whose reset lets
    // its lock go in its pass), as a floor question's goer does (LeaveFrame steps it out): out at once, its lock would stay on.
    if (const link::Way way = link::TakeWay(l, *goer, goes, DoorTo(event_result), true); way == link::Way::kStays || way == link::Way::kWaits) {
        event_result = DoorStays();
    }
}

// EventLoop: a script's own jump to another place (a time gate, a door with a script: they ask nothing) is its event's player's alone,
// decided as the event's tick ends on it, on the same step by every copy (s9-jump-apart; DC1 coop_worlds.cpp CoopWorldsTakeScriptExit,
// CoopWorldsTakeExitDecide). On the goer's copy the place's loop takes the jump; on every other the event is over (JumpStays).
// With nobody else in the place it goes by its own, its arrival numbered as any door's, so who follows later by the same door meets it.
int CoopSeamEventJump(int (*once)(), int *request) {
    link::Link &l = link::g_link;
    if (!link::g_jump_look.inside && link::EndingSentTo() == link::EndingScene::kLast) { // (its scene's end opens its save menu)
        link::g_jump_look.inside = true;
        *request = once();
        link::g_jump_look = {};
        *request = link::EndingSaveAsked() ? state::EndingSaveRequest(*request) : *request;
        return 1;
    }
    if (link::g_jump_look.inside || (!l.lockstep && !EventScriptOf())) {
        return 0;
    }
    const long long began = transport::Endpoint::NowMs();
    link::g_jump_look.inside = true;
    *request = once();
    link::g_jump_look = {};
    TalkJumps(*request); // (a player's own talk: its jump is judged as any event's)
    if (!l.lockstep) {
        return 1;
    }
    const std::optional<Jump> jump = JumpAsked(*request);
    if (!jump || l.doors_for_all) {
        return 1;
    }
    const wire::PlayerSet goes = wire::PlayerSet::Of(jump->goer);
    const bool            alone = link::EveryCopyGoes(l, goes);
    const long long ran = transport::Endpoint::NowMs();
    const int       unread = state::ScriptsReadInPlay();
    const bool      story = (!alone || story_call::AnyApart()) && JumpToStory(*jump, *request);
    const int       read = state::ScriptsReadInPlay() - unread;
    const long long asked = transport::Endpoint::NowMs();
    if (story && story_call::RefusedApart(jump->goer, -3000 - jump->goer.number(), EventStart(jump->goer, EventNumberNow()))) { // (players apart: refused, as DC1 W:20198 its exit)
        coop::LogTold(link::g_told, "row: link jump player=" + std::to_string(jump->goer.number()) + " refused: a story scene is still to come and players are apart");
        *request = JumpStays();
        return 1;
    }
    if (story && !alone) { // (everyone of the session here: all go together, as DC1's script exit keeps a pair together)
        coop::LogTold(link::g_told, "row: link jump player=" + std::to_string(jump->goer.number()) + " takes everyone: a story scene is still to come");
        link::SayWayIn(l, jump->goer, wire::PlayerSet::All());
        link::AllGo(l, jump->door);
        return 1;
    }
    const link::Way way = link::TakeWay(l, jump->goer, goes, jump->door, false, true);
    coop::LogTold(link::g_told, "row: link jump player=" + std::to_string(jump->goer.number()) + (way == link::Way::kStays ? " goes, this copy stays" : " goes, with this copy"));
    const long long parted = transport::Endpoint::NowMs();
    if (way == link::Way::kStays) {
        *request = JumpStays();
    }
    coop::LogTold(link::g_told, "row: link jump ms event=" + std::to_string(ran - began) + " story=" + std::to_string(asked - ran) + " way=" +
                                    std::to_string(parted - asked) + " stays=" + std::to_string(transport::Endpoint::NowMs() - parted) + " disk=" + std::to_string(read));
    return 1;
}

// LoadDungeonMapFile, before its load starts: the load is of the save's floor (sync FloorLoading: its record's key), from the town
// or from another floor (s9-come-along: a floor-to-floor load stays in the dungeon's loop, so PortNextLoopNo never names it).
void CoopSeamLoadFloor() {
    if (link::g_on_floor_load != nullptr) {
        link::g_on_floor_load();
    }
    sync::FloorLoadTold(true);
    before::FloorLoads();
}

// EditMapJump, EditGotoInterior, EditExitInterior, before each load starts: the load is of a town's place (sync PlaceLoading: its record's
// key, as a floor's; s9-town-record), untold with a floor's at the load's end.
// (by the group's own frame and world, so every copy of it holds the same event; with every seat taken nobody is to come, and nothing is held)
void CoopSeamTownEventStarts() {
    link::Link &l = link::g_link;
    const bool  to_come = l.lockstep && !l.start.session.Without(l.lockstep->members().Now().in).empty();
    const bool  spot = SpotSceneAsked(to_come); // (asked in every step: it knows the last one's)
    const bool  goers = l.lockstep && l.town_loaded && l.goers.any() && !l.scene_anchor; // (with an anchor they come in by it: AwaitScene. several copies go to the scene here, each by itself: one starts it, the others come in to it)
    if (goers && l.goers.HoldsBack(l.standings, [&](PlayerNo player) { return l.lockstep->Sees(player); }, [&](PlayerNo player) { return l.lockstep->Quit(player); })) {
        l.put_off = PutSceneOff(); // (none asked for: nothing to hold back, and it asks to be taken in all the same)
        coop::LogTold(link::g_told, "row: link scene put off next=" + std::to_string(l.lockstep->Next()));
        l.town_loaded = false;
        return;
    }
    // (a house's door asks for its event in the walk's own step, as a spot does)
    const bool as_spot = !l.town_loaded || (goers && !SceneShown());
    l.event_held = to_come && (l.town_loaded || spot) && TownBeforeScene(spot && !l.town_loaded, goers).map >= 0 && (as_spot ? HoldSpotScene() : HoldEventAsked());
    l.spot_held = l.event_held && !l.town_loaded;
    l.frame_parts.join_frames = l.spot_held ? link::kJoinFrames : l.frame_parts.join_frames; // (its slow frames are said, as a join's: the state is taken in play)
}

int CoopSeamTownEventHeld() {
    return TakeHeldEvent() ? 1 : 0;
}

void CoopSeamLoadTown(int map_no, int interior_no) {
    sync::TownLoadTold(map_no, interior_no);
    link::g_link.town_loaded = true;
    if (map_no >= 0) {
        state::SceneGoes(); // (a map jump, no house's door: the town's own stay in the pool there)
        scene_place::MapJumps();
    }
    link::g_sub_villagers = false;
    link::g_out_of_house = map_no < 0 && interior_no < 0;
}

// CScene::LoadSubVillager, around its load: the villagers asked for next are the house's or the town part's, no longer the main map's.
void CoopSeamSubVillagers(int sub) {
    link::g_sub_villagers = sub != 0;
}

// CScene::GetNowVillagerTime, its answer made: in a load into a town where a player of another group stands, the villagers that group has
// loaded, day's or night's (its own word), not this hour's. They stay as the place began while anybody is in it, so a comer who loaded the
// other ones held things the place has not, and its state never went in (s10-time-of-day; DC1 NetplayCatchup building_time).
void CoopSeamVillagerTime(int *night) {
    if (!link::g_link.lockstep || !sync::Had().apart.Any()) {
        return;
    }
    const std::optional<PlaceKey> place = sync::PlaceLoading();
    std::optional<PlayerNo>       there;
    if (place && place->floor == 0) { // (its town loaded again: the giver first, who may stand in a house of it, as its record is: LoadRecordStart)
        there = link::AgainRecord(link::g_link, place) != nullptr ? PlayerNo::FromNumber(link::g_link.again.Giver()) : link::StandsAt(*place);
    }
    const PlayerAway              away = there ? SessionRow(*there).away : PlayerAway{};
    const std::uint32_t           loaded = HoursWord::From(away.villagers).Of(PartsWord::From(away.part).rooms, link::g_sub_villagers, PartInGameSlot());
    if (loaded != 0 && *night != static_cast<int>(loaded) - 1) {
        coop::LogTold(link::g_told, "row: link villagers of player=" + std::to_string(there->number()) + " sub=" + std::to_string(link::g_sub_villagers ? 1 : 0) +
                                        " night=" + std::to_string(loaded - 1) + " own=" + std::to_string(*night));
        *night = static_cast<int>(loaded) - 1;
    }
}

// The town a load goes to, with the parts of it the group there has (link_again.ipp RoomsComing) and the load's own, which its player stands in: the first
// by this load, the others after it.
void CoopSeamTownPart(int *map_no) {
    const int                      own = *map_no;
    const std::optional<TownRooms> friends = link::RoomsComing(link::g_link, own), with = friends ? RoomsWithOwn(*friends, own) : friends;
    const std::optional<TownRooms> rooms = with ? with : friends;
    RoomsAsked(rooms.value_or(TownRooms{}), own);
    if (rooms) {
        *map_no = rooms->part[0] != 0 ? rooms->part[0] : kTownOfParts;
    }
    if (friends && !with) { // (no slot for its own: no ground lies where that load puts its player)
        StartsAtTownStart();
    }
}

// A part of the town read beside the play, on the frames it takes: noted into this copy's record, which who comes here loads by. Said once it is whole.
static void PartLoads(int at) {
    if (at == 2) {
        state::PartFileDone();
    }
    if (at == 1) {
        state::LoadRecordBegins();
        return;
    }
    if (at == 2 && link::g_link.endpoint) {
        state::WorldTexturesInOrder(); // (as every load's end)
    }
    if (const std::optional<state::LoadCounted> counted = state::LoadRecordEnds(); counted && at == 2 && link::g_link.lockstep) {
        link::LoadRecordEnd(link::g_link, *counted, true);
    }
}
// ... with the room that part goes into where the game has it, around all of that (players town_parts.hpp).
void CoopSeamPartLoads(int at) {
    if (at == 1) {
        PartRoomStep(at);
    }
    PartLoads(at);
    if (at != 1) {
        PartRoomStep(at);
    }
}

// A mode change's town is loaded, its arrival event not yet run (EditInit): the record ends here, not at the mode change's end, so the
// event's begins are past it on every copy, as a town menu's EditMapJump ends its load before its RunEvent(100). Before, a copy that came
// by a mode change counted the event inside its load (each begin set to the record's numbers) and one that jumped counted it after (job
// 60784: "begun 32 times there and 29 here"). The outer load goes on to CoopSeamLoadEnd, which finds the record ended.
void CoopSeamPlaceLoaded() {
    COOP_ZONE("link: a place loaded");
    link::Link &l = link::g_link;
    if (l.endpoint) {
        state::WorldTexturesInOrder(); // (the arrival event's textures take the next free slots, in one order on every copy: as CoopSeamLoadEnd)
    }
    if (const std::optional<state::LoadCounted> counted = state::LoadRecordEnds(); counted && l.lockstep) {
        link::LoadRecordEnd(l, *counted);
    }
}

// A load starts (the game's load call, on the frame the step decided it): this copy's players at rest by its own word, said by
// its Endpoint's reader thread to every frame message of its group, for every frame the group may take before this copy is out
// (link.hpp).
void CoopSeamLoadStart() {
    COOP_SAY("load starts");
    stands::Load(true);
    GroundLoads(true);
    split::LoadBegins(); // (linked or not: a split screen's window changes its layout in it)
    link::Link &l = link::g_link;
    state::LoadRecordBegins(); // (linked or not: noted, nothing set; a number is set from a group's record alone: LoadRecordStart)
    RoomsOver();
    if (l.endpoint) {
        state::WorldTexturesInOrder(); // (so what this place loads lies in one order on every copy, whatever each loaded before)
    }
    if (!l.lockstep || l.loading++ > 0) {
        return; // (a load inside a load, as EditInit's map jump in a mode change's LoopInit: one load, the outer one's)
    }
    link::StandOver(l); // (a stop just before the load: its word goes on as the load's)
    l.endpoint->InLoad(true); // (it stands for that, and does not hang: session Lockstep::Silent)
    link::LoadNumbers(l);
    coop::SoundShareLoads(true); // (its mixer renders in the frames' ticks: silent till the next)
    ++l.loads;
    l.load_began_ms = transport::Endpoint::NowMs();
    link::LoadRecordStart(l); // (s9-return-in: its arenas count from the group's record where one stands where it goes)
    if (std::exchange(link::g_out_of_house, false)) {
        link::RoomsOutOfHouse(l);
    }
    if (l.rejoin) { // (a return's word is its arrival's: this copy's own group, apart, waits for nobody's load)
        coop::LogLine("link: a load starts before frame %lld while this copy comes back: no load word (its arrival's word speaks)\n",
                      static_cast<long long>(l.lockstep->Next()));
        return;
    }
    if (!l.load) { // (a load in a load's replay: the word that lives goes on)
        l.load = std::make_unique<session::Load>(*l.endpoint, *l.lockstep, l.word_frames);
    }
    coop::LogLine("link: a load starts before frame %lld: this copy's players at rest by its own word from frame %lld while it loads\n",
                  static_cast<long long>(l.lockstep->Next()), static_cast<long long>(l.load->From()));
}

// The load ended: out of it, this copy takes the frames its group took meanwhile at once, its players still at rest by its word
// (Load::Keep); with the group, the word ends (CoopSeamFramePads, Load::End) and its own input counts again from the frame after.
// (a floor's plan is rolled next: link_floor.ipp)
void CoopSeamEventRoll(int range, int *roll) {
    link::FloorRoll(link::g_link, range, roll);
}

void CoopSeamFloorBuild() {
    link::FloorBuild(link::g_link);
}

void CoopSeamLoadEnd() {
    COOP_ZONE("link: a load's end");
    COOP_SAY("load ends");
    stands::Load(false);
    GroundLoads(false);
    split::LoadEnds();
    link::Link &l = link::g_link;
    coop::SoundShareLoads(l.lockstep && l.loading > 1); // (still in the outer one: the end of a load inside a load)
    sync::FloorLoadTold(false); // (a floor's or a town's load is told at each of its calls, before its start)
    if (l.endpoint) {
        state::WorldTexturesInOrder();
    }
    if (l.lockstep) {
        // The place just built (a mode's init, a door's): the players the link took in join it before its first frame's step,
        // on every copy (an arriver's at its anchor's area too), so that step reads the frame's inputs, never a PC's own pad.
        link::JoinTaken(l);
    }
    coop::DoorArrives();
    coop::FloorArrives();
    if (const std::optional<state::LoadCounted> counted = state::LoadRecordEnds(); counted && l.lockstep) { // (an arriver's, linked in it, too)
        link::LoadRecordEnd(l, *counted);
    }
    if (!l.lockstep || l.loading == 0 || --l.loading > 0) {
        return; // (no load said, the link opened in it; or the end of a load inside a load: the outer one goes on)
    }
    l.endpoint->InLoad(false);
    if (l.again.UnderWay()) {
        l.again.Over(); // (its place loaded again: it asks anew)
    }
    l.between = l.between && link::FloorOpens(); // (its place stands: link_leave.ipp)
    const long long ms = transport::Endpoint::NowMs() - l.load_began_ms;
    l.load_ms += ms;
    l.hold.Loaded(transport::Endpoint::NowMs());
    if (!l.load) {
        coop::LogLine("link: the load ended after %lld ms (no word)\n", ms);
        return;
    }
    l.lockstep->Pump(); // (what the group sent meanwhile: whether this copy is behind it)
    l.load->Keep();
    coop::LogLine("link: the load ended after %lld ms: its word said frames through %lld in %lld words so far\n", ms,
                  static_cast<long long>(l.load->word().Through()), l.load->word().words());
    if (l.load->End()) {
        link::LoadOver(l);
    }
}

// The port's crash report begins (crash.cpp Report): this copy's reader thread says nothing more, so its friends let it go at the silence time.
void CoopSeamCrash() {
    g_crashed.store(true);
}

// The event movie's frame loop (event_func.cpp), before each frame's end: the movie plays inside a frame the step runs, on every
// copy, so each of its frames runs the world's ticks (its clock, its sound, the play time), as the platform's pump runs them on a
// headless copy; its frames end when its clock says, so they are as many on every copy (step_time.hpp).
void CoopSeamMovieFrame() {
    if (link::g_link.endpoint) {
        link::g_link.endpoint->GoesOn(); // (no datagram is read till it ends: to a player elsewhere it goes on, session Lockstep::Silent)
    }
    if (link::g_link.lockstep) {
        link::FrameTicks();
    }
}

// PlayEventMovie (event_func.cpp), before anything of it: an ending's movie ends the session (link leave_release.hpp EndingPlays). The last
// ending shown to a player who was in another place is map s60's own event, an early form of the boss's, whose captions miss the movie's
// words: the boss's own stand there instead (players ending_captions.hpp).
void CoopSeamMovieAsked(const char *name, int size, int *captions) {
    const std::string_view movie(name, static_cast<std::size_t>(size));
    if (link::g_link.lockstep) {
        if (link::g_link.scene_kept) {
            link::g_link.scene_kept->closed = true;
        }
        link::g_link.scene_anchor = false; // (it plays inside one frame, which a friend's replay would stand in as long: who comes waits for the scene's end)
        link::EndingPlays(*link::g_link.lockstep, link::g_link.first,
                          movie.ends_with("/end1.mp4")   ? link::EndingScene::kFirst
                          : movie.ends_with("/end2.mp4") ? link::EndingScene::kLast
                                                         : link::EndingScene::kNone);
    } else if (link::EndingSentTo() == link::EndingScene::kLast) {
        *captions = 0; // (s60's own: its English script sets the Spanish ones)
        LastEndingCaptions();
    }
}

// _LOAD_IMG and _SPRITE_SET_TEXTURE (event_func.cpp), the picture's name: the last ending's own for a player taken there (state ending_save.hpp).
void CoopSeamEventPicture(char **name) {
    if (std::string_view(*name).contains("gameover") && !DefeatPicturePast(*name)) {
        coop::LogLine("link: the GAME OVER picture is up: %s\n", *name); // (never in a session: players downs.hpp DefeatPicturePast)
    }
    if (link::EndingSentTo() == link::EndingScene::kLast) {
        *name = state::LastEndingPicture(*name);
    }
    NoteCoursePicture(*name);
}

// _SET_EXIT_FLAG (event_func.cpp), told: the last ending's own end for a player taken there: its save first (state ending_save.hpp). With no
// ending playing it is a loss of the script's own: the group plays on (players downs.hpp SceneLost).
void CoopSeamSceneExit(int *exit) {
    const bool plays_on = link::g_link.lockstep && !link::EndingRuns();
    if (*exit != 0 && (link::EndingSaves() || (plays_on && SceneLost()))) {
        *exit = 0;
    }
}

// MainLoop, at each mode change, the next mode and its argument in place: a copy arriving in its session takes its leader's
// anchor here (its New Game's mode change, the lobby's joiner), its mode the anchor's (link::TakeOffer).
void CoopSeamModeNext(int *loop_no, INIT_LOOP_ARG *arg) {
    COOP_ZONE("link: the next mode");
    coop::SoundShareModeOver();
    link::Link &l = link::g_link;
    if (link::SessionCloseDue() && link::EndingDue() == link::EndingScene::kNone && l.lockstep) {
        link::CloseEnded(l); // (the host quit on the last frame of a mode that ends by itself: no other place is loaded, or saved, first)
    }
    if (link::TakeTitle(loop_no, arg)) {
        return; // (its session over: the title, s7-leave-release)
    }
    if (l.mode_left) {
        ModeExitPad();
    }
    link::AwaitScene(l, *loop_no);
    if (l.rejoin && l.lockstep && l.arrival && l.arrival->Whole() && !l.arrival->head()->state && link::WordsAnswered(l)) {
        (void)link::Return(loop_no, arg); // (a return: whichever mode change comes first once its offer is whole)
    } else if (link::Arriving()) {
        (void)link::TakeOffer(loop_no, arg);
    } else if (l.lockstep && !l.mode_left && !state::AreaMode(*loop_no)) { // (the game itself goes to its title: its player quits)
        (void)link::Quit();
        (void)link::TakeTitle(loop_no, arg);
    }
}

// MainLoop's developer-menu exit asked (GameDeveloperMenuRequested): a return whose offer is whole ends its mode now, in an area
// (a town or a floor: the exit's own cleanup there), once; the next mode is the anchor's (CoopSeamModeNext).
int CoopSeamModeLeave(int mode) {
    link::Link &l = link::g_link;
    if (link::TitleDue(mode)) {
        EndOwnMenuWithMode(); // (the exit's own cleanup in a town ends no menu)
        return 1; // (its session over, its word seen: its mode ends for the title, s7-leave-release)
    }
    // (a copy that comes back to its session mid-game arrives as a return does: s7-join-edges, Start::arrives)
    if (!(l.rejoin || link::Arriving()) || l.mode_left || !l.arrival || !l.arrival->Whole() || l.arrival->head()->state || !state::AreaMode(mode)) {
        return 0;
    }
    if (!link::WordsAnswered(l)) { // (what changed here while apart is its group's first: it plays on until that is heard)
        return 0;
    }
    if (l.lockstep && !sync::ThingsLooked() && link::Alone(l)) { // (a town being built: what was put since the first look; after the mode's end it is not there to see)
        link::FindThings(l, true);
        link::TellKept(l);
    }
    link::EditorsKept(l);
    l.mode_left = true;
    EndOwnMenuWithMode();
    coop::LogLine("link: coming back: its offer whole, this copy's mode %d ends (MainLoop's mode exit)\n", mode);
    return 1;
}

// The game loaded a town from its record (s9-items-by-id): its things followed, on every copy that loads it.
void CoopSeamTownPartsLoaded() {
    sync::ThingsSaid things;
    sync::ThingsTownLoaded(things);
    link::NumberThings(link::g_link, things);
}
