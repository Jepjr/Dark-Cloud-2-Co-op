// link_state.ipp: a return by the state as it is now (s8-state-offer): the leader's take and pack, the taker's unpack and put (part
// of link.cpp, included in place: no unit of its own). Jep, 2026-12-15. DC1's SnapshotQuietTick, SnapJobRun, SnapJobPoll, SnapUnpackStart.

constexpr std::size_t kMostPad = 1u << 16;

// Beside the packed set, what of the world lies outside it: the place it is of, the pad block, whom the link took in, who stands in an
// event they went from (session stands_on.hpp), the own statics' world values, the session settings, what each player's body loads from,
// whether this copy is in the field (no event or scene), who was in the group as the scene that runs began (none: no scene), the kept bags
// (as in RowsBytes), the words this copy keeps and its last look's place (the table of those in is SHARED: in the set), its load record
// (s9-record-with-join), what other mods registered (state mod_door.hpp), as their values are in the set by address, and the characters
// the players' own events loaded (players event_loads.hpp).
// place: the one a taker is to stand in, its own (PlaceHere) but for a state kept for a scene's comers (KeepScene).
// stood: as what the group's standing names its place while a kept scene runs, 0 when none does: the taker's copy says the same (KeptSceneHeard).
std::vector<unsigned char> BesideState(const Link &l, std::uint64_t place, std::uint64_t stood) {
    const std::string                pad = state::PadText();
    const std::vector<unsigned char> statics = OwnStaticsWorld(), settings = SessionSettingsBytes(), worn = BodiesWorn(), bags = BagsCarried(),
                                     kept = l.words.kept.Bytes(), behind = LookBehind(l),
                                     record = state::LoadRecordPiece(state::OwnLoadRecord());
    const std::string                listed = mods::Listed();
    const std::vector<unsigned char> mods(listed.begin(), listed.end()), events = EventLoadsNow();
    wire::Growing                    w; // (its size is what is written: no sum beside it to forget a part in)
    w.put(place);
    w.put(stood);
    w.put(static_cast<std::uint8_t>(PartHere()));
    w.put(static_cast<std::uint32_t>(pad.size()));
    w.bytes(pad.data(), pad.size());
    session::PlaceRows::Write(w, l.took, l.stands);
    w.bytes(statics.data(), statics.size());
    w.bytes(settings.data(), settings.size());
    w.bytes(worn.data(), worn.size());
    for (const bool mid : BodiesMidPlace()) {
        w.put(static_cast<std::uint8_t>(mid ? 1 : 0));
    }
    w.put(static_cast<std::int8_t>(state::PrizeTable()));
    w.put(static_cast<std::uint8_t>(state::StartedByLoad() ? 1 : 0));
    w.put(static_cast<std::uint8_t>(FieldAlone() ? 1 : 0));
    w.put((l.scene ? l.scene_with : wire::PlayerSet()).bits());
    for (const std::vector<unsigned char> *sized : {&bags, &kept, &behind, &record, &mods, &events}) {
        w.sized(*sized);
    }
    return w.Taken();
}

// Whether this copy's own player has its menu or pause up. The state is taken all the same (DC1: a menu holds no join off): what
// the menu has is this copy's own and in no state (own_textures.hpp, snapregions.txt); a scene and a script's talk are in the set.
bool OwnMenuUp(const Link &l) {
    const auto players = AllPlayers();
    return std::any_of(players.begin(), players.end(),
                       [&](PlayerNo player) { return l.start.own.Has(player) && (OwnRow(player).menu.open || OwnRow(player).menu.paused); });
}

// The leader's copy: whether a state is made for this arriver. One that did not go in there is followed by another at once, as the
// world then is (DC1's refused state: its kept log from its start, netplay_stateset.cpp:2330; none is kept here past an anchor, and
// the next anchor is the next area start's, which a floor may not reach for minutes). How often: state StateTries (load_again.hpp).

// What this copy has loaded, and whether an event or a scene runs here: what one made is in no use once it is over, and nothing loads then.
std::uint64_t GivesNow() {
    return state::LoadedNow() + (FieldAlone() ? 1 : 0);
}

// After each step, on every copy, whoever leads, before the frame's joins and outs: who was in the group on the frame a scene began. So every
// copy of a group has the same set, and one that comes to lead in the middle of a scene knows it. A copy that takes a state in a scene takes
// the giver's set with it (BesideState); it was in that set itself, or it would have waited. One that comes by an anchor steps the group's
// frames from an area's start, and looks at each.
void SceneLook(Link &l) {
    const bool runs = SceneRuns();
    if (runs && (!l.scene || l.town_loaded)) { // (a town's place just loaded: a scene there is another than the door's event that led to it, and has things of its own)
        l.scene_with = l.lockstep->members().Now().in.Without(PlayersOf(sync::Had().apart.Parted())); // (one gone by a door is a member until its out is taken)
    }
    l.scene = runs;
    l.scene_anchor = l.scene_anchor && runs && !OwnEventsAlone();
}

session::Barred StateMayFit(Link &l, PlayerNo arriver, bool refused) {
    if (l.goers.waits()) { // (this copy's world is to be another's in a moment, or its own scene is to start: nobody is given it as it is between)
        return {.scene = true};
    }
    RefusedThere   &there = l.refused_there[arriver.row()];
    const long long now = transport::Endpoint::NowMs();
    there.tries.At(PlaceHere(), RecordHeardOf(l, arriver).Newest());
    if (refused) { // (session CountsAsRefused: not a return that a cut ended)
        const session::Offers::AskSays said = l.offers->SaidBy(arriver);
        there.tries.Refused(now, there.taken, said.loaded); // (an event may have ended since the take)
        coop::LogLine("link: player %d's copy did not take the state it was given (refusal %d here): %s\n", arriver.number(), there.tries.Times(), said.why.empty() ? "no reason said" : said.why.c_str());
        there.in_scene = there.taken_in_scene;
    }
    // A scene here has its things in use: who was not here as it began has none of them, so it waits for the scene's end and no take is made
    // for nothing on this frame. Who was, and was cut off since, has them, and may stand in that scene still, where no press of the player
    // it is of reaches it: it is offered a state in the scene, and
    // after one refused there no other till the scene ends.
    // A player's own event bars nobody: the comer loads its things itself; one that could not waits for that event's end too.
    const bool was_here = l.scene_with.Has(arriver);
    there.in_scene = there.in_scene && SceneRuns();
    if (SceneRuns() && (there.in_scene || (ComesByMeeting(l, arriver) && !was_here && !OwnEventsAlone()))) {
        return {.scene = true, .refused = there.tries.Times() >= state::StateTries::kAtOnce};
    }
    return {.refused = there.tries.Bars(now, there.tries.Times() > 0 ? GivesNow() : 0, l.offers->SaidBy(arriver).loaded)};
}

// A giver's set packed with what lies beside it, on a thread of its own.
bool PackState(StateJob &work) {
    std::vector<unsigned char> packed;
    if (work.step == StateJob::Step::kList && !state::SnapshotPageList(work.base ? *work.base : work.in, work.list, &work.pages)) {
        return false;
    }
    if (work.step == StateJob::Step::kSince && !state::SnapshotSince(work.in, *work.base, work.list, &work.pages, &work.needed)) {
        return false;
    }
    state::SnapshotPack(work.step == StateJob::Step::kState ? work.in : work.list, packed);
    std::vector<unsigned char> bytes(4 + work.beside.size() + packed.size());
    wire::Writer               w(bytes.data(), bytes.size());
    w.put(static_cast<std::uint32_t>(work.beside.size()));
    w.bytes(work.beside.data(), work.beside.size());
    w.bytes(packed.data(), packed.size());
    work.out = std::move(bytes);
    return w.ok();
}

// The inputs of the frame just stepped: those before the next one (an offer's head).
void InputsBefore(const Link &l, session::FrameInput (&before)[kMaxPlayers]) {
    for (PlayerNo player : AllPlayers()) {
        before[player.row()] = l.due ? l.due->players[player.row()].input : session::FrameInput{};
    }
}

// The leader's copy, at its frame's input: the state before the next frame taken and offered (head), or nothing yet (the one frame a
// menu opens in,
// another arriver's being packed, an event, a player's own or everyone's, reading its files: EventReadsUnderWay); false: this copy's set cannot be given.
bool OfferState(Link &l, PlayerNo arriver, session::Tick pads_from, std::optional<session::OfferHead> *head) {
    COOP_ZONE("link: a state taken for an offer");
    if (l.offer_waits && !std::exchange(l.offer_waited, true) && g_told) {
        g_told("row: link offer waits next=" + std::to_string(l.lockstep->Next()));
    }
    if (l.offer_waits) { // (a test's: the take made ready meanwhile, so it is of the very frame the row lets it go in)
        if (!l.packing) {
            state::TakeStateReady(l.ready);
        }
        return true;
    }
    if (EventReadsUnderWay() || ChaseBombBusy()) {
        return true; // (before the take is made ready: made ready then, it would grow old meanwhile)
    }
    if (l.packing || BodyBuilds() || state::MenuOpening() || !state::TakeStateReady(l.ready)) { // (the take made ready beside the game first)
        return true;
    }
    const auto  began = std::chrono::steady_clock::now();
    auto        job = std::make_unique<StateJob>();
    std::string why;
    NoteRidepodStreams();
    if (const state::Take take = state::TakeState(job->in, std::exchange(l.ready, nullptr), &why); take != state::Take::kMade) {
        coop::LogLine("link: no state to offer: %s\n", why.c_str());
        l.state_off = l.refused_there[arriver.row()].tries.NotTaken(take, transport::Endpoint::NowMs(), GivesNow(), l.offers->SaidBy(arriver).loaded);
        return false;
    }
    l.refused_there[arriver.row()].taken = GivesNow();
    l.refused_there[arriver.row()].taken_in_scene = SceneRuns();
    // (told from the state given ahead, when its arriver has that one; none refused there: a whole one follows then, or its pages)
    Link::Given &given = l.given[arriver.row()];
    const bool   since = given.set && l.offers->AheadBase(arriver) == given.number && PagesOver(l, arriver);
    const bool   by_pages = !since && PagesOver(l, arriver);
    job->step = since ? StateJob::Step::kSince : by_pages ? StateJob::Step::kList : StateJob::Step::kState;
    if (since) {
        job->base = given.set;
        given.used = true;
    }
    session::FrameInput before[kMaxPlayers];
    InputsBefore(l, before);
    *head = l.offers->MakeState(arriver, pads_from, l.lockstep->Next(), l.lockstep->members().Now(), before, by_pages, FarLink(l, arriver), since ? given.number : 0);
    job->player = arriver;
    job->number = (*head)->number;
    job->beside = BesideState(l, PlaceHere(), l.scene_kept ? l.scene_kept->stood : 0);
    const double held_ms = MsSince(began);
    coop::LogLine("link: the state before frame %lld taken for player %d: %zu bytes, this thread held %.1f ms%s\n",
                  static_cast<long long>(l.lockstep->Next()), arriver.number(), job->in.size(), held_ms, OwnMenuUp(l) ? ", this copy's own menu up" : "");
    job->Run(PackState);
    l.packing = std::move(job);
    return true;
}

// Each frame: a pack done is the offer's.
void StatePacked(Link &l) {
    COOP_ZONE("link: a packed state sent");
    PagesDue(l);
    if (!l.packing || !l.packing->done.load()) {
        return;
    }
    if (PagesPacked(l, *l.packing)) {
        l.packing.reset();
        return;
    }
    coop::LogLine("link: offer %u's state packed: %zu bytes in %.1f ms on a thread of its own\n", l.packing->number, l.packing->out.size(),
                  l.packing->ms);
    if (l.packing->step == StateJob::Step::kSince) {
        coop::LogLine("link: offer %u: %zu of %zu pages changed since the state given ahead\n", l.packing->number, l.packing->needed, l.packing->pages);
    }
    if (l.offers) {
        l.offers->StateBytes(*l.packing->player, l.packing->number, std::move(l.packing->out));
    }
    l.packing.reset();
}

// Before a put: the bodies that changed while this copy was apart loaded as the giver's (players BodiesAsGiver), in this copy's own
// world, by its loop's next hero change block. Not waited for past kLoadFrames: a scene of this copy's own holds that block off.
constexpr int kLoadFrames = 60;
constexpr int kReadFrames = 30;

void BodiesOver(Link &l) {
    if (l.bodies.arenas) {
        LoadAtHeroChange(nullptr);
        l.bodies = {};
    }
}

// A return's state let go, gone in or not, and with it the load that reads its bytes: the one way either ends.
void StateOver(Link &l) {
    BodiesOver(l);
    BodiesForStateOver();
    EventLoadsOver(std::exchange(l.events_ahead, {}));
    l.unpacking.reset();
}

// The block did not run: no state whose bodies load here goes in before it does, so till then this copy names no place (StandsHere)
// and is given none; it is no try of the leader's count (MakeOffers).
void BodiesWait(Link &l) {
    BodiesOver(l);
    l.bodies_wait = true;
    LoadAtHeroChange([&l](const HeroChange &) {
        l.bodies_wait = false;
        coop::LogLine("link: coming back: bodies load here again: a state asked for\n");
        return true;
    });
}

// Nothing here waits for the block any more: the link's end, this copy back, or another state looked at.
void BodiesEnd(Link &l) {
    BodiesOver(l);
    if (std::exchange(l.bodies_wait, false)) {
        LoadAtHeroChange(nullptr);
    }
}

// The forms of this copy's players (a monster's, the Ridepod) over a state: on the giver's copy their bodies are their persons', so the
// load before a put makes them that here too (FormsKept). Once such a player stands in a place again with no offer under way, in the group
// or by itself after all (a state refused: not for as long as another is asked for), its own pick is said again, as its menu or its keys
// said it, and every copy changes it on one step.
void FormsKept(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<KeptForm> form = l.start.own.Has(player) ? KeptFormOf(player) : std::nullopt) {
            l.forms[player.row()] = form;
        }
    }
}

void FormsBack(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        std::optional<KeptForm> &form = l.forms[player.row()];
        if (!form || (l.arrival && (l.unpacking || l.refusals == 0)) || !l.lockstep || BodyOf(player) == nullptr || !WorldInField()) {
            continue;
        }
        if (BodyChrOf(player) != form->form.chr_no()) {
            const bool monster = form->form == HeroId(HeroId::Kind::MonsterForm);
            coop::LogLine("link: player %d is in its form again (%s)\n", player.number(), monster ? "the monster" : "the Ridepod");
            if (monster) {
                AskAct(player, form->act);
            } else {
                OwnRow(player).trade.said = PlayerTradeInput{TradeSay::kAsk, form->form.chr_no()};
            }
        }
        form.reset();
    }
}

// The Georama editors of this copy's players over a state, or a load, that takes them to their friends (players back_to_build.hpp; DC1 parks the mode there too,
// netplay_link.cpp:1200): kept as they are just before it, asked open again once the player stands in that town with the group and what it built apart is in.
void EditorsKept(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        if (l.start.own.Has(player)) {
            l.editors[player.row()] = KeptEditorOf(player);
        }
    }
}

void EditorsBack(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        std::optional<PlayerAct> &editor = l.editors[player.row()];
        if (!editor || l.arrival || l.load || l.loading != 0 || l.behind || !l.lockstep || BodyOf(player) == nullptr || !WorldInField()) {
            continue;
        }
        if (!EditorIsOfHere(*editor)) {
            editor.reset(); // (its player went elsewhere meanwhile)
            continue;
        }
        if (!EditorMayOpen() || OwnRow(player).menu.open || OwnRow(player).menu.paused ||
            !MayBuildAgain(AnyoneBuilds(), l.words.kept.Lacks(sync::Had(), player, false), sync::ThingsSettle())) {
            continue;
        }
        if (AskAct(player, *editor)) {
            coop::LogTold(g_told, "row: link editor back player=" + std::to_string(player.number()) + " next=" + std::to_string(l.lockstep->Next()));
            editor.reset();
        }
    }
}

std::optional<PlayerNo> AgainGiver(const Link &l); // (link_again.ipp)

// Whether this copy's own players and the state's giver stand in one place built alike: then nothing but the counts of its arenas can differ, and
// the giver's are taken (state arena_turns.ipp). A dungeon's floor: built from one state (two builds of it may lie alike and are not one place).
// A town: this copy's last load counted from the very record that came with the state (`record`), so what that load began has the giver's
// numbers already and only what it did not begin is left: a way from town to town begins no memory of the town mode's own
// (editloop.cpp PrepareEditMapJumpStorage), which its start fills alike in every town (s14-town-mode-memory). Any other town is refused, and
// loads again (link_again.ipp).
state::BuiltAlike OneBuild(const Link &l, const state::LoadRecord &record) {
    const std::optional<PlayerNo> giver = AgainGiver(l), own = LowestOf(l.start.own);
    if (!giver || !own) {
        return {};
    }
    const PlayerAway &there = SessionRow(*giver).away, &here = SessionRow(*own).away;
    if (here.floor == 0 && there.floor == 0) {
        const bool by = !record.arenas.empty() && l.counted_from == std::pair(static_cast<std::uint32_t>(giver->number()), record.load);
        return by ? state::BuiltAlike{true, record.arenas} : state::BuiltAlike{};
    }
    return {there.floor == here.floor && there.build == here.build, {}};
}

enum class Bodies { kLoading, kLoaded, kWait, kNever };

std::vector<PlayerNo> ListOf(wire::PlayerSet set) {
    std::vector<PlayerNo> players;
    for (PlayerNo player : AllPlayers()) {
        if (set.Has(player)) {
            players.push_back(player);
        }
    }
    return players;
}

Bodies BodiesLoading(Link &l, StateJob &job, const unsigned char *worn, const std::array<bool, kMaxPlayers> &mid_place,
                     const std::vector<EventLoad> &events, const state::LoadRecord &record) {
    if (l.bodies_of != job.number) {
        l.bodies_of = job.number;
        l.bodies_frames = 0;
        BodiesEnd(l);
        l.bodies = BodiesAsGiver(worn, mid_place, events, state::GiverArenasOf(job.read, OneBuild(l, record)), ListOf(l.start.own));
        if (l.bodies_never = PlaceUnlike(l.bodies); !l.bodies_never.empty()) { // (asked first: its players keep their forms, its menu stays)
            l.bodies = {};
            return Bodies::kNever;
        }
        if (l.bodies.Any()) {
            EndOwnMenuHere(); // (the game has one menu, which loads into the body's own storage)
            ReadBodiesAhead(l.bodies); // (on the reader's thread, this copy playing on: DC1 DCO-950)
            l.bodies_given = l.bodies_go = false;
            LoadAtHeroChange([&l](const HeroChange &game) {
                if (!l.bodies_go) {
                    return false; // (their files are not read yet, or the wait before this step was not given up)
                }
                // What a load writes is the giver's own: found as this copy's change it would undo what came since. So what changed here
                // is found before it; in a group with others, whose looks come on one frame, it stays behind the record for the next look.
                // That group's record is not the giver's: this copy's frames are not summed from here till a state is in, or its
                // ask is over (AskOver: then its sums differ, and that group's verdict brings it back, s8-desync-repair).
                std::vector<unsigned char> behind;
                if (Alone(l)) {
                    LookWords(l, true);
                } else {
                    l.unsummed = true;
                    behind = l.words.shadow ? sync::ShadowBehind(*l.words.shadow) : behind;
                }
                l.events_ahead = l.bodies.events;
                FormsKept(l); // (as they are at the load: its player may have taken one since the state came)
                if (LoadBodiesAsGiver(l.bodies, game)) { // (one a frame: the next in the next step)
                    l.bodies_frames = 0;
                    l.bodies_go = false;
                }
                if (l.words.shadow) {
                    sync::ShadowAgain(*l.words.shadow);
                    sync::ShadowPutBehind(*l.words.shadow, behind.data(), behind.size());
                }
                return !l.bodies.Any();
            });
        }
    }
    if (!l.bodies.Any()) {
        l.unsummed = (MusicAsGiver(l.bodies) && !Alone(l)) || l.unsummed; // (as the bodies' load: a state refused after it leaves this copy in its old group)
        job.held = l.bodies.held ? l.bodies.held : job.held; // (asked each frame till the put: the bodies are let go at the first)
        BodiesOver(l);
        return Bodies::kLoaded;
    }
    // A load is in the step, on top of the wait for the clock that ended the frame before (some 28 ms): so that wait is given up, a frame ahead,
    // for each load in turn. One not taken (the loop's change block did not run) gives up no more. The files are read first; those not read after
    // kReadFrames the frame reads itself.
    if (WorldInField() && !l.bodies_go && (l.bodies_given || BodiesRead(l.bodies) || l.bodies_frames >= kReadFrames)) {
        l.bodies_go = std::exchange(l.bodies_given, true);
        PaceFree(true);
    }
    return ++l.bodies_frames <= kLoadFrames ? Bodies::kLoading : Bodies::kWait;
}

// The place this copy names with its ask: none in a load, none while no body can load here (BodiesWait).
// One whose player builds names its town as any other does: its editor is that player's own, kept over the state (EditorsKept).
std::uint64_t StandsHere(const Link &l) {
    const std::uint64_t place = l.load || l.bodies_wait || l.goers.waits_outside() ? 0 : PlaceHere();
    if (l.again.Held() && place != 0 && HoldPlace() == l.again.HeldPlace()) {
        return 0; // (the hold: no state fits here, NeverHoldLook)
    }
    return place;
}

// Where the player this copy's group is to ask stands (0: none, a rejoin's).
std::uint32_t GiverStands(const Link &l) {
    const std::optional<PlayerNo> with = MeetingWith(l);
    return with ? SessionRow(*with).away.stands ^ SessionRow(*with).away.part * 0x9E3779B9u : 0; // (with the parts of the town it has)
}

// The hold's end, each frame an arrival asks: this copy's place or its giver's player's changed.
void NeverHoldLook(Link &l) {
    if (l.again.Held() && (HoldPlace() != l.again.HeldPlace() || GiverStands(l) != l.again.HeldStands())) {
        coop::LogLine("link: coming back: the hold on asking ends: %s changed\n", HoldPlace() != l.again.HeldPlace() ? "this copy's place" : "where the giver stands");
        if (g_told) {
            g_told("row: link never hold over");
        }
        l.again.HoldOver();
    }
}

// This copy and that player are in one group, by whichever way: a state put here, an anchor's frames replayed, or that player's copy came to this
// one (join, rejoin, resync and merge are one operation, so is their end). All that a refusal left goes: that player's record may be loaded by
// again, the hold is over (DC1 netplay_pieces.cpp:1717 CatchTakeFresh: a catch-up's refused mark starts anew with each catch-up), and what this
// copy knew of that one's refusals. Not where every load ends ("with the group again"): a load of its own ends there too, before anyone is met.
void HasMet(Link &l, PlayerNo player, bool came) { // (came: this copy to that one)
    l.again.Met(player, came);
    if (l.scene) { // (it came through the scene that runs, so its copy loaded what that has: cut off in it, it is offered a state in it, StateMayFit)
        l.scene_with = l.scene_with.With(wire::PlayerSet::Of(player));
    }
    l.refused_there[player.row()] = {};
}

// ... by the frame that takes that player in, whichever copy serves it: one back after a cut was parted from by no door, so OffersDone never says it.
void MetByIn(Link &l, PlayerNo player) {
    if (!l.start.own.Has(player)) {
        l.again.Met(player, false);
    }
}

// ... with everyone of the group this copy came to.
void HasMetGroup(Link &l) {
    const wire::PlayerSet group = GroupAt(l, l.lockstep->Next()).Without(l.start.own);
    l.scene_with = l.scene ? l.scene_with.With(l.start.own) : l.scene_with; // (as HasMet)
    for (PlayerNo player : AllPlayers()) {
        if (group.Has(player)) {
            HasMet(l, player, true);
        }
    }
    l.again.HoldOver(); // (its own ask is over, whoever is there: who gave the way in may have gone out by a door as the replay ends)
    l.refused_place = 0;
    l.refusals = 0;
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

// What this copy has loaded, said with its asks once a state did not go in here: the giver's own look, as often (StateMayFit). Told of a change it makes another.
void SayLoaded(Link &l, bool now) {
    if (const long long ms = transport::Endpoint::NowMs(); l.refusals > 0 && (now || ms - l.loaded_said_ms >= state::StateTries::kAgainMs)) {
        const std::uint64_t has = GivesNow();
        l.arrival->Loaded(static_cast<std::uint32_t>(has ^ has >> 32));
        l.loaded_said_ms = ms;
    }
}

// An offer's state did not go in here: said; its offer let go and another asked for, its word said until that one's head.
// by: what its giver has loaded, where a load here by that could mend it (link_again.ipp); none of those left: asked on at the giver's pace.
void StateRefused(Link &l, const std::string &why, bool never, const state::LoadRecord *by) {
    StateOver(l);
    const std::uint32_t number = l.arrival->head()->number;
    l.refused_place = PlaceHere();
    ++l.refusals;
    if (never) {
        l.again.Hold(HoldPlace(), GiverStands(l));
        coop::LogLine("link: coming back: no frame here makes offer %u's state fit (%s): a hold, nothing asked till a place changes\n", number, why.c_str());
        if (g_told) {
            g_told("row: link never hold offer=" + std::to_string(number));
        }
        if (by != nullptr) {
            AgainRefused(l, *by);
        }
    }
    coop::LogLine("link: coming back: offer %u's state does not go in here (refusal %d): %s: another asked for\n", number, l.refusals, why.c_str());
    if (g_told) {
        g_told("row: link rejoin refused offer=" + std::to_string(number) + " why=" + why);
    }
    l.arrival->StandsIn(StandsHere(l));
    l.arrival->Refuse(why);
    SayLoaded(l, true);
    StartArrivalWord(l, *l.returning, number, std::exchange(l.word, nullptr));
}

// The lockstep of a copy that arrived, from its offer's frame, the leader's frames replayed to live from there; that frame
// into the tick rows, so its step is the leader's.
void StartAtHead(Link &l, const session::OfferHead &head) {
    session::LockstepSettings settings = Settings(l.start);
    settings.start = head.from;
    settings.with = head.in_now;
    settings.cut = std::exchange(l.cut, {});
    BodiesEnd(l);
    l.unsummed = false;
    settings.own_from = head.pads_from; // (its own frames before it the log's: a copy that comes back played there)
    std::copy(std::begin(head.before), std::end(head.before), std::begin(settings.before));
    l.lockstep = std::make_unique<session::Lockstep>(*l.endpoint, *l.ctl, session::Members(head.group, head.from), std::move(settings));
    l.words.kept_looks.Begin(head.from);
    if (l.word) {
        l.load = std::make_unique<session::Load>(*l.endpoint, *l.lockstep, l.word);
    }
    l.arrival->Replaying();
    l.had_offer = head.number;
    session::Lockstep &lockstep = *l.lockstep;
    if (l.load) {
        l.load->Keep();
    }
    Feed(l);
    lockstep.Send();
    lockstep.Wait();
    l.due = lockstep.Take();
    // Its own offers from here (s7-join-edges): should its player come to lead the group (the leader's copy gone), it serves the
    // next arrival at once (B4: the group's leader at the time), with the anchor it took if it came by one.
    l.offers = std::make_unique<session::Offers>(*l.endpoint, l.start.own, l.start.session);
    if (!head.state) {
        l.offers->Anchor(l.arrival->anchor(), session::LogOf(*l.due), head.group, head.before);
    }
    FollowApplied(l, *l.due);
    FollowWords(l, *l.due, !head.state); // (by a state: this frame's words are in no record yet; by an anchor: they are, and go in once)
    SayApplied(*l.due);
    PutDue(*l.due);
    if (head.state || head.town) { // (an area start's anchor is made after its frame's: it is in its record, clocks and all, once)
        StoryTaken(*l.due);
    }
    HoldFrame();
    coop::LogLine("link: arriving: lockstep from frame %lld, replaying the leader's frames to live\n", static_cast<long long>(head.from));
}

// A return whose offer is a state: unpacked on a thread of its own, then put here between two frames, where this copy stands:
// no mode ends, nothing loads. True: it went in, and this copy's frame in the tick rows is the group's.
bool StateReturn(Link &l) {
    COOP_ZONE("link: back by the group's state");
    if (l.meeting && l.arrival && l.rejoin && OwnEventHere(l)) { // (begun since the ask, the step just run may have begun it: the offer is given back)
        MeetingEnds(l, "an event of its own player's runs");
        return false;
    }
    if (l.arrival && l.rejoin && !l.unpacking && l.arrival->head() && l.arrival->head()->by_pages) {
        state::TakeStateReady(l.ready); // (this copy's own to go by, made ready beside the list's coming: begun after it, it was two frames more of the black)
    }
    if (!l.arrival || !l.rejoin || !(l.arrival->Whole() || l.arrival->ListWhole()) || !l.arrival->head()->state) {
        StateOver(l);
        return false;
    }
    const session::OfferHead head = *l.arrival->head();
    if (AheadComes(l, head) || !AheadHere(l, head) || (head.by_pages && !PagesTaken(l, *l.arrival, l.unpacking, head.number))) {
        return false;
    }
    if (!l.unpacking) {
        l.unpacking = std::make_unique<StateJob>();
        l.unpacking->in = l.arrival->anchor();
        l.unpacking->number = head.number;
        l.unpacking->base = head.base != 0 ? l.ahead.set : nullptr;
        l.unpacking->Run(UnpackState);
        return false;
    }
    // Beside the unpacking and the bodies' loads (DC1 SnapshotApplyPrepare, coop-firsttick): this copy's memory is looked through on threads of its own,
    // and the group's frames from the state's on are asked for, so the put's frame does neither.
    const bool ready = state::PutStateReady(l.unpacking->zeros);
    l.arrival->AskFramesAhead();
    // The put's frame comes without the clock's wait before it, given up a frame ahead (below), and only for a put: what may turn false from
    // one frame to the next, the words' answers, is asked before it is given and not again after (DC1 netplay_catchup.cpp NetplayStateSetDue:
    // the wait goes by the apply's own condition). What that one frame changed goes along (LastWords). Should anything else hold the put
    // after all, a talk begun in that frame, the wait is given up anew before the next try.
    const bool unwaited = l.unpacking->done.load() && std::exchange(l.unpacking->clock_given, false);
    if (!l.unpacking->done.load() || (!unwaited && !WordsAnswered(l))) { // (what changed here while apart is its group's first: s9-world-words)
        return false;
    }
    StateJob *const job = l.unpacking.get(); // (held there until StateOver: the load reads it)
    if (job->number != head.number) {
        StateOver(l);
        return false; // (another offer's, let go meanwhile)
    }
    // Every length and value beside the set read through the checked reader before one byte is put.
    const auto                 most = static_cast<std::int64_t>(job->beside.size());
    wire::Reader               r("state beside", job->beside.data(), job->beside.size());
    const auto                 place = r.take<std::uint64_t>("state place");
    const auto                 stood = r.take<std::uint64_t>("state stood");
    const int                  part = r.within(r.take<std::uint8_t>("state part"), 0, TownRooms::kRoomCodes, "state part");
    const auto                 pad_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state pad"), 1, static_cast<std::int64_t>(kMostPad), "state pad"));
    const unsigned char *const pad = r.bytes(pad_size, "state pad");
    const session::PlaceRows   rows = session::PlaceRows::Read(r);
    const unsigned char *const statics = r.bytes(OwnStaticsWorldBytes(), "state statics");
    const unsigned char *const settings = r.bytes(static_cast<std::size_t>(kSessionSettings), "state settings");
    const unsigned char *const worn = r.bytes(BodiesWornBytes(), "state worn");
    std::array<bool, kMaxPlayers> mid_place{};
    for (bool &one : mid_place) {
        one = r.within(r.take<std::uint8_t>("state mid place"), 0, 1, "state mid place") != 0;
    }
    const int                  prizes = r.within(r.take<std::int8_t>("state prizes"), -1, 1, "state prizes");
    const bool                 by_load = r.within(r.take<std::uint8_t>("state by load"), 0, 1, "state by load") != 0;
    // While an event runs at the giver's its things are in use and go with it: what does not go in now may once it is over, and the giver
    // offers again then (StateMayFit), so such a refusal sets no hold.
    const bool                 lasting = r.within(r.take<std::uint8_t>("state field"), 0, 1, "state field") != 0;
    const auto                 scene_with = wire::PlayerSet::FromBits(r.take<wire::PlayerSet::Bits>("state scene"));
    const auto                 bags_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state bags"), 0, most, "state bags"));
    const unsigned char *const bags = r.bytes(bags_size, "state bags");
    const auto                 kept_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state words"), 0, most, "state words"));
    const unsigned char *const kept = r.bytes(kept_size, "state words");
    const auto                 behind_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state look"), 0, most, "state look"));
    const unsigned char *const behind = r.bytes(behind_size, "state look");
    const auto                 record_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state record"), 0, most, "state record"));
    const unsigned char *const record_at = r.bytes(record_size, "state record");
    const auto                 mods_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state mods"), 0, most, "state mods"));
    const unsigned char *const mods_at = r.bytes(mods_size, "state mods");
    const auto                 events_size = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state events"), 0, most, "state events"));
    const unsigned char *const events_at = r.bytes(events_size, "state events");
    const std::optional<std::vector<EventLoad>> events = r.ok() ? EventLoadsOf(events_at, events_size) : std::nullopt;
    const std::optional<state::LoadRecord> record = r.ok() ? state::ReadLoadRecordPiece(record_at, record_size) : std::nullopt;
    // (all that goes in beside the state, asked before it does: what fails after the put is a fault of ours. Once an offer: the bytes stay the
    // same while the bodies load or a talk goes on, and the words and the look are long to read)
    const bool whole = job->ok && r.done("state beside") && scene_with && record && events;
    if (whole && !job->fits) {
        job->fits = CarriedBagsFit(bags, bags_size) && BodiesWornWellFormed(worn) && TakeSessionSettings(settings, static_cast<std::size_t>(kSessionSettings), false) &&
                    session::KeptWords{}.Take(kept, kept_size, l.start.session) && sync::ShadowBehindFits(behind, behind_size);
    }
    if (!whole || !*job->fits) {
        StateRefused(l, "its bytes are malformed");
        return false;
    }
    if (const std::string unlike = mods::Unlike(std::string_view(reinterpret_cast<const char *>(mods_at), mods_size)); !unlike.empty()) {
        StateRefused(l, "other mods: " + unlike, true);
        return false;
    }
    if (place != PlaceHere()) {
        if (l.meeting) { // (a talk or a door's walk of its own began since its ask: the state waits for its end; one whose map is
            return false; // another gives the offer back: MeetingFrame)
        }
        StateRefused(l, "it is of another place");
        return false;
    }
    if (!BodiesWornFit(worn)) { // (after the mods: an item of a mod this copy has not is that refusal, with its hold and the mod named; and after the place: what a load opens is another in a town than on a floor)
        StateRefused(l, "a body there wears what the game does not have");
        return false;
    }
    if (part != PartHere()) { // (its map and pictures are not here: loaded, by the giver's record, before it goes in)
        if (const std::optional<PlayerNo> giver = AgainGiver(l)) {
            l.again.PartRefused(*giver, part);
        }
        StateRefused(l, "the parts " + std::to_string(part) + " of the town are read there, " + std::to_string(PartHere()) + " here", lasting, &*record);
        return false;
    }
    if (const auto players = AllPlayers(); std::any_of(players.begin(), players.end(), [&](PlayerNo player) { return l.start.own.Has(player) && EditorMidWork(player); })) {
        return false; // (some steps too: a river's piece is on its way down)
    }
    if (BodyBuilds()) {
        l.bodies_of = 0; // (the giver's bodies are looked at again after it: one of them may be another here by then)
        return false;    // (some steps, and they are its old group's too: a state goes in between two bodies, never into half of one)
    }
    switch (BodiesLoading(l, *job, worn, mid_place, *events, *record)) {
        case Bodies::kLoading:
            return false; // (put in a frame after it)
        case Bodies::kWait:
            BodiesWait(l);
            StateRefused(l, "its bodies cannot load here yet");
            return false;
        case Bodies::kNever: StateRefused(l, l.bodies_never, lasting, &*record); return false;
        case Bodies::kLoaded: break;
    }
    if (!job->pictures) { // (after the bodies: their loads change the table)
        job->pictures = state::PicturesAheadOf(*job->read);
        job->picture_models = state::PictureModels(*job->pictures);
        if (!job->picture_models.empty()) {
            ReadModelsAhead(job->picture_models, "the giver's pictures'"); // (on the reader's thread, as the bodies')
        }
    }
    if (!ModelsRead(job->picture_models) || !state::PicturesReady(*job->pictures) || !ready || !l.arrival->FirstHere()) {
        return false; // (this copy plays on meanwhile; the asks go on, and their silence ends as any arrival's: Arrival::Ask)
    }
    // The put is the longest work a frame of this copy has, and it would come on top of the clock's wait before it (some 28 ms): so all is asked a
    // frame ahead, that frame's wait is given up, and the put begins as its picture is out. The clock goes on from there.
    if (!unwaited) {
        job->clock_given = true;
        PaceFree(true); // (to the next frame's seam: link_seams.ipp)
        return false;
    }
    state::PartsMs parts;
    const auto  began = std::chrono::steady_clock::now();
    std::string why;
    const int prizes_here = state::PrizeTable();
    state::PrizeTableAs(prizes);
    EditorsKept(l);
    LastWords(l); // (before the put: after it the record is the group's, and its changes are none of this copy's)
    parts.Done("last words");
    EndOwnMenuHere(); // (as a return's mode change ends it: its storage is the place's)
    KeepOwnView();
    const std::optional<MenuStorage> storage = GameMenuStorage();
    BodyTreesSay("before the put", false);
    parts.Done("own view kept");
    const bool put = state::PutState(job->out, std::string(reinterpret_cast<const char *>(pad), pad_size), OneBuild(l, *record), &why, job->read.get(), &parts, job->zeros.get(), job->pictures.get());
    KeepGameMenuStorage(storage);
    OwnViewBack();
    parts.Done("own view back");
    if (!put) {
        coop::LogLine("link: coming back: offer %u's state refused after %.1f ms of this frame, by its parts: %s\n", head.number, MsSince(began), parts.Said().c_str());
        state::PrizeTableAs(prizes_here); // (this copy plays on in its own world)
        l.editors = {};                   // (its editors open still)
        // (snapshot_bytes.cpp: what the giver has, this copy has not, of a load: held; all made in play, "things made in play not here":
        // a later set may have none of them, so asked on, at the leader's pace, StateMayFit). What a load made here (the town's pictures, its
        // records) is set out by this copy's own history, as its counts are: loaded again, once, by the giver's record, which names each
        // place (s10-shop-meets; before, it held and nothing was asked for).
        const bool own_things = lasting && why.find(" own things not here") != std::string::npos;
        StateRefused(l, why, own_things, &*record);
        return false;
    }
    state::StartedByLoadAs(by_load);
    PutEventAnswer(); // (its script may not have read it yet)
    l.events_ahead.clear(); // (the world's now)
    l.place_record.Over(); // (its place's loads counted from the group's record; the put made its numbers the group's: link_floor.ipp)
    l.counted_from = {};
    if (record->load != 0) { // (so whoever counts from this copy counts from the giver's, as DC1's joiner lands at the place's checkpoint)
        state::TakeLoadRecord(*record);
    }
    // A body whose model or motion is another process's after the put (a pointer outside its frame tree, a registration no pose
    // finds) stops where the put left it while its world goes on: said, for the rows (DC1's check after an apply, coop_state.cpp:863).
    BodyTreesSay("after the put", false);
    OpenRidepodStreams(); // (no sound is in the state: each Ridepod's line goes on where the giver's was)
    if (!TakeSessionSettings(settings, static_cast<std::size_t>(kSessionSettings))) {
        coop::LogLine("FAULT: link: coming back: a session setting, checked before the put, is out of its range: this copy's stay\n");
    }
    TakeOwnStaticsWorld(statics);
    TakeCarriedBags(bags, bags_size);
    StatePutStep(); // (what this copy remembers of its own words and acts was the world's it left)
    parts.Done("the rest");
    const double        put_ms = MsSince(began);
    coop::LogLine("link: coming back: the put's %.1f ms of this frame by its parts: %s\n", put_ms, parts.Said().c_str());
    l.scene = !scene_with->empty();
    l.scene_with = *scene_with;
    KeptSceneHeard(l, stood, head.from);
    const session::Tick apart = l.lockstep->Next();
    const std::size_t   packed = l.arrival->anchor().size() + l.arrival->pages().size();
    OldGroupOver(l); // (its last frame unsummed still, where the giver's bodies were loaded in it)
    if (!l.words.kept.Take(kept, kept_size, l.start.session)) {
        coop::LogLine("FAULT: link: coming back: the words its group keeps, checked before the put, are malformed: this copy's alone stay\n");
    }
    l.words.behind.assign(behind, behind + behind_size);
    rows.Into(l.took, l.stands); // (its bodies came with the state)
    const long long ms = transport::Endpoint::NowMs() - l.arrival_began_ms;
    coop::LogLine("link: coming back: the state before frame %lld put here (%zu bytes, %zu packed) %lld ms after the ask: unpacked in %.1f ms "
                  "on a thread of its own, put in %.1f ms, in a frame %s the clock's wait before it; this copy's own group ended at its frame %lld\n",
                  static_cast<long long>(head.from), job->out.size(), packed, ms, job->ms, put_ms, l.frame_waited ? "with" : "without", static_cast<long long>(apart));
    if (g_told) {
        g_told("row: link rejoin takes next=" + std::to_string(apart) + " ms=" + std::to_string(ms) + " state=" + std::to_string(head.from) +
               " bytes=" + std::to_string(packed) + " put_ms=" + std::to_string(static_cast<int>(put_ms)));
    }
    StateOver(l);
    StartAtHead(l, head);
    HasMetGroup(l);
    SayRecord(l, RecordHearers(l)); // (its record is another now)
    return true;
}
