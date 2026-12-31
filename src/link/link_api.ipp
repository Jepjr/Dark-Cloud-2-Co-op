// link_api.ipp: the notices, the test hooks and the link's questions, and its close (part of link.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void SetPadsWatch(void (*watch)()) {
    g_pads_watch = watch;
}

void SetTold(std::function<void(const std::string &)> told) {
    g_told = std::move(told);
    const char *const look = std::getenv("DC2_ROW_TURNS_LOOK"); // (some 20 ms of the put's frame, which no player's copy has)
    state::TurnsLookedAfter(g_told && look != nullptr && look[0] == '1');
}

void CutForTest(long long ms, bool sends_only, std::function<void(const wire::Datagram &)> lost) {
    if (g_link.endpoint) {
        g_link.endpoint->Cut(ms, sends_only, std::move(lost));
    }
}

void RainForTest() {
    g_rain_for_test = true;
}

void DeafForTest(session::Tick from) {
    if (g_link.lockstep) {
        g_link.lockstep->DeafForTest(from);
    }
}

void LooksForTest(int count) {
    for (int i = 0; g_link.lockstep && i < count; ++i) {
        sync::Changed changed;
        changed.world.push_back(WorldWord{WorldWhat::kMonsterKills, 7, 0});
        link::KeepLook(g_link, std::move(changed), {}, link::NumbersNow());
    }
}

void WordsWaitForTest(bool on) {
    g_link.words_wait = on;
}

void FloorWordsWaitForTest(std::vector<std::uint32_t> floors) {
    g_link.floor_words_wait = std::move(floors);
}

void ReturnWaitsForTest(bool on) {
    g_link.return_waits = on;
}

void WordFramesForTest(session::Tick frames) {
    g_link.word_frames = frames;
}

void WayTakenForTest() {
    g_link.between = true;
}

void OfferWaitsForTest(bool on) {
    g_link.offer_waits = on;
}

void HeldPartsForTest(std::optional<PlayerNo> player) {
    g_link.held_parts = player;
}

void TakenForTest() {
    for (PlayerNo player : AllPlayers()) {
        g_link.took[player.row()] = g_link.took[player.row()] || (roster::In(player) && !SessionRow(player).away.away); // (who went elsewhere stays there)
    }
}

void OnLeaveForTest(void (*act)()) {
    g_on_leave = act;
}

void OnFloorLoadForTest(void (*act)()) {
    g_on_floor_load = act;
}

void DoorsForAllForTest(bool on) {
    g_link.doors_for_all = on;
}

bool WorldAllTold(PlayerNo player) {
    const bool left = g_link.lockstep && g_link.lockstep->DepartureOf(player).left;
    return !g_link.ctl || left || g_link.ctl->Answered(wire::PlayerSet::Of(player));
}

void DropForTest() {
    g_unsaid = true;
    (void)Close("a test's crash: no word");
    g_unsaid = false;
}

void FreezeForTest(long long ms) {
    if (g_link.endpoint) {
        g_link.endpoint->Freeze(ms);
    }
}

void LagForTest(int ms) {
    if (g_link.endpoint) {
        g_link.test_lag_ms = std::max(0, ms);
    }
}

void LineForTest(const TestLine &line) {
    g_test_line = line;
}

void TownReloads(bool begins) {
    if (begins) {
        g_link.counted_from = {}; // (its parts are begun anew by no record: OneBuild)
        state::LoadRecordBegins();
    } else if (const std::optional<state::LoadCounted> counted = state::LoadRecordEnds(); counted && g_link.lockstep) {
        LoadRecordEnd(g_link, *counted, true);
    }
}

void SlowDesyncFilesForTest(long long ms) {
    g_desync_slow_ms = ms;
}

bool Arriving() {
    return g_link.arrival != nullptr && !g_link.lockstep;
}

std::optional<GiveUp> LastGiveUp() {
    return g_gave_up;
}

bool InPlay() {
    const Link &l = g_link;
    return l.lockstep && !l.arrival && !l.load && l.loading == 0 && !PacedBehind() && ViewPlayer() && CurrentPlace() != Place::kNone;
}

bool Linked() {
    return g_link.lockstep != nullptr;
}

bool ArriverIn(PlayerNo player) {
    const Link    &l = g_link;
    if (l.newcomers.Waits(player)) {
        return false; // (one whose coming is not said yet is not in, though its seat's earlier copy, dead in another place, is)
    }
    if (l.newcomers.Of(player) != Newcomer::kNone) {
        return true;
    }
    return roster::In(player) || (l.offers && l.offers->Offered(player));
}

bool PlaysOrOffered(PlayerNo player) {
    return InGroup(player) || (g_link.offers && g_link.offers->Offered(player));
}

void ArriverGone(PlayerNo player) {
    Link &l = g_link;
    if (!l.lockstep || !l.offers || l.start.own.Has(player) || ArriverIn(player)) {
        return;
    }
    l.newcomers.Unseat(player);
    l.offers->Done(player); // (an ask of its heard and not yet answered)
    l.ctl->Settle(player);
    RecordGone(l, player);
    l.refused_there[player.row()] = {};
    coop::LogLine("link: player %d comes no more: nothing of its coming is kept\n", player.number());
}

bool TakeArriver(PlayerNo player, const transport::Address &at, std::optional<Character> hero, const std::string &name, int town, bool back, std::string *why) {
    Link &l = g_link;
    if (!l.lockstep || !l.offers || !l.endpoint) {
        *why = "this copy serves no offers";
        return false;
    }
    const wire::PlayerSet one = wire::PlayerSet::Of(player);
    if (!l.start.session.Has(player) || l.start.own.Has(player) || l.lockstep->members().Now().in.Has(player)) {
        *why = "player " + std::to_string(player.number()) + " is no newcomer of this session";
        return false;
    }
    // Its seat's earlier copy (it crashed, or quit) had a row: this one's from here, and nothing said to that one is owed to this.
    const auto had = std::ranges::find_if(l.start.peers, [&](const Peer &peer) { return peer.reaches.Has(player); });
    if (had != l.start.peers.end() && CopyOf(player) != one) {
        *why = "its seat's earlier copy played another player too";
        return false;
    }
    const bool                  again = had != l.start.peers.end();
    const std::optional<PeerIx> row = PeerIx::FromIndex(static_cast<int>(had - l.start.peers.begin()));
    if (!row || (!again && l.endpoint->LinkAddress(*row))) {
        *why = "no link row free";
        return false;
    }
    // (the link's row is its peer's place in the start, as an open's: SetLinks)
    l.endpoint->SetLink(*row, at);
    l.endpoint->SetRoute(player, *row);
    if (again) {
        had->address = at;
        l.ctl->Settle(player);
        l.offers->Done(player);
        RecordGone(l, player);
        l.refused_there[player.row()] = {};
    } else {
        l.start.peers.push_back(Peer{at, one});
    }
    l.ctl->Plays(one); // (a lobby's copy: one player)
    l.newcomers.Seat(session::SeatedCommand{player, 1, hero, name, std::max(town, -1), back}); // (said with this copy's input: SeatedHeard)
    coop::LogLine("link: player %d comes into the game under way from %s by link row %d: it arrives by its offer, the one way in\n",
                  player.number(), at.LogText().c_str(), row->index());
    return true;
}

bool HeardLately(PlayerNo player) {
    const Link &l = g_link;
    const auto  status = l.ctl && l.endpoint ? l.ctl->StatusTo(player) : std::nullopt;
    return status && l.endpoint->Now() - status->last_heard_ms < session::kQuietMs;
}

void ArriverAgain(PlayerNo player) {
    if (InGroup(player) && !g_link.start.own.Has(player)) {
        g_link.lockstep->NotComing(player, session::OutWhy::kDropped); // (the leader's copy takes it out)
        g_link.newcomers.Over(player); // (whoever leads, told with this copy's input. Before, a host in a group another led told nobody: the friend waited out the gone rule)
    }
}

bool SceneTakesFriends() {
    return g_link.lockstep && g_link.offers && (SceneTakes(g_link) || SceneServes(g_link));
}

bool InGroup(PlayerNo player) {
    return g_link.lockstep && g_link.lockstep->members().Now().in.Has(player);
}

bool SessionLink(PeerIx row) {
    return static_cast<std::size_t>(row.index()) < g_link.start.peers.size();
}

Closed Quit() {
    ForgetNotices(); // (its own choice: its title waits for no word about the others)
    if (lobby::Room().role == lobby::RoomRole::kJoiner) {
        split::KeepGamesPlaying();
    }
    if (!g_link.lockstep) { // (arriving: nothing of the session's to end but its own way in)
        const Closed closed = Close("its Quit Game");
        EndSession("its Quit Game");
        return closed;
    }
    const session::LeaveWhy why = QuitWhy();
    const Closed            closed = Close("its Quit Game", false, why);
    EndSession(why == session::LeaveWhy::kEnded ? "its Quit Game: it ended the session for every player" : "its Quit Game");
    return closed;
}

// This copy's player quit by its menu (view TakeQuitAsked): done here, once, but where the session is over already.
bool QuitAsked() {
    if (!TakeQuitAsked() || EndingRuns()) {
        return false;
    }
    (void)Quit();
    return true;
}

Now Status() {
    Now now;
    now.arriving = g_link.arrival != nullptr && !g_link.rejoin;
    if (g_link.arrival && g_link.arrival->head()) {
        now.arrived_from = g_link.arrival->head()->anchor_bytes > 0 ? g_link.arrival->head()->from : -1;
        now.arrived_pads = g_link.arrival->head()->pads_from;
    }
    now.anchors = g_link.anchors;
    now.offer_from = g_link.offer_from;
    now.anchor_from = g_link.anchor_from;
    now.offers = g_link.offers ? g_link.offers->counts().made : 0;
    now.join_ms = g_link.join_ms;
    now.join_asks = g_link.join_asks;
    now.join_again = g_link.join_again;
    if (!g_link.lockstep) {
        return now;
    }
    now.linked = true;
    now.next = g_link.lockstep->Next();
    now.ran = g_link.ran;
    now.total = g_link.total;
    now.counts = g_link.lockstep->counts();
    now.desync = g_link.lockstep->FirstDesync();
    now.delay = g_link.lockstep->delay();
    const transport::Counts counts = g_link.endpoint->counts();
    now.hello_answers = counts.hello_answers;
    now.hello_unanswered = counts.hello_unanswered;
    now.loading = g_link.loading > 0;
    now.loads = g_link.loads;
    now.load_ms = g_link.load_ms;
    now.rest_words = g_link.rest_words;
    now.behind = g_link.behind;
    now.resting = g_link.load != nullptr;
    now.moves = g_link.moves;
    for (PlayerNo player : AllPlayers()) {
        now.departed[player.row()] = g_link.lockstep->DepartureOf(player);
    }
    now.cut_off = g_link.lockstep->CutOff();
    now.parted = g_link.lockstep->Parted();
    now.rejoins = g_link.rejoins;
    now.rejoining = g_link.rejoin;
    now.asked_ms = g_link.arrival ? g_link.arrival->AskedMs() : -1;
    now.worded = g_link.word != nullptr;
    const wire::PlayerSet in = g_link.lockstep->members().Now().in;
    now.next_here = true;
    now.all_with = !in.Without(g_link.start.own).empty(); // (another copy's player in, every such copy with it)
    for (PlayerNo player : AllPlayers()) {
        now.next_here = now.next_here && (!in.Has(player) || g_link.start.own.Has(player) || g_link.lockstep->Holds(now.next, player));
        now.all_with = now.all_with && (!in.Has(player) || g_link.start.own.Has(player) || g_link.lockstep->With(player));
    }
    return now;
}

namespace {
// The session over on this copy: its own settings again (DC1 NetplayAdoptSession(false), DCO-26): its own step settings (config.json's)
// and Co-op page values (its own file's) in force, and its own Time Speed back in its save (DCO2-NEW-coop-s7-host-settings), or the one
// its player set in the session (DCO2-NEW-coop-s7-own-options-kept).
void SessionEnded() {
    SetSessionLeader(std::nullopt);
    SetLinkGroup(std::nullopt);
    const std::optional<int> time_set = SessionSettingsEnded();
    CoopSettingsStart();
    state::OwnOptionsEnded(time_set);
}
} // namespace

// The session's end met at a frame's end (leave_release.hpp): by its first player's quit, or by an ending of the game's.
void CloseEnded(Link &l) {
    COOP_ZONE("link: a session closed");
    const EndingScene scene = EndingDue();
    if (scene == EndingScene::kNone) {
        Close("its session ended: the session's first player quit the game, or its copy is gone");
        SessionClosed();
        return;
    }
    const wire::PlayerSet own = l.start.own;
    if (scene == EndingScene::kFirst) {
        (void)loan::MonicaLeaves(true); // (while every player is here: the scene's own command comes after they are let go)
    }
    const session::LeaveWhy why = scene == EndingScene::kFirst ? session::LeaveWhy::kFirstEnding : session::LeaveWhy::kLastEnding;
    Close("the game's ending", false, why);
    EndingAlone(own);
}

Closed Close(const char *why, bool ending, session::LeaveWhy leave, long long answers_ms) {
    Closed closed;
    ResetOwnStaticsPending();
    ui::ArrivalBlackSet(false); // (closed while an arrival was held: the place is shown)
    state::LoadRecordCounts(nullptr); // (closed inside a load: the rest of it counts from its own history; noted still, as every load)
    g_link.words = {};
    SayWaitingNotice({}); // (nobody waited for once the link is gone)
    if (!g_link.lockstep) { // (an arriver before its lockstep: nothing to leave; its Endpoint, offer and word end)
        if (g_link.endpoint) {
            coop::LogLine("link: closed while arriving (%s)\n", why);
            LogLinkClose(ending);
            g_link.word.reset();
            g_link.arrival.reset();
            if (g_link.endpoint) {
                g_link.endpoint->SetAnswer(transport::Endpoint::Duty::kRest, nullptr);
            }
            if (g_link.frames_started && !ending) { // (its anchor not taken whole: the platform's clock and audio as before)
                SetLockstepInputs(false);
                SetFrameStartHook(nullptr);
                state::HoldReset();
                state::StepTimeEnd();
                SoundOutEnd();
            }
            g_link.ctl.reset();
            g_link.endpoint.reset();
            BodiesEnd(g_link);
            g_link = Link{};
            if (!ending) {
                SessionEnded();
                LobbySessionEnded(why); // (the room the lobby began ends with its session: DC1 SessionEnded)
            }
        }
        return closed;
    }
    StandOver(g_link);
    if (g_link.load) { // (a copy closed in a load or its replay: its word taken back first, so its Leave's frame comes after its last)
        g_link.load->Stop();
        g_link.load.reset();
    }
    if (!ending) {
        PaceBehind(false);
    }
    // Its offers given up first: an arriver it serves, or that asked, is told at once (s7-join-edges; DC1 StarJoinsSayGaveUp).
    if (g_link.offers && !g_unsaid) {
        g_link.offers->GiveUp(*g_link.ctl);
    }
    // before anything is torn down (DC1 DCO-952); nothing said by a test's crash (DropForTest)
    const std::optional<session::Tick> left = g_unsaid ? std::nullopt : g_link.lockstep->Leave(leave);
    coop::LogLine("link: leave (%s): %s\n", why,
                  left ? ("this copy's players leave after frame " + std::to_string(*left)).c_str()
                      : "not said (a test's crash)");
    closed.held = !g_unsaid && g_link.lockstep->Flush(kFlushMs, answers_ms);
    closed.last = Status();
    coop::LogLine("link: closed at frame %lld (%s): %s\n", static_cast<long long>(g_link.lockstep->Next()), why,
                  closed.held ? "the group holds all of this copy's frames and totals, and it the group's"
                             : "the group may lack some of this copy's frames or totals, or it some of the group's");
    LogLinkClose(ending); // (the copies' logs off the Endpoint, the leave said first; their file is waited for only as the process ends)
    if (ending) { // (the process ends: the game's state as it is; only the link's own end, its reader thread joined, its socket closed)
        g_link.offers.reset();
        g_link.arrival.reset();
        g_link.lockstep.reset();
        g_link.desync_files.reset(); // (its files written and its thread joined while the told line's own globals live)
        g_link.ctl.reset();
        g_link.endpoint.reset();
        return closed;
    }
    SetLockstepInputs(false);
    SetFrameStartHook(nullptr);
    state::HoldReset(); // a hold's acts undone: unlinked, the world holds as the game's own pause and menu do
    state::StepTimeEnd(); // the platform's clock and this copy's audio as before the open
    SoundOutEnd();
    g_link.offers.reset();
    g_link.arrival.reset();
    g_link.lockstep.reset();
    g_link.desync_files.reset();
    g_link.ctl.reset();
    g_link.endpoint.reset();
    BodiesEnd(g_link);
    if (g_link.put_off && AskAgain(*g_link.put_off)) { // (its own start of a scene, held back for a copy it hears no more: begun in the next step)
        AskHeldEvent();
    }
    g_link = Link{};
    SessionEnded();
    LobbySessionEnded(why); // the room the lobby began, and the start's names, end with the session (DC1 SessionEnded, DCO-715)
    return closed;
}
