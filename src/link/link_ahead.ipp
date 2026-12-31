// link_ahead.ipp: the friends' state fetched while a door still plays (part of link.cpp, included in place: no unit of its own; coop-door-ahead).
// Jep, 2026-12-30. DC1 has no such thing: it asks once the player stands there, and sends one piece of the state behind another (DCO-963). Here the pages
// one lacks are 1.4 MB behind a list and a need, 2.8 s of black at a home connection that way by our estimate; the door plays for 2 s with the line idle.
// So at the press, or as a floor's opening or a town's arrival event begins, the copy that serves there gives its state as it is then, by its pages as any (link_pages.ipp), beside any offer: no In, no word, nobody
// waits. The arriver's ask says which one it has, and the offer's state is then what changed since (state SnapshotSince: some 250 KB). Only over a far link.
// Whatever goes wrong with it, the offer comes as it does without: by its pages.

constexpr long long kAheadKeptMs = session::ArrivalHold::kFloorMostMs; // (a door's black at its longest: by then its player came, or went elsewhere)

// ---- the copy that serves there ----

// Each frame: a state for one on its way here that asked, taken between two frames as an offer's is (OfferState).
void AheadGives(Link &l) {
    const long long now = transport::Endpoint::NowMs();
    for (PlayerNo arriver : AllPlayers()) {
        Link::Given &given = l.given[arriver.row()];
        if (given.set && ((given.used && given.paged) || now - given.ms > kAheadKeptMs)) {
            given.set.reset();
        }
    }
    if (!l.offers || !l.lockstep || l.packing || l.arrival || OfferingPlayer(l) == std::nullopt || PlaceHere() == 0 || TakesNobody(l)) {
        return;
    }
    for (PlayerNo arriver : l.offers->WaitingAhead()) {
        if (!FarLink(l, arriver) || l.offers->AheadPlace(arriver) != l.standings.own().place || EventReadsUnderWay() || ChaseBombBusy() || BodyBuilds() ||
            state::MenuOpening() || !state::TakeStateReady(l.ready)) {
            continue;
        }
        const auto                 began = std::chrono::steady_clock::now();
        std::vector<unsigned char> set;
        std::string                why;
        NoteRidepodStreams();
        if (state::TakeState(set, std::exchange(l.ready, nullptr), &why) != state::Take::kMade) {
            coop::LogLine("link: no state to give ahead: %s\n", why.c_str());
            l.offers->AheadOver(arriver);
            return;
        }
        const std::uint32_t number = l.offers->MakeAhead(arriver);
        l.given[arriver.row()] = Link::Given{number, std::make_shared<const std::vector<unsigned char>>(std::move(set)), now};
        l.packing = std::make_unique<StateJob>();
        l.packing->player = arriver;
        l.packing->number = number;
        l.packing->step = StateJob::Step::kList;
        l.packing->base = l.given[arriver.row()].set;
        l.packing->ahead = true;
        l.packing->beside.assign(1, 0); // (nothing: the offer brings its own)
        l.packing->Run(PackState);
        coop::LogLine("link: player %d is on its way here: state %u given ahead, before frame %lld, this thread held %.1f ms\n", arriver.number(), number,
                      static_cast<long long>(l.lockstep->Next()), MsSince(began));
        return;
    }
}

// ---- the copy whose player is on its way ----

void AheadDrop(Link &l, const char *why) {
    if (why != nullptr && (l.ahead.arrival || l.ahead.set)) {
        coop::LogLine("link: the state ahead let go: %s\n", why);
    }
    const session::AskPace pace = l.ahead.arrival ? l.ahead.arrival->Pace() : session::AskPace{};
    l.ahead = {};
    if (l.arrival) {
        l.arrival->GoOn(pace); // (what waited behind it)
    }
}

// Who stands where this copy's player is on its way to, by a door that plays, in the town whose arrival event runs, or on the floor whose opening plays (DC1 coop-b4arrive, Jep: "start playing the
// animation, and sync while the animation is playing"): that floor is loaded, and has its name from its first frame.
std::optional<PlayerNo> ThereAhead(Link &l) {
    if (l.between && l.loading == 0 && FloorOpens()) {
        return WhoServesNow(l, WalkedPlace(state::PlaceNow(), 1)).asked;
    }
    if (l.lockstep && l.loading == 0 && TownArrives(l)) { // (the way back from a floor, the world map: the town is loaded, its event is 1.4 s long)
        return WhoServesNow(l, WalkedPlace(state::TownWalked(), 1)).asked;
    }
    for (PlayerNo own : AllPlayers()) {
        for (PlayerNo there : AllPlayers()) {
            if (l.start.own.Has(own) && l.start.session.Has(there) && !l.start.own.Has(there) && DoorLeadsTo(own, there)) {
                return there;
            }
        }
    }
    return std::nullopt;
}

// ... over a far link, is asked for its state.
void AheadAsks(Link &l) {
    if (l.arrival || !l.lockstep || !l.endpoint || (l.start.all_in && !l.start.returns)) {
        return;
    }
    const std::optional<PlayerNo> there = ThereAhead(l);
    if (!there) {
        return;
    }
    const session::StandingWord  &stands = l.standings.Of(*there);
    const std::optional<PlayerNo> serves = stands.leader;
    if (stands.place == 0 || stands.busy || !serves || !FarLink(l, *serves) || (l.ahead.place == stands.place && transport::Endpoint::NowMs() - l.ahead.ms < kAheadKeptMs)) {
        return;
    }
    AheadDrop(l, "another place");
    l.ahead.place = stands.place;
    l.ahead.of = *serves;
    l.ahead.ms = transport::Endpoint::NowMs();
    l.ahead.arrival = std::make_unique<session::Arrival>(*l.endpoint, *LowestOf(l.start.own), CopyOf(*serves));
    l.ahead.arrival->Ahead();
    l.ahead.arrival->Knows(&l.known_paces);
    l.ahead.arrival->StandsIn(stands.place);
    coop::LogTold(g_told, "row: link ahead asks player=" + std::to_string(serves->number()) + " next=" + std::to_string(l.lockstep->Next()));
}

// Each frame: asked for, and built once its pages are here.
void AheadFrame(Link &l) {
    AheadAsks(l);
    if (l.ahead.set && !l.arrival && transport::Endpoint::NowMs() - l.ahead.ms > kAheadKeptMs) {
        AheadDrop(l, "nobody met");
    }
    if (!l.ahead.arrival) {
        return;
    }
    l.ahead.arrival->Ask();
    if (l.arrival) {
        l.arrival->GoOnBehind(*l.ahead.arrival);
    }
    if (l.ahead.arrival->GivenUp() != session::Arrival::End::kNone || transport::Endpoint::NowMs() - l.ahead.ms > kAheadKeptMs) {
        AheadDrop(l, "it did not come");
        return;
    }
    if (!l.ahead.arrival->ListWhole() || !PagesTaken(l, *l.ahead.arrival, l.ahead.job, l.ahead.arrival->head()->number)) {
        return;
    }
    if (!l.ahead.job->ok) {
        AheadDrop(l, "it could not be built");
        return;
    }
    l.ahead.number = l.ahead.job->number;
    l.ahead.set = std::make_shared<const std::vector<unsigned char>>(std::move(l.ahead.job->out));
    l.ahead.job.reset();
    coop::LogTold(g_told, "row: link ahead has number=" + std::to_string(l.ahead.number) + " ms=" + std::to_string(transport::Endpoint::NowMs() - l.ahead.ms) + " next=" +
                              std::to_string(l.lockstep ? l.lockstep->Next() : -1));
    const session::AskPace pace = l.ahead.arrival->Pace();
    l.ahead.arrival.reset(); // (its fetch over first: the reader thread hands its pieces to one)
    if (l.arrival) {
        l.arrival->GoOn(pace);
    }
}

void AheadHeard(Link &l, const transport::Received &received) {
    if (l.ahead.arrival) {
        l.ahead.arrival->Heard(received);
    }
}

// An ask of an offer begins: which state it has already, or still fetches from the same copy.
void AheadSaid(Link &l) {
    const std::uint32_t coming = l.ahead.arrival && l.ahead.arrival->head() ? l.ahead.arrival->head()->number : 0;
    if ((coming == 0 && !l.ahead.set) || !l.ahead.of || !l.leader.Has(*l.ahead.of)) {
        AheadDrop(l, "none of it is here");
        return;
    }
    l.arrival->Base(l.ahead.set ? l.ahead.number : coming, l.ahead.set != nullptr);
}

// ... or still comes: what changed since may be whole before it.
bool AheadComes(const Link &l, const session::OfferHead &head) {
    return head.base != 0 && !l.ahead.set && l.ahead.arrival && l.ahead.arrival->head() && l.ahead.arrival->head()->number == head.base;
}

// An offer whose state is told from the one given ahead: whether that one is here. If not (let go meanwhile), another offer is asked for, by its pages.
bool AheadHere(Link &l, const session::OfferHead &head) {
    if (head.base == 0 || (l.ahead.set && l.ahead.number == head.base)) {
        return true;
    }
    coop::LogLine("link: coming back: offer %u is told from state %u, which is not here: another asked for\n", head.number, head.base);
    l.arrival->Refuse();
    l.arrival->Base(0, true);
    return false;
}
