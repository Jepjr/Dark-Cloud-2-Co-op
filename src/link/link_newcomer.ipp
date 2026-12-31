// link_newcomer.ipp: a friend who comes into the session under way (part of link.cpp, included in place: no unit of its own;
// s8-drop-in, setup-decisions 129). Jep, 2026-12-19. DC1's answer: netplay_join.cpp:44 JoinLoadTown (the host's save as it is now,
// loaded by the joiner in a town) and coop_worlds.cpp (it is a world apart from there, and meets).
// Step by step (Link::newcomers, session newcomers.hpp): the host's lobby seats it and makes its link row (TakeArriver), and that copy's input says so;
// kAsks, that taken, on every copy; kSaid, on the leader's, whoever leads, once the friend asks it for an offer: its next input says it comes, as an out "parted" that names its hero (session OutCommand::hero), so every copy of
// the group has it in the Roster, in another place, on one frame, and nobody waits for a frame of its; kTaken, that frame taken: the
// record, the words table and the Roster are of that one frame, so the save is built there (NewcomerBytes) and nothing done between is
// lost or told twice; kOffered, until its copy says where it stands. The friend's copy loads that town as the game's Continue loads a
// save and is a group of its own players from the next frame (StartInTown): no frame is replayed, and it meets whoever stands there by
// the meeting every group has (link_meet.ipp).

// An out taken that brings a friend into the session (session OutCommand::hero): in the Roster, elsewhere, after everyone here.
void NewcomerTaken(Link &l, const session::OutCommand &out, session::Tick frame) {
    const int row = out.player.row();
    if (roster::In(out.player)) { // (its seat's earlier copy died in another place: gone, as any copy that drops)
        ReleaseOut(session::OutCommand{out.player, session::OutWhy::kDropped}, frame, false);
    }
    roster::Apply(roster::Leave{out.player, true}); // (what was kept of it, as it was only elsewhere, is over: another person's row now)
    swap::ModValuesOver(out.player); // (one that dropped and never came back may have left words' values in the row)
    NameProfile(out.player, out.name);
    TakeIntoRoster(l, out.player, out.hero);
    l.took[row] = false; // (no body of its here until it meets this group)
    l.went[row] = true;
    l.left_said[row] = false; // (an earlier copy's of that seat)
    StepOut(out.player, false);
    DoorNumbers(wire::PlayerSet::Of(out.player), 0); // (outdoors, its arrival the newest: whoever stands there was there first)
    RecordToArriver(l, out.player, frame);
    lobby::SessionLine("player " + std::to_string(out.player.number()) + " comes into the game under way at frame " + std::to_string(frame));
}

// The place its anchor starts at is left (TakeWay): by a door, or from town to town, no area starts, so no other is made till a change of mode.
void AnchorLeft(Link &l) {
    l.anchor_left = l.anchor_left || l.offers->AnchorFrom().has_value();
    l.scene_anchor = false;
}

// A friend comes into the story scene that runs (Jep, 12-28; DC1 holds an arriver till it is over: coop_worlds.cpp CoopWorldsHoldFloorStart): by
// the start of the area it opened and every frame since, as the friends of the common Start come. Its copy runs the scene itself behind its
// loading card, so it loads all the scene has, and nobody in it waits. A limit, called that: its rest word speaks for it for kKept frames, so
// one that would replay more than this many waits for the scene's end (a copy needs some 170 frames a second for them; the test PC ran 730).
constexpr session::Tick kSceneReplayMost = 4 * session::kKept;
bool SceneTakes(const Link &l) {
    const std::optional<session::Tick> from = l.scene_anchor ? l.offers->AnchorFrom() : std::nullopt;
    return from && l.lockstep->Next() - *from <= kSceneReplayMost;
}

// A town's scene that starts with no area's start (join-long-scenes): a script's jump to another town and a way from town to town load the town in one
// step and only ask for its event there (editloop.cpp EditMapJump, CScene::RunEvent), so at the boundary after that step the scene is still to begin and
// nothing of it is loaded. The state and the save of that boundary are kept, in the load's own time, and every frame since. A friend's game starts in
// that town by the save, as every newcomer's; it stands there and meets this group as everyone does, and what it is given is that state and the frames:
// its copy runs the scene itself, so it loads all the scene has. Nobody in the scene waits. The limit is SceneTakes'.
// A scene that a player walks into on a spot is the same (join-spot-scenes): it is put off for one step (CoopSeamTownEventStarts), and that boundary is this one.
// In a house too (house-scenes): the friend's game starts before the door in the house's town, as every game, and its player goes in by itself (StartInTown).
void SceneKeptOver(Link &l) {
    if (l.scene_kept) {
        coop::LogTold(g_told, "row: link scene kept over from=" + std::to_string(l.scene_kept->from) + (l.lockstep ? " next=" + std::to_string(l.lockstep->Next()) : ""));
        l.scene_kept.reset();
        if (l.offers) {
            l.offers->DropKept(); // (one on its way in by it keeps its frames: session Offers)
        }
    }
}

bool SceneServes(const Link &l) {
    return l.scene_kept && !l.scene_kept->closed && l.offers && l.offers->KeptFrom() == l.scene_kept->from && l.lockstep->Next() - l.scene_kept->from <= kSceneReplayMost;
}

// A state put here: the scene that runs in it is the giver's kept one, or none (stood 0). This copy cannot give it to others, but its group stands by the
// same name: cut off in the scene, it and the group stood in two places by their words, and the way back was refused till the scene was over.
void KeptSceneHeard(Link &l, std::uint64_t stood, session::Tick from) {
    SceneKeptOver(l);
    l.town_loaded = l.spot_held = false;
    l.goers.Over(); // (its own start of that scene, held back for this, is not to come)
    l.put_off.reset();
    if (stood != 0) {
        l.scene_kept = Link::SceneKept{.from = from, .stood = stood, .closed = true};
    }
}

// Before each frame's input: the scene's state kept if one is about to begin, or let go as it is over.
void KeepScene(Link &l) {
    COOP_ZONE("link: a scene kept");
    const bool jumped = std::exchange(l.town_loaded, false), spot = std::exchange(l.spot_held, false), loaded = jumped || spot;
    if (l.scene_kept && !loaded && l.scene) {
        Link::SceneKept &kept = *l.scene_kept;
        if (kept.packing && kept.packing->done.load()) {
            coop::LogTold(g_told, "row: link scene kept bytes=" + std::to_string(kept.packing->out.size()) + " next=" + std::to_string(l.lockstep->Next()));
            if (l.offers && kept.packing->ok) {
                l.offers->KeptBytes(kept.from, std::move(kept.packing->out));
            }
            kept.packing.reset();
        }
        if (!kept.closed && l.lockstep->Next() - kept.from > kSceneReplayMost && l.offers) {
            kept.closed = true; // (its place stays: who walks the town goes on asking, and is served as the scene ends)
            l.offers->DropKept();
        }
        return;
    }
    SceneKeptOver(l); // (it is over, or went on to another place)
    if (!loaded || !l.scene || !l.offers || !l.due || MeetingWith(l) || l.start.session.Without(l.lockstep->members().Now().in).empty()) {
        return; // (or nobody is left to come)
    }
    const auto        began = std::chrono::steady_clock::now();
    const TownToJoin  town = TownBeforeScene(spot, l.goers.any());
    std::string       why = town.map < 0 ? std::string(JoinWaitLineOf(town.waits).log) : EventReadsUnderWay() ? "a file is being read" : "";
    Link::SceneKept   kept{.from = l.lockstep->Next(), .place = WalkedPlace(state::TownWalked(), 1), .stood = WalkedPlace(state::TownWalked(), 1), .town = town.map};
    if (why.empty()) {
        std::optional<state::Anchor> save = state::MakeTownAnchor(town.map, &why);
        const double                 save_ms = MsSince(began);
        kept.packing = std::make_unique<StateJob>();
        NoteRidepodStreams();
        if (save && state::TakeState(kept.packing->in, nullptr, &why) == state::Take::kMade) {
            session::FrameInput before[kMaxPlayers];
            InputsBefore(l, before);
            kept.save = std::move(*save);
            kept.packing->beside = BesideState(l, kept.place, kept.stood);
            l.offers->KeepState(kept.from, l.lockstep->members().Now(), before);
            coop::LogTold(g_told, "row: link scene kept from=" + std::to_string(kept.from) + " town=" + std::to_string(town.map) + (spot ? " spot" : "") + " save_ms=" + std::to_string(save_ms) +
                                      " ms=" + std::to_string(MsSince(began)));
            kept.packing->Run(PackState);
            l.scene_kept = std::move(kept);
            return;
        }
    }
    coop::LogTold(g_told, "row: link scene not kept next=" + std::to_string(l.lockstep->Next()) + " why=" + why);
}

// Before an area that opens with a story scene: whether its start is kept for a friend, as a seat is free. No other load is made longer.
bool KeepsForScene(const Link &l, int loop_no) {
    bool free = false;
    for (PlayerNo player : AllPlayers()) {
        free = free || (l.start.session.Has(player) && l.newcomers.Unsaid(player));
    }
    return (free || l.goers.any()) && l.offers && SceneOpensArea(loop_no);
}

// A scene that opens the area this copy goes to next, with others who go to it too (session scene_goers.hpp): one before it starts it, and this copy waits
// here, nothing of the area loaded yet, till that one's start of the area is here (CoopSeamModeNext takes it: the one way in, as any friend's who comes into
// a scene). Nobody to wait for any more: it goes on and starts the scene itself, its own start kept for those after it (AreaStart).
void AwaitScene(Link &l, int loop_no) {
    const auto sees = [&](PlayerNo player) { return l.lockstep->Sees(player); };
    const auto quit = [&](PlayerNo player) { return l.lockstep->Quit(player); };
    if (!l.lockstep || l.arrival || !l.goers.any() || !state::AreaMode(loop_no) || !SceneOpensArea(loop_no) || !l.goers.HoldsBack(l.standings, sees, quit, true)) {
        return;
    }
    const long long began = transport::Endpoint::NowMs();
    coop::LogTold(g_told, "row: link scene awaited next=" + std::to_string(l.lockstep->Next()));
    const auto here = [&] { return l.arrival && l.arrival->Whole() && !l.arrival->head()->state && WordsAnswered(l); };
    while (!here() && l.goers.Step(transport::Endpoint::NowMs(), l.standings, sees, quit, l.arrival && l.arrival->head())) {
        l.standings.PassOver(l.goers.passed());
        l.lockstep->Stand();
        l.lockstep->settings().waiting(); // (its ask said again; its window closed)
        StandingFrame(l);
        MeetingFrame(l);
        if (l.arrival && l.arrival->GivenUp() != session::Arrival::End::kNone) {
            AskOver(l);
        } else if (!l.arrival && Apart(l)) {
            RejoinAsk(l);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const bool comes = here();
    if (!comes && l.meeting) {
        MeetingEnds(l, "nobody to come in to");
    }
    coop::LogTold(g_told, "row: link scene " + std::string(comes ? "comes" : "starts here after all") + " ms=" + std::to_string(transport::Endpoint::NowMs() - began));
    if (comes) {
        l.goers.Over();
    }
}

// The leader's copy: one of the common Start whose first ask is heard only after that comes as any friend who comes later, by the town's save.
// Before, it was offered an anchor to come and stood on its loading card till this copy's next change of mode, however long. An event or a scene
// here now: its ask waits, looked at anew every half second (a look runs the town's arrival script).
constexpr session::Tick kTownLook = 15;
bool ComesByTown(Link &l, PlayerNo arriver) {
    // (one that asks from a place plays there already: no first ask, and no town's save for it)
    if (!l.anchor_left || l.offers->AnchorFrom() || l.offers->PlaceOf(arriver) != 0) {
        return false;
    }
    const int town = l.lockstep->Next() % kTownLook == 0 ? JoinTown().map : -1;
    if (town >= 0) {
        l.newcomers.ByTown(arriver);
        l.join_town = town;
        coop::LogTold(g_told, "row: link first ask by town player=" + std::to_string(arriver.number()) + " town=" + std::to_string(town) +
                                  " next=" + std::to_string(l.lockstep->Next()));
    }
    return true;
}

// The leader's copy: the hero an arriver is to come in as, its pick first; nothing while each is another player's, one whose coming is said and
// not taken yet among them (two said in the same frames would else be given the same one).
std::optional<Character> HeroToOffer(const Link &l, PlayerNo arriver) {
    const std::optional<Character> character = roster::FreeCharacter(arriver, l.start.heroes[arriver.row()].value_or(Character::Hero(GameHeroNow())));
    for (PlayerNo player : AllPlayers()) {
        const bool said = l.newcomers.Of(player) == Newcomer::kSaid || l.offers->Offered(player);
        if (player != arriver && said && !roster::In(player) && character && l.start.heroes[player.row()] == character) {
            return std::nullopt;
        }
    }
    return character;
}

// Every copy, on the frame it is taken: a friend a lobby seated (that lobby's copy made its row as it did: TakeArriver). Nothing of its seat's last player goes on.
void SeatedHeard(Link &l, const session::SeatedCommand &who, PlayerNo sender) {
    const int row = who.player.row();
    l.start.heroes[row] = who.hero;
    l.start.names[row] = who.name;
    l.join_town = who.town;
    l.back_there[row] = who.back;
    if (l.start.own.Has(sender)) {
        return;
    }
    if (l.offers) {
        l.offers->Done(who.player);
    }
    RecordGone(l, who.player);
    l.refused_there[row] = {};
    coop::LogLine("link: player %d comes into the game under way, seated by player %d's lobby\n", who.player.number(), sender.number());
}

// Whether an arriver's first ask waits for its lobby to say who it is (session Newcomers::Unsaid).
bool SaidFirst(const Link &l, PlayerNo arriver) {
    return l.newcomers.Unsaid(arriver) && l.offers->SaidBy(arriver).standing.count == 0;
}

// The leader's copy: whether an arriver that asked is a friend new in the session, its coming said with this input (never an In).
bool NewcomerSaid(Link &l, PlayerNo arriver, std::vector<session::Command> &commands) {
    if (SaidFirst(l, arriver)) {
        return true;
    }
    if (l.newcomers.Of(arriver) == Newcomer::kAsks) {
        if (SceneTakes(l)) {
            return false; // (it comes into the scene: MakeOffers)
        }
        if (SceneServes(l)) {
            l.join_town = l.scene_kept->town; // (it comes into the scene from its town: KeepScene)
        }
        if (l.join_town < 0) { // (seated to come into a scene that is over, or too long by now: a town as soon as the game names one)
            l.join_town = l.lockstep->Next() % kTownLook == 0 ? JoinTown().map : -1;
            if (l.join_town < 0) {
                return true;
            }
        }
        const std::optional<Character> character = HeroToOffer(l, arriver);
        if (character) { // (none free: every hero another player's; it waits)
            l.newcomers.Said(arriver);
            l.start.heroes[arriver.row()] = character;
            commands.push_back(session::Make(session::OutCommand{arriver, session::OutWhy::kParted, -1, character, l.start.names[arriver.row()]}));
        }
    }
    return l.newcomers.Of(arriver) != Newcomer::kNone;
}

// What a friend's town is loaded by (s14-friend-meets-host): the host's group, and any other, may stand in that town, and the friend is to
// take the state of who was there first; so its town is to count its arenas from that copy's load record, as every later load into a place
// somebody stands in does (link_floor.ipp LoadRecordStart). It has heard of neither as its town loads: where the host's group stands is said
// by words after its lockstep began, and the record comes on a channel its load does not wait for. So both go with the save. Before, the
// friend's loads counted from its own history: alike only where both copies had loaded the same places as often, else the state was
// refused and the two stood side by side in two games for good.
// The rows of where everyone stands, the host's own group too.
void TownRows(const Link &l, PlayerAway (&rows)[kMaxPlayers]) {
    const wire::PlayerSet group = l.lockstep->members().Now().in;
    for (PlayerNo player : AllPlayers()) {
        const bool here = group.Has(player);
        rows[player.row()] = here ? sync::StandsAs(player) : SessionRow(player).away;
    }
}

// The record of who stands first where the friend starts: that player's number, then its copy's record; no bytes: nobody stands there, or
// their record was never heard whole here.
std::vector<unsigned char> TownRecord(Link &l, PlayerNo comer, const PlayerAway (&rows)[kMaxPlayers], const PlaceKey &start) {
    const wire::PlayerSet         group = l.lockstep->members().Now().in;
    const std::optional<PlayerNo> there = FirstThere(rows, group.With(PartedFrom(l)).Without(wire::PlayerSet::Of(comer)), start);
    if (!there) {
        return {};
    }
    const state::LoadRecord *const record = group.Has(*there) ? &state::OwnLoadRecord() : RecordHeardOf(l, *there).Whole();
    std::vector<unsigned char>     bytes = record != nullptr ? state::LoadRecordPiece(*record) : std::vector<unsigned char>{};
    if (bytes.empty()) {
        coop::LogTold(g_told, "row: link join record none player=" + std::to_string(there->number()) + " why=" + (record != nullptr ? "it is empty" : "not heard whole here"));
    } else {
        bytes.insert(bytes.begin(), static_cast<unsigned char>(there->number()));
    }
    return bytes;
}

// The friend's copy, before it takes the save's mode: the load under way counts from the record the save brought, and so does the town's
// own load after it, which finds who stands there by the rows (GroupRecord).
void TownRecordTaken(Link &l, const std::vector<unsigned char> &rows) {
    const auto                    parts = SizedParts(rows);
    const auto                    part = parts ? parts->back() : std::span<const unsigned char>();
    const std::optional<PlayerNo> whose = part.empty() ? std::nullopt : PlayerNo::FromNumber(part[0]);
    if (!whose) {
        coop::LogTold(g_told, std::string("row: link join record none why=") + (part.empty() ? "the save brought none" : "it names no player"));
        return;
    }
    const std::optional<state::LoadRecord> record = state::ReadLoadRecordPiece(part.data() + 1, part.size() - 1);
    if (!record || record->load == 0) {
        coop::LogTold(g_told, "row: link join record none player=" + std::to_string(whose->number()) + " why=it does not read");
    } else {
        coop::LogTold(g_told, "row: link join record player=" + std::to_string(whose->number()) + " load=" + std::to_string(record->load) +
                                  " arenas=" + std::to_string(record->arenas.size()));
        RecordHeardOf(l, *whose).Given(*record);
        state::LoadRecordCounts(&*record);
    }
}

// A friend whose copy was gone on a floor comes back beside this group while it is on that same build of it, any other friend in the town (back-beside-host).
// DC1's answer: netplay_join.cpp:12 JoinLoadNoteDropOf, :30 JoinLoadException, by the player's number: one who dropped, never one who quit.
void NoteDroppedOn(Link &l, const session::OutCommand &out) {
    if (roster::Of(out.player).state == roster::Member::kGone && roster::GoneByte(out.player) == 0) {
        return; // (dropped already: this out frees the hero kept for it as its new copy comes, and the note is for that copy)
    }
    const PlayerAway &there = SessionRow(out.player).away;
    const bool        with = out.why == session::OutWhy::kDropped && CurrentPlace() == Place::kDungeon && !there.away && there.floor != 0;
    l.dropped_on[out.player.row()] = with ? std::optional(Link::FloorBuilt{there.floor, there.build}) : std::nullopt;
}

// That floor, as its save is to begin there; none: it left another, this group is on it no more, or it is somebody else.
std::optional<PlaceAhead> FloorAgain(const Link &l, PlayerNo player) {
    const std::optional<Link::FloorBuilt> &left = l.dropped_on[player.row()];
    const PlayerAway                      &here = SessionRow(*LowestOf(l.start.own)).away;
    if (!left || !l.back_there[player.row()] || CurrentPlace() != Place::kDungeon || here.floor != left->floor || here.build != left->build) {
        return std::nullopt;
    }
    return FloorOfRecord(left->floor);
}

// ... and its save, once the frame that takes it is the one in hand: built, packed and offered between two steps.
void NewcomerBytes(Link &l) {
    COOP_ZONE("link: a newcomer's bytes made");
    for (PlayerNo player : AllPlayers()) {
        if (!l.offers || !l.newcomers.Builds(player, l.lockstep->members().Now().leader)) {
            continue;
        }
        const auto began = std::chrono::steady_clock::now();
        const bool early = SceneServes(l); // (into the scene that runs: by the save of its start, as the town of that state was built)
        const int  town = early ? l.scene_kept->town : JoinTown().map; // (a scene began since it was taken: the town it was taken for)
        l.join_town = town >= 0 ? town : l.join_town;
        const auto                   document = std::chrono::steady_clock::now();
        std::string                  why;
        const std::optional<PlaceAhead> floor = early ? std::nullopt : FloorAgain(l, player);
        std::optional<state::Anchor> anchor = early ? std::optional(l.scene_kept->save) : floor ? state::MakeFloorAnchor(floor->stage, floor->floor, &why) : state::MakeTownAnchor(l.join_town, &why);
        if (!anchor) {
            if (!std::exchange(l.no_save_said, true)) {
                coop::LogLine("link: frame %lld: no save for player %d yet: %s\n", static_cast<long long>(l.due->frame), player.number(), why.c_str());
            }
            continue;
        }
        l.no_save_said = false;
        const double document_ms = MsSince(document);
        PlayerAway rows[kMaxPlayers];
        TownRows(l, rows);
        const std::vector<unsigned char> record = TownRecord(l, player, rows, floor ? PlaceKey{.floor = l.dropped_on[player.row()]->floor} : TownKeyAhead(l.join_town, -1));
        anchor->coop = RowsBytes(l, sync::AwayBytes(rows), &record);
        std::vector<unsigned char> bytes = state::AnchorBytes(*anchor);
        const std::size_t          size = bytes.size();
        const session::OfferHead   head = l.offers->MakeTown(player, l.due->frame + 1, l.lockstep->members().Now(), std::move(bytes), FarLink(l, player), early);
        l.comings.Offered(player, SessionRow(player).away.number); // (its first word of where it stands is this arrival's: HeardWhere)
        l.newcomers.Offered(player);
        if (floor) {
            coop::LogTold(g_told, "row: link join beside player=" + std::to_string(player.number()) + " dungeon=" + std::to_string(floor->stage) + " floor=" + std::to_string(floor->floor));
        }
        l.offer_from = head.from;
        char line[160];
        std::snprintf(line, sizeof line, "row: link join save ms=%.1f document_ms=%.1f bytes=%zu town=%d from=%lld", MsSince(began), document_ms, size, l.join_town,
                      static_cast<long long>(head.from));
        coop::LogTold(g_told, line);
    }
}

// Its offer is done once its copy said where it stands, or asks to meet this group; on the other copies, which made none, its coming is.
void NewcomersDone(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        const Newcomer step = l.newcomers.Of(player);
        if ((step != Newcomer::kOffered && step != Newcomer::kTaken) ||
            (SessionRow(player).away.stands == 0 && (step == Newcomer::kTaken || l.offers->Offered(player)))) {
            continue;
        }
        l.newcomers.Done(player);
        l.offers->Done(player);
        SayJoined(player);
        coop::LogTold(g_told, "row: link join done player=" + std::to_string(player.number()) + " next=" + std::to_string(l.lockstep->Next()));
    }
}

// Whether a player of the session may ask for an anchor: one whose copy has a link row and that is not coming by a town.
bool AsksAnchors(const Link &l, PlayerNo player) {
    const roster::Entry row = roster::Of(player);
    const bool          dropped = row.state == roster::Member::kGone && !row.said_quit; // (it may come back by itself)
    return l.newcomers.Of(player) == Newcomer::kNone && !l.newcomers.Waits(player) && (dropped || !l.newcomers.Unsaid(player)) &&
           std::ranges::any_of(l.start.peers, [&](const Peer &peer) { return peer.reaches.Has(player); });
}

// The friend's copy. The rows its save brought are the leader's: here its own players are the ones in the place, everyone else elsewhere.
void NewcomerRows(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        const bool own = l.start.own.Has(player);
        l.took[player.row()] = own;
        l.went[player.row()] = !own && roster::In(player);
        SessionRow(player).away.away = l.went[player.row()];
    }
    l.words.behind.clear(); // (the leader's last look: what it lacks is the leader's to tell)
}

// At its town's start: its lockstep, a group of its own players from the frame after the save's, its first frame taken as an opening's.
// floor: on the floor its friends are on instead, which its opening loads next, as theirs was built (FloorBuild).
void StartInTown(Link &l, const session::OfferHead &head, bool floor) {
    const session::Arrival::Counts asked = l.arrival->counts();
    l.endpoint->SetAnswer(transport::Endpoint::Duty::kRest, nullptr);
    l.arrival.reset();
    l.arrival_word.reset();
    l.word.reset();
    l.had_offer = head.number;
    session::LockstepSettings settings = Settings(l.start);
    settings.start = settings.own_from = head.from;
    wire::PlayerSet elsewhere;
    session::Group  own;
    own.in = l.start.own;
    own.leader = LowestOf(own.in);
    for (PlayerNo player : AllPlayers()) {
        elsewhere = l.went[player.row()] ? elsewhere.With(wire::PlayerSet::Of(player)) : elsewhere;
        own.pads_from[player.row()] = own.in.Has(player) ? head.from + settings.delay : 0;
    }
    settings.parted = elsewhere;
    l.lockstep = std::make_unique<session::Lockstep>(*l.endpoint, *l.ctl, session::Members(own, head.from), std::move(settings));
    l.words.kept_looks.Begin(head.from);
    l.beside = floor ? head.group.in.Without(l.start.own) : wire::PlayerSet();
    for (PlayerNo player : AllPlayers()) {
        const PlayerAway &said = SessionRow(player).away; // (as its save was built: only a word since says that they left. TownFrame)
        l.said_before[player.row()] = l.beside.Has(player) ? session::SaidPlace{said.stands, said.number} : l.said_before[player.row()];
    }
    // Its town's load is the arrival every copy numbered at its out (NewcomerTaken): never a second (LoadNumbers), or its word says
    // a later one than the group has, which the leader reads as gone on and serves no more (HeardWhere).
    l.numbered = true;
    l.offers = std::make_unique<session::Offers>(*l.endpoint, l.start.own, l.start.session);
    // (by the save of a scene's start its world lacks what the group did since: marked, so that it asks, and never serves its older world to anyone)
    ChangeApart(l, {ApartStep{.kind = ApartStep::Kind::kCut, .players = elsewhere.bits(), .stale = head.early}}, head.from, [](const ApartRecord &) {});
    // (into a scene in a house: in by its door, once, as after a town loaded again from inside one; link_again.ipp AgainFrame. No other friend is taken into a house)
    if (const std::optional<PlayerNo> giver = head.early ? head.group.leader : std::nullopt) {
        l.back_inside.Asked(*giver, SessionRow(*giver).away.house);
        l.back_inside.Loads();
    }
    LookFrom(l, own.in, head.from);
    coop::LogTold(g_told, "row: link join town from=" + std::to_string(head.from) + " replayed=" + std::to_string(l.replayed) + " asks=" + std::to_string(asked.asks) +
                              " ms=" + std::to_string(transport::Endpoint::NowMs() - l.arrival_began_ms));
    ::CoopSeamFramePads();
    SayRecord(l, RecordHearers(l));
}
