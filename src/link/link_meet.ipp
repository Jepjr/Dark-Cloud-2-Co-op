// link_meet.ipp: players who went apart by a door meet again in one place (part of link.cpp, included in place: no unit of its own;
// s9-meet, design-principles B4, G2). Jep, 2026-12-16. DC1's answer: coop_worlds.cpp MergeReady, ThereFirst, ThereSplit.
// One rule for who followed and who stayed: every arrival has a number, given on the door's own step on every copy of the group
// (players Arrives); a group's members say where they stand, the door behind them and who leads them in one word (kWhere). A copy
// whose group stands where another's does, and was not there first, asks the copy that leads the first one's group (session
// arrivals.hpp) for its state, by the one way in (RejoinAsk), and plays on meanwhile; the copy that was there first serves and goes
// on playing.

constexpr int kLeaderBits = std::max(3, static_cast<int>(std::bit_width(static_cast<unsigned>(kMaxPlayers - 1)))); // a place's word: the place, and in its low bits the row of the player that leads the group there
static_assert(kMaxPlayers <= 1 << kLeaderBits);

wire::PlayerSet PartedFrom(const Link &l);                  // (link_words.ipp)
wire::PlayerSet GroupAt(const Link &l, session::Tick frame); // (link_words.ipp)
wire::PlayerSet CopyOf(PlayerNo of);
bool ComesByMeeting(const Link &l, PlayerNo player);         // (link_words.ipp)
wire::PlayerSet PlayersOf(std::uint32_t bits);               // (link_words.ipp)
std::optional<PlayerNo> LowestOf(wire::PlayerSet set);       // (link_words.ipp)
std::optional<PlayerNo> MeetingWith(const Link &l);          // (below)
bool Between(Link &l);                                      // (link_leave.ipp)
// (link_state.ipp; never: no frame here makes it fit; by: this copy's own counts are why, and that is the giver's record)
void StateRefused(Link &l, const std::string &why, bool never = false, const state::LoadRecord *by = nullptr);
void AgainRefused(Link &l, const state::LoadRecord &record);                          // (link_again.ipp)
bool AgainStopped(Link &l, PlayerNo goer);                                             // (link_again.ipp)
void AgainStarts(Link &l);                                                            // (link_again.ipp)
const state::LoadRecord *AgainRecord(const Link &l, const std::optional<PlaceKey> &place); // (link_again.ipp)
void NeverHoldLook(Link &l);                                 // (link_state.ipp)
int PartHere();                                              // (link_again.ipp)
std::uint64_t HoldPlace();                                   // (link_again.ipp)
std::optional<PlayerNo> AgainGiver(const Link &l);           // (link_again.ipp)
void HasMet(Link &l, PlayerNo player, bool came);             // (link_state.ipp)
void OffersDone(Link &l);                                    // (link_state.ipp)
void MetByIn(Link &l, PlayerNo player);                      // (link_state.ipp)
void HasMetGroup(Link &l);                                   // (link_state.ipp)
void StateOver(Link &l);                                    // (link_state.ipp)
std::uint64_t StandsHere(const Link &l);                     // (link_state.ipp)
void EditorsKept(Link &l);                                  // (link_state.ipp)
bool OfferState(Link &l, PlayerNo arriver, session::Tick pads_from, std::optional<session::OfferHead> *head); // (link_state.ipp)
void AheadHeard(Link &l, const transport::Received &received); // (... a piece or a head of the state ahead)
void AheadSaid(Link &l);                                                                                        // (link_ahead.ipp)
bool AheadHere(Link &l, const session::OfferHead &head);                                                        // (link_ahead.ipp)
bool AheadComes(const Link &l, const session::OfferHead &head);
bool FarLink(const Link &l, PlayerNo arriver);                                                                  // (link_pages.ipp)
session::Barred StateMayFit(Link &l, PlayerNo arriver, bool refused); // (link_state.ipp)
void NewcomerTaken(Link &l, const session::OutCommand &out, session::Tick frame);                  // (link_newcomer.ipp)
std::optional<Character> HeroToOffer(const Link &l, PlayerNo arriver);                                             // (link_newcomer.ipp)
bool NewcomerSaid(Link &l, PlayerNo arriver, std::vector<session::Command> &commands);             // (link_newcomer.ipp)
void SeatedHeard(Link &l, const session::SeatedCommand &who, PlayerNo sender);                     // (link_newcomer.ipp)
bool SaidFirst(const Link &l, PlayerNo arriver);                                                   // (link_newcomer.ipp)
bool AsksAnchors(const Link &l, PlayerNo player);                                                  // (link_newcomer.ipp)
void AnchorLeft(Link &l);                                                                          // (link_newcomer.ipp)
bool ComesByTown(Link &l, PlayerNo arriver);                                                       // (link_newcomer.ipp)
void KeptSceneHeard(Link &l, std::uint64_t stood, session::Tick from);                              // (link_newcomer.ipp)
void SceneKeptOver(Link &l);                                                                        // (link_newcomer.ipp)
bool SceneServes(const Link &l);                                                                   // (link_newcomer.ipp)
bool SceneTakes(const Link &l);                                                                    // (link_newcomer.ipp)
bool KeepsForScene(const Link &l, int loop_no);                                                    // (link_newcomer.ipp)
void NewcomerRows(Link &l);                                                                        // (link_newcomer.ipp)
void TownRecordTaken(Link &l, const std::vector<unsigned char> &rows);                             // (link_newcomer.ipp)
bool BesideWaits(const Link &l);                                                                    // (link_town.ipp)
std::optional<PlaceAhead> FloorAgain(const Link &l, PlayerNo player);                               // (link_newcomer.ipp)
void NoteDroppedOn(Link &l, const session::OutCommand &out);                                       // (link_newcomer.ipp)
void StartInTown(Link &l, const session::OfferHead &head, bool floor);                                       // (link_newcomer.ipp)

// The place this copy's group stands in, loaded (state PlaceNow), with the door behind it: every house of a kind is one map inside.
// 0: none a state is put in at. By the step's own values alone, so every copy of the group has the same.
std::uint64_t PlaceHere() {
    const std::uint64_t place = Between(g_link) ? 0 : state::PlaceNow();
    const std::uint64_t mixed = place ^ static_cast<std::uint64_t>(DoorBehind()) * 0x9E3779B97F4A7C15ull;
    return place == 0 ? 0 : std::max<std::uint64_t>(1, mixed);
}

// Where it stands, for whom it meets (state PlaceStood: a town's Georama mode is the town): its members' word.
std::uint64_t PlaceStoodHere() {
    const std::uint64_t place = Between(g_link) ? 0 : state::PlaceStood();
    const std::uint64_t mixed = place ^ static_cast<std::uint64_t>(DoorBehind()) * 0x9E3779B97F4A7C15ull;
    return place == 0 ? 0 : std::max<std::uint64_t>(1, mixed);
}

// The same with the door behind it, of a town's name (state TownWalked) as an ask's place and as a standing's.
std::uint64_t WalkedPlace(std::uint64_t name, std::uint64_t least) {
    return name == 0 ? 0 : std::max<std::uint64_t>(least, name ^ static_cast<std::uint64_t>(DoorBehind()) * 0x9E3779B97F4A7C15ull);
}

// ... as its members' word says it, with their leader.
std::uint32_t StandsNow(const Link &l) {
    const std::uint64_t           place = PlaceStoodHere();
    const std::optional<PlayerNo> leader = l.lockstep->members().Now().leader;
    if (place == 0 || !leader) {
        return 0;
    }
    const std::uint32_t folded = std::max(1u, static_cast<std::uint32_t>(place ^ place >> 32) >> kLeaderBits);
    return folded << kLeaderBits | static_cast<std::uint32_t>(leader->row());
}

// Whether no state goes from here for now to one who comes by a meeting (MakeOffers, StateMayFit): this copy's player builds in the town or is at the floor's list,
// a scene of everyone's runs that nobody comes into, or its states are off. Not what is over within some frames (a menu opening, an event reading its files,
// the start of a scene being packed for them: KeepScene).
bool TakesNobody(const Link &l) {
    const bool elsewhere = !l.scene_kept && PlaceStoodHere() != 0 && PlaceHere() != PlaceStoodHere();
    const bool packs = l.scene_kept && l.scene_kept->packing;
    return l.state_off || elsewhere || (SceneRuns() && !OwnEventsAlone() && !SceneServes(l) && !packs);
}

// Whether the scene that opened this area runs, begun here for others who go to it too: they come in by the area's start (AwaitScene).
bool OpensForGoers(const Link &l) {
    return l.goers.any() && SceneTakes(l);
}

// This copy's group's standing as it is now (session who_serves.hpp): every value but the count the group's own.
session::StandingWord StandingNow(const Link &l) {
    session::StandingWord now = session::StandingOf(GroupAt(l, l.lockstep->Next()), l.lockstep->members().Now().leader, PlaceStoodHere(), sync::Had().apart, [](PlayerNo player) { return SessionRow(player).away.number; });
    now.place = l.scene_kept ? l.scene_kept->stood : now.place; // (who walks the town where a kept scene runs is taken into it, so to them it stands there)
    const bool opens = OpensForGoers(l);
    if (opens || l.goers.waits_outside()) {
        now.place = l.goers.Place();
        now.first = l.goers.arrival();
    }
    now.busy = (TakesNobody(l) && !opens) || l.offer_waits; // (a test's wait: said as a real one is, or who comes stands held for it)
    now.left_out = l.standings.LeftOut(now.in, [&](PlayerNo player) { return l.lockstep->Sees(player); }, [&](PlayerNo player) { return l.lockstep->Quit(player); });
    return now;
}

// Another copy's word of its group's standing, read whole.
void StandingHeard(Link &l, const transport::Received &received) {
    const wire::Header         &h = received.datagram.header();
    wire::Reader                reader = received.datagram.payload("standing");
    const session::StandingWord word = session::ReadStanding(reader);
    if (reader.done("standing") && word.count != 0 && h.from && l.start.session.Has(*h.from) && word.in.Has(*h.from)) {
        l.standings.Heard(*h.from, h.session, word);
        if (l.offers) {
            l.offers->StandsInGroup(*h.from, h.session);
        }
    }
}

// Whom this copy's group asks to be taken in, or that it serves, or neither, by what was heard so far.
// at: as if it stood there already.
session::WhoServes WhoServesNow(const Link &l, std::optional<std::uint64_t> at = std::nullopt) {
    return l.standings.Judge([&](PlayerNo player) { return l.lockstep->Sees(player); }, [&](PlayerNo player) { return l.lockstep->Quit(player); }, at);
}

// Each frame: its group's standing taken, said to every copy outside it (one it took in that does not stand here yet too) at once as it changes and twice a
// second beside (a lost one comes again), and what the asks and the offer's head that came say of theirs; then what this copy does by them, in the log.
constexpr long long kStandingEveryMs = 500;
void StandingFrame(Link &l) {
    const long long             now = transport::Endpoint::NowMs();
    bool                        changed = l.standings.Own(StandingNow(l));
    const session::StandingWord &own = l.standings.own();
    wire::PlayerSet             to;
    for (PlayerNo player : AllPlayers()) {
        const bool outside = l.start.session.Has(player) && !l.start.own.Has(player) && (!own.in.Has(player) || ComesByMeeting(l, player)) && !l.lockstep->Quit(player);
        to = outside ? to.With(wire::PlayerSet::Of(player)) : to;
        if (outside && l.offers) {
            const session::Offers::AskSays said = l.offers->SaidBy(player);
            l.standings.Heard(player, said.session, said.standing);
        }
    }
    changed = l.standings.Own(StandingNow(l)) || changed; // (by those words too: LeftOut. No offer is made by a standing they end)
    if (l.offers) {
        l.offers->Stands(own);
    }
    if (l.arrival) {
        l.arrival->Stands(own);
        if (l.arrival->head() && l.arrival->Server()) { // (its count is its giver's copy's: older than its last word, it changes nothing)
            l.standings.Heard(*l.arrival->Server(), l.arrival->ServerSession(), l.arrival->head()->standing);
        }
    }
    if (to.empty()) {
        l.judged.clear();
        return;
    }
    if (changed || now - l.standing_ms >= kStandingEveryMs) {
        l.standing_ms = now;
        unsigned char bytes[session::kStandingBytes];
        wire::Writer  w(bytes);
        session::WriteStanding(w, own);
        l.endpoint->SendToPlayers(wire::Kind::kStanding, *LowestOf(l.start.own), to, w.data(), w.size());
    }
    const session::WhoServes      by = WhoServesNow(l);
    const auto                    name = [](std::optional<PlayerNo> player) { return player ? std::to_string(player->number()) : std::string("-"); };
    const std::string             judged = std::string(by.what == session::WhoServes::What::kAsk ? "asks " + name(by.asked) : by.what == session::WhoServes::What::kServe ? "serves" : "stands nowhere");
    if (judged != l.judged) {
        coop::LogLine("link: frame %lld: by the standings this group %s (count %u in %02x leader %s place %s first %u%s%s)\n", static_cast<long long>(l.lockstep->Next()), judged.c_str(),
                      static_cast<unsigned>(own.count), static_cast<unsigned>(own.in.bits()), name(own.leader).c_str(), own.place != 0 ? "some" : "none", static_cast<unsigned>(own.first),
                      own.stale ? " stale" : "", own.left_out ? " left out" : "");
        l.judged = judged;
    }
}

// What this copy's group knows of where everyone stands (its own members': their numbers).
void KnownStandings(session::Standings &all) {
    for (PlayerNo player : AllPlayers()) {
        const PlayerAway &away = SessionRow(player).away;
        all[player.row()] = session::Standing{away.stands >> kLeaderBits, away.number, std::nullopt};
        if (away.stands != 0) {
            all[player.row()].leader = PlayerNo::FromRow(static_cast<int>(away.stands & ((1u << kLeaderBits) - 1)));
        }
    }
}

// Whether a player apart stands where this copy's group does, by its own word.
bool StandsWithUs(const Link &l, PlayerNo player) {
    const std::uint32_t here = StandsNow(l) >> kLeaderBits;
    return here != 0 && SessionRow(player).away.stands >> kLeaderBits == here;
}

// An ask passed over, as its player is elsewhere or went on since it asked: said with the reason, each time that changes. True.
bool PassedOver(Link &l, PlayerNo arriver, std::uint64_t place) {
    const session::StandingWord &there = l.standings.Of(arriver), &own = l.standings.own();
    const std::uint32_t stands = static_cast<std::uint32_t>(there.place), here = static_cast<std::uint32_t>(own.place);
    const char *const   why = there.count == 0 ? "its standing is not known" : own.place == 0 ? "this group stands nowhere" : there.place == 0 ? "it stands nowhere"
                              : !session::MayMeet(own, there) ? "it stands in another place" : !l.standings.Takes(arriver) ? "it is the one that serves"
                              : place != 0 && place != PlaceHere() ? "its ask says another place" : "it went on since it asked";
    if (std::exchange(l.passed_over[arriver.row()], why) != why) {
        coop::LogTold(g_told, "row: link ask passed over player=" + std::to_string(arriver.number()) + " why=" + why + " stands=" + std::to_string(stands) +
                                  " here=" + std::to_string(here) + " asks=" + (place == PlaceHere() ? "here" : "elsewhere") +
                                  " next=" + std::to_string(l.lockstep->Next()));
    }
    return true;
}

// An ask no offer can be made for now, though nothing of it is wrong: said with the reason, each time that changes (as PassedOver's).
void NotServed(Link &l, PlayerNo arriver, const char *why, bool elsewhere, const session::Barred &barred) {
    if (std::exchange(l.passed_over[arriver.row()], why) != why) {
        const std::optional<session::Tick> anchor = l.offers->AnchorFrom();
        coop::LogTold(g_told, "row: link ask not served player=" + std::to_string(arriver.number()) + " why=" + why + " stands=" + (elsewhere ? "elsewhere" : "here") +
                                  " barred=" + (barred.any() ? "1" : "0") + " anchor=" + (anchor ? std::to_string(*anchor) : "none") +
                                  " next=" + std::to_string(l.lockstep->Next()));
    }
}

// The player whose copy this one's group asks to be taken in (WhoServesNow; an ask that is on: whom it asks); nothing: it serves, or stands nowhere.
std::optional<PlayerNo> MeetingWith(const Link &l) {
    return l.meeting ? std::optional<PlayerNo>(l.meeting->asked) : l.lockstep ? WhoServesNow(l).asked : std::nullopt;
}

// The players of the copy that plays one (copies.hpp); no link: that player alone.
wire::PlayerSet CopyOf(PlayerNo of) {
    return g_link.ctl ? link::CopyOf(*g_link.ctl, of) : wire::PlayerSet::Of(of);
}

// The map this copy's group is in, as its members say it.
std::uint32_t MapHere() {
    std::uint32_t map = 0;
    for (PlayerNo player : AllPlayers()) {
        map = BodyOf(player) != nullptr ? PlaceWord(WhereIs(player)) : map;
    }
    return map;
}

// Why this copy's group asks nobody to be taken in now, in its own words, said each time it changes (on every copy of a parting: the one
// that serves says so too). The log's alone: nothing reads it (s9-town-record: a comer that never met, job 82468).
void MeetDeclined(Link &l) {
    std::string why;
    if (l.lockstep && !PartedFrom(l).empty()) {
        const session::WhoServes by = WhoServesNow(l);
        if (l.arrival || l.load || l.loading != 0) {
            why = l.arrival ? "it asks already" : "it loads";
        } else if (by.what == session::WhoServes::What::kNobody) {
            why = "this copy's group stands in no place (between two, or none a state is put in at)";
        } else if (!by.asked) {
            why = "this group serves: nobody it may meet and hears stands before it";
        } else if (l.offers && l.offers->Open()) {
            why = "an offer of its own is open";
        } else if (!WorldAllTold(*by.asked)) {
            why = "player " + std::to_string(by.asked->number()) + "'s copy has not answered every word this copy said to it (its record, its world)";
        } else {
            why = "none: it asks";
        }
    }
    if (why != l.meet_declined) {
        coop::LogLine("link: frame %lld: meeting: %s\n", l.lockstep ? static_cast<long long>(l.lockstep->Next()) : -1LL, why.empty() ? "nobody apart" : why.c_str());
        l.meet_declined = why;
    }
}

void MeetingBegins(Link &l, PlayerNo asked) {
    l.meeting = Link::Meeting{asked, SessionRow(asked).away.number, MapHere(), transport::Endpoint::NowMs()};
    coop::LogTold(g_told, "row: link meets player=" + std::to_string(asked.number()) + " number=" + std::to_string(l.meeting->number) +
                              " next=" + std::to_string(l.lockstep->Next()));
}

// A return's ask over before anything of it was put here: this copy plays on as it is, and asks anew if there is a reason again. The
// offer it had is never taken after, and its giver is told so: its group has this copy's players in, and waits for them.
void AskOver(Link &l) {
    if (l.arrival->head()) {
        l.had_offer = l.arrival->head()->number;
    }
    if (l.lockstep) {
        session::SayAskOver(*l.ctl, *l.arrival);
    }
    l.endpoint->SetAnswer(transport::Endpoint::Duty::kRest, nullptr);
    l.word.reset();
    l.arrival_word.reset();
    l.arrival.reset();
    StateOver(l);
    l.unsummed = false;
    l.rejoin = false;
    l.words.last = false; // (the next return looks once more itself)
    l.meeting.reset();
    l.again.HoldOver(); // (the hold ends with the ask it came from)
}

void MeetingEnds(Link &l, const char *why) {
    coop::LogLine("link: frame %lld: the meeting with player %d ends before it: %s\n", static_cast<long long>(l.lockstep->Next()),
                  l.meeting->asked.number(), why);
    coop::LogTold(g_told, "row: link meets no more player=" + std::to_string(l.meeting->asked.number()) + " why=" + why);
    AskOver(l);
}

// Whether an event of this copy's own player's runs (a chest, a talk, a shop). It is of the world this copy plays apart: a chest is open as it starts and
// gives its thing some 90 frames later, so a friends' world put in between left the chest open and the thing in no bag. Nothing is asked, and nothing
// goes in, till it is over (DC1 coop_worlds.cpp BusyHere, MergeReady). The one that serves has no such wait: its events go on in the state it gives.
bool OwnEventHere(const Link &l) {
    const auto players = AllPlayers();
    return std::any_of(players.begin(), players.end(), [&](PlayerNo player) { return l.start.own.Has(player) && HasEvent(player); });
}

// A town whose arrival's event still runs, as the town it is walked as (editloop.cpp:959: 100; HoldArrival below).
bool TownArrives(const Link &l) {
    return CurrentPlace() == Place::kTown && SceneShown() && !l.hold.Walks();
}

// Each frame, before its input: whether this copy's screen stays black, its player at rest, for the friends' world to come (session arrival_hold.hpp).
// A town reached by the world map, a ride or a floor's way out starts under an event of its own (editloop.cpp:959: 100), and a state's place is named after the
// event that runs: who walks there was known two frames late, and the town was seen and walked alone. So the arrival is asked for by the town as it is walked
// (DC1 CoopWorldsArrivedWhereStayer: the same place, from its first frame). One that is a scene of the story is seen, and the player rests after it, as after a floor's opening.
void HoldArrival(Link &l) {
    const bool offered = l.arrival && l.rejoin && l.arrival->head();
    const bool waited = l.goers.waits();
    if (waited && !l.goers.Step(transport::Endpoint::NowMs(), l.standings, [&](PlayerNo player) { return l.lockstep->Sees(player); }, [&](PlayerNo player) { return l.lockstep->Quit(player); }, offered)) {
        coop::LogTold(g_told, "row: link scene starts here after all next=" + std::to_string(l.lockstep->Next())); // (asked for before the next step: CoopSeamFramePads)
    }
    l.standings.PassOver(l.goers.passed());
    const bool                      event = TownArrives(l);
    const bool                      scene = event && EventIsScene();
    const bool                      arrives = event && !scene;
    const std::optional<PlayerNo>   with = arrives ? WhoServesNow(l, WalkedPlace(state::TownWalked(), 1)).asked : MeetingWith(l);
    const session::ArrivalHold::Now at{
        .stands = l.standings.own().place != 0 && !scene && !OpensForGoers(l),
        .asks = with.has_value() || BesideWaits(l) || l.goers.waits(),
        .busy = with && l.standings.Of(*with).busy,
        .floor = CurrentPlace() == Place::kDungeon,
        .offered = offered,
        .refused = l.again.Held() || l.refusals > 0,
        .scene = (l.scene && !arrives) || EventTakerNow() || OwnEventHere(l),
        .takes = session::PressesCount(*l.lockstep, l.behind, *LowestOf(l.start.own)),
        .waits = l.goers.waits(),
        .skipped = EventSkipped(),
    };
    const long long now = transport::Endpoint::NowMs();
    const bool      on = l.hold.Step(now, at);
    ui::ArrivalBlackSet(l.hold.black());
    if (std::exchange(l.hold_said, on) != on) {
        coop::LogTold(g_told, "row: link arrival hold=" + std::to_string(on ? 1 : 0) + " ms=" + std::to_string(now - l.hold.since_ms()) + " black=" + std::to_string(l.hold.black()) + " asks=" + std::to_string(at.asks) +
                                  " offered=" + std::to_string(at.offered) + " busy=" + std::to_string(at.busy) + " refused=" + std::to_string(at.refused) + " scene=" + std::to_string(at.scene) + " next=" + std::to_string(l.lockstep->Next()));
    }
}

// Each frame of an ask not done yet: whether it goes on (session who_serves.hpp AskEnds).
void MeetingFrame(Link &l) {
    COOP_ZONE("link: a meeting");
    if (!l.meeting || !l.arrival || !l.rejoin) {
        return;
    }
    const std::optional<session::OfferHead> &head = l.arrival->head();
    if (const char *why = session::AskEnds(l.standings, *l.lockstep, l.meeting->asked, head ? std::optional(head->standing) : std::nullopt)) {
        MeetingEnds(l, why);
    } else if (MapHere() != l.meeting->map) { // (by no door)
        MeetingEnds(l, "this copy is in another place");
    }
}

// An offer's head that comes to a copy with no ask open for it (its ask ended as the offer was made): refused at once, so that no group waits for it.
void StrayOffer(Link &l, const transport::Received &received) {
    wire::Reader                             reader = received.datagram.payload("offer piece");
    const std::optional<session::OfferPiece> piece = session::ReadOfferPiece(reader);
    const std::optional<PlayerNo>            from = received.datagram.header().from;
    if (!piece || piece->what != session::OfferWhat::kHead || !from || !l.lockstep || !piece->head.arriver || !l.start.own.Has(*piece->head.arriver) || piece->number == l.had_offer ||
        piece->head.town || piece->head.ahead || GroupAt(l, l.lockstep->Next()).Has(*from) || (l.arrival && l.arrival->asked().Has(*from))) {
        return;
    }
    l.had_offer = piece->number; // (once an offer: its head may come again)
    session::SayRefusal(*l.ctl, *from, piece->number);
    coop::LogTold(g_told, "row: link offer refused number=" + std::to_string(piece->number) + " player=" + std::to_string(from->number()) + " next=" + std::to_string(l.lockstep->Next()));
}

// The leader's copy: that word of one it took in. Out again, as it was: it stands where it stood.
void OfferRefused(Link &l, const transport::Received &received) {
    wire::Reader                       reader = received.datagram.payload("offer over");
    const std::optional<std::uint32_t> number = session::ReadRefusal(reader);
    const std::optional<PlayerNo>      from = received.datagram.header().from;
    if (number && from && l.offers && l.lockstep && l.offers->Refused(*from, *number)) {
        l.lockstep->NotComing(*from, session::OutWhy::kParted);
        coop::LogTold(g_told, "row: link offer refused by=" + std::to_string(from->number()) + " number=" + std::to_string(*number) + " next=" + std::to_string(l.lockstep->Next()));
    }
}

// This copy's own door while its meeting is on: whether it waits (the press does nothing; once in, the door parts it by the ordinary
// way). It does while the copy there has taken it in, or may be about to: who goes then would leave that copy waiting for a player that
// never comes. Never for a copy that has fallen silent, so no crash leaves a door shut.
bool DoorWaits(const Link &l) {
    if (!l.meeting || !l.arrival || !l.rejoin) {
        return false;
    }
    return session::DoorHeld(*l.lockstep, l.meeting->asked, l.arrival->head().has_value(), transport::Endpoint::NowMs() - l.meeting->began_ms);
}

// A player's word of where it stands, as it is heard (before its group's leader puts it in): one this copy takes in that went on by another
// door before it heard of its offer is out again at once, as parted (session Comings, Lockstep::NotComing), its offer over.
void HeardWhere(Link &l, const session::WorldCommand &words) {
    for (int i = 0; i < words.count; ++i) {
        const WorldWord &word = words.words[static_cast<std::size_t>(i)];
        if (word.what != WorldWhat::kWhere || word.index == 0) {
            continue;
        }
        const bool open = l.offers && l.offers->Offered(words.player);
        if (l.comings.Heard(words.player, word.index - 1u, open)) {
            coop::LogTold(g_told, "row: link went on player=" + std::to_string(words.player.number()) + " number=" + std::to_string(word.index - 1) +
                                      " next=" + std::to_string(l.lockstep->Next()));
            l.lockstep->NotComing(words.player, session::OutWhy::kParted);
            l.offers->Done(words.player);
        }
    }
}

// The arrival of everyone a door takes, on its step, on every copy that has them: one number past every one known.
void DoorNumbers(wire::PlayerSet go, std::uint32_t door) {
    session::Standings all;
    KnownStandings(all);
    const std::uint32_t number = session::NextArrival(all);
    for (PlayerNo player : AllPlayers()) {
        if (go.Has(player)) {
            Arrives(player, number, door == kWayBehind ? door | number : door);
        }
    }
    coop::LogTold(g_told, "row: link arrives number=" + std::to_string(number) + " door=" + (door == 0 ? "out" : door == kWayBehind ? "way" : "in"));
}
