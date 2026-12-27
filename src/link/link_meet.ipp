// link_meet.ipp: players who went apart by a door meet again in one place (part of link.cpp, included in place: no unit of its own;
// s9-meet, design-principles B4, G2). Jep, 2026-12-16. DC1's answer: coop_worlds.cpp MergeReady, ThereFirst, ThereSplit.
// One rule for who followed and who stayed: every arrival has a number, given on the door's own step on every copy of the group
// (players Arrives); a group's members say where they stand, the door behind them and who leads them in one word (kWhere). A copy
// whose group stands where another's does, and was not there first, asks the copy that leads the first one's group (session
// arrivals.hpp) for its state, by the one way in (RejoinAsk), and plays on meanwhile; the copy that was there first serves and goes
// on playing. Twin host-always-sends: the lowest player number counts as the first wherever it stands.

constexpr int kLeaderBits = 3; // a place's word: the place, and in its low bits the row of the player that leads the group there
static_assert(kMaxPlayers <= 1 << kLeaderBits);

wire::PlayerSet PartedFrom(const Link &l);                  // (link_words.ipp)
wire::PlayerSet GroupAt(const Link &l, session::Tick frame); // (link_words.ipp)
wire::PlayerSet CopyOf(PlayerNo of);
wire::PlayerSet PlayersOf(std::uint32_t bits);               // (link_words.ipp)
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
void HasMet(Link &l, PlayerNo player, bool by_state);         // (link_state.ipp)
void HasMetGroup(Link &l, bool by_state);                    // (link_state.ipp)
void StateOver(Link &l);                                    // (link_state.ipp)
std::uint64_t StandsHere(const Link &l);                     // (link_state.ipp)
session::Building BuildingHere(const Link &l);               // (link_state.ipp)
bool LooksOpen(const Link &l);                               // (link_state.ipp)
bool OfferState(Link &l, PlayerNo arriver, session::Tick pads_from, std::optional<session::OfferHead> *head); // (link_state.ipp)
bool FarLink(const Link &l, PlayerNo arriver);                                                                  // (link_pages.ipp)
session::Barred StateMayFit(Link &l, PlayerNo arriver, bool refused); // (link_state.ipp)
void NewcomerTaken(Link &l, const session::OutCommand &out, session::Tick frame);                  // (link_newcomer.ipp)
bool NewcomerSaid(Link &l, PlayerNo arriver, std::vector<session::Command> &commands);             // (link_newcomer.ipp)
bool AsksAnchors(const Link &l, PlayerNo player);                                                  // (link_newcomer.ipp)
void AnchorLeft(Link &l);                                                                          // (link_newcomer.ipp)
bool ComesByTown(Link &l, PlayerNo arriver);                                                       // (link_newcomer.ipp)
void NewcomerRows(Link &l);                                                                        // (link_newcomer.ipp)
void TownRecordTaken(Link &l, const std::vector<unsigned char> &rows);                             // (link_newcomer.ipp)
void StartInTown(Link &l, const session::OfferHead &head);                                         // (link_newcomer.ipp)

// The place this copy's group stands in, loaded (state PlaceNow), with the door behind it: every house of a kind is one map inside.
// 0: none a state is put in at. By the step's own values alone, so every copy of the group has the same.
std::uint64_t PlaceHere() {
    const std::uint64_t place = Between(g_link) ? 0 : state::PlaceNow();
    const std::uint64_t mixed = place ^ static_cast<std::uint64_t>(DoorBehind()) * 0x9E3779B97F4A7C15ull;
    return place == 0 ? 0 : std::max<std::uint64_t>(session::kAsksAsItBuilds + 1, mixed);
}

// Where it stands, for whom it meets (state PlaceStood: a town's Georama mode is the town): its members' word.
std::uint64_t PlaceStoodHere() {
    const std::uint64_t place = Between(g_link) ? 0 : state::PlaceStood();
    const std::uint64_t mixed = place ^ static_cast<std::uint64_t>(DoorBehind()) * 0x9E3779B97F4A7C15ull;
    return place == 0 ? 0 : std::max<std::uint64_t>(1, mixed);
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
    const std::uint32_t stands = SessionRow(arriver).away.stands >> kLeaderBits, here = StandsNow(l) >> kLeaderBits;
    const char *const   why = stands == 0 ? "its place is not known" : stands != here ? "its word says another place" : place != 0 && place != PlaceHere() ? "its ask says another place" : "it went on since it asked";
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

// Whether this copy's way back is a rejoin alone (session Lockstep::RejoinsOnly).
// there: who stands where this copy does. With company it goes back to the group that named it gone in one place alone: elsewhere that group's offer is a
// load, away from whom it plays with, which its player asked for by nothing (twin company-anywhere). They stand in one place later: it asks then.
bool RejoinsOnly(const Link &l) {
    const std::optional<PlayerNo> leader = l.lockstep->CutAt().leader;
    wire::PlayerSet               there;
    for (PlayerNo player : AllPlayers()) {
        there = StandsWithUs(l, player) ? there.With(wire::PlayerSet::Of(player)) : there;
    }
    return l.lockstep->RejoinsOnly(leader && l.newcomer[leader->row()] != Newcomer::kNone, there);
}

// Whether a player apart plays with others, by the words of where they stand and who leads there: it is led by another copy's player, or leads one. Not by
// a word from before it was out of this group (its leader here), nor by one that names who quit.
bool HasCompany(const Link &l, PlayerNo player) {
    const wire::PlayerSet copy = CopyOf(player);
    const auto            elsewhere = [&](PlayerNo of) { return !l.lockstep->members().Now().in.Has(of) && !l.lockstep->Quit(of); };
    for (PlayerNo each : AllPlayers()) {
        const std::uint32_t           stands = SessionRow(each).away.stands;
        const std::optional<PlayerNo> leads = stands != 0 ? PlayerNo::FromRow(static_cast<int>(stands & ((1u << kLeaderBits) - 1))) : std::nullopt;
        if (leads && elsewhere(each) && elsewhere(*leads) && copy.Has(each) != copy.Has(*leads)) {
            return true;
        }
    }
    return false;
}

// The player whose copy this one's group is to ask: who leads the first one there; nothing where this group was there first, or
// stands with nobody.
// A copy cut off takes a new arrival as it is cut (FollowApart): where both stand still as the link is back, the group it was cut from was
// there first (s9-drop-kept).
std::optional<PlayerNo> MeetingWith(const Link &l) {
    const wire::PlayerSet apart = session::MayAnswer(*l.lockstep, PartedFrom(l));
    if (apart.empty()) {
        return std::nullopt;
    }
    session::Standings all;
    KnownStandings(all);
    const std::optional<PlayerNo> asked =
        session::WhomToAsk(all, GroupAt(l, l.lockstep->Next()), apart, StandsNow(l) >> kLeaderBits, SwitchOn(TestSwitch::kHostAlwaysSends));
    return asked && apart.Has(*asked) ? asked : std::nullopt;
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
// there first says so too). The log's alone: nothing reads it (s9-town-record: a comer that never met, job 82468).
void MeetDeclined(Link &l) {
    std::string why;
    if (l.lockstep && !PartedFrom(l).empty()) {
        session::Standings all;
        KnownStandings(all);
        const std::uint32_t here = StandsNow(l) >> kLeaderBits;
        bool                any_here = false;
        for (PlayerNo player : AllPlayers()) {
            any_here = any_here || (PartedFrom(l).Has(player) && here != 0 && all[player.row()].place == here);
        }
        const std::optional<PlayerNo> met = MeetingWith(l);
        if (l.arrival || l.load || l.loading != 0) {
            why = l.arrival ? "it asks already" : "it loads";
        } else if (here == 0) {
            why = "this copy's group stands in no place (between two, or none a state is put in at)";
        } else if (!any_here) {
            why = "nobody apart stands here by its word";
        } else if (!met) {
            why = "this group was here first: it is asked, it asks nobody";
        } else if (!WorldAllTold(*met)) {
            why = "player " + std::to_string(met->number()) + "'s copy has not answered every word this copy said to it (its record, its world)";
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
// offer it had is never taken after.
void AskOver(Link &l) {
    if (l.arrival->head()) {
        l.had_offer = l.arrival->head()->number;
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

// Whether this copy's ask to come back goes on now that its old group has it as parted (session AskStands): asked of everybody else, so whoever leads
// there serves it, a new leader too. A place said before the cut, from an earlier parting, is not known to be where one stands now (SaysWhere, said_before).
bool AskStands(const Link &l) {
    wire::PlayerSet unknown = session::MayAnswer(*l.lockstep, PartedFrom(l)); // (who quit, or is heard no more, serves nothing)
    for (PlayerNo player : AllPlayers()) {
        const PlayerAway &away = SessionRow(player).away;
        unknown = session::SaysWhere({away.stands, away.number}, l.said_before[player.row()]) ? unknown.Without(wire::PlayerSet::Of(player)) : unknown;
    }
    return session::AskStands(l.lockstep->CutOff(), SessionRow(*l.returning).away.number != l.arrival->StoodBy(), l.leader, MeetingWith(l), unknown);
}

// Such an ask, as the place of the one it meets is known: the meeting's from here, so its door waits and it ends as any meeting's (MeetingFrame).
void AskMeets(Link &l) {
    if (!l.arrival || !l.rejoin || l.meeting || RejoinsOnly(l) || !AskStands(l)) {
        return;
    }
    if (const std::optional<PlayerNo> met = MeetingWith(l)) {
        MeetingBegins(l, *met);
    }
}

void MeetingEnds(Link &l, const char *why) {
    coop::LogLine("link: frame %lld: the meeting with player %d ends before it: %s\n", static_cast<long long>(l.lockstep->Next()),
                  l.meeting->asked.number(), why);
    coop::LogTold(g_told, "row: link meets no more player=" + std::to_string(l.meeting->asked.number()) + " why=" + why);
    AskOver(l);
}

// Each frame of a meeting not done yet: whether there is still somebody to meet.
void MeetingFrame(Link &l) {
    if (!l.meeting || !l.arrival || !l.rejoin) {
        return;
    }
    const PlayerAway             &there = SessionRow(l.meeting->asked).away;
    const std::optional<PlayerNo> leads = there.stands != 0 ? PlayerNo::FromRow(static_cast<int>(there.stands & ((1u << kLeaderBits) - 1))) : l.meeting->asked;
    if (const char *why = session::MeetingOver(*l.lockstep, l.meeting->asked, PartedFrom(l).Has(l.meeting->asked), l.meeting->number, there.number, leads, l.arrival->head().has_value())) {
        MeetingEnds(l, why);
    } else if (MapHere() != l.meeting->map) { // (by no door: an offer it had is given back first, so the copy there takes it out again)
        const long long now = transport::Endpoint::NowMs();
        if (l.arrival->head()) {
            StateRefused(l, "this copy is in another place");
            l.meeting->back_ms = now;
        } else if (now - l.meeting->back_ms > kReturnFlushMs) {
            MeetingEnds(l, "this copy is in another place");
        }
    }
}

// A copy not cut off whose player opened the Georama mode with an offer on its way, a meeting's or its old group's: it would wait for the mode's end with
// this player at rest there, and in the end hold the group. Given back, the copy there takes it out again; the ask goes on as one who builds (StandsHere).
void BuilderGivesBack(Link &l) {
    if (l.arrival && l.rejoin && !l.mode_left && l.arrival->head() && !l.lockstep->CutOff() && BuildingHere(l).here && !SwitchOn(TestSwitch::kBuilderKeepsOffer)) {
        StateRefused(l, "its player builds");
    }
}

// A copy with company that asked its old group back, and stands in another place than it by now: an offer it has is given back, never put here (nor its
// anchor loaded: Return), so the copy there takes it out again; then the ask is over (AskEnds).
void CompanyStays(Link &l) {
    if (l.arrival && l.rejoin && !l.meeting && !l.mode_left && l.cut_asks && l.arrival->head() && l.lockstep->CutFrom() && !l.lockstep->CutOff() && !RejoinsOnly(l)) {
        StateRefused(l, "the group this copy was cut from stands in another place than its own");
        l.back_ms = transport::Endpoint::NowMs();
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
