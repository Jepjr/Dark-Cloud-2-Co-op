// link_again.ipp: this copy's place loaded again by the record of a state that was refused for its counts (part of link.cpp, included in
// place: no unit of its own; s14-friend-meets-host). Jep, 2026-12-23. The rule and its bound: state load_again.hpp. DC1's answer:
// netplay_catchup.cpp:1705 LeaveForState (the arriver leaves for the giver's place and loads it there; the giver waits for nothing).
// The way there is the one every way out takes: an act of its player's, so each copy of its group steps it out on one frame (link_leave.ipp
// TakeWay), then the game's own change of mode into the place. It is an arrival as any, the newest there: it asks who was there first.

// Whose state it was: the player whose copy made the offer. Not the lowest of those asked: a rejoin asks every other copy, and another than the host may lead.
std::optional<PlayerNo> AgainGiver(const Link &l) {
    return l.arrival ? l.arrival->Server() : std::nullopt;
}

void AgainRefused(Link &l, const state::LoadRecord &record) {
    const std::optional<PlayerNo> giver = AgainGiver(l);
    if (!giver) {
        return;
    }
    if (CurrentPlace() != Place::kTown) { // (a floor's load heals the party and takes the floor's keys: not done for this, its own spec)
        l.again.Over();
        coop::LogTold(g_told, "row: link load again floor giver=" + std::to_string(giver->number()) + " load=" + std::to_string(record.load));
        return;
    }
    l.again_next = 0;
    l.again_why.clear();
    l.again_stands = SessionRow(*giver).away.stands;
    const char *what = "";
    switch (l.again.Refused(*giver, record)) {
        case state::LoadAgain::Refusal::kLoads: what = "loads"; break;
        case state::LoadAgain::Refusal::kSpent: what = "spent"; break; // (loaded by that player's record already: the hold stands)
        case state::LoadAgain::Refusal::kNoRecord: what = "none"; break; // (the giver has none: a process that loaded nothing linked)
    }
    coop::LogTold(g_told, std::string("row: link load again ") + what + " giver=" + std::to_string(giver->number()) + " load=" + std::to_string(record.load));
}

// A member with no body here yet: a way out would take it along (Sides: everyone goes where who stays has no body).
bool AnyBodyless(const Link &l) {
    const wire::PlayerSet group = GroupAt(l, l.lockstep->Next());
    for (PlayerNo player : AllPlayers()) {
        if (group.Has(player) && BodyOf(player) == nullptr) {
            return true;
        }
    }
    return false;
}

// Why that way out may not go now for these players of one copy; none: it may.
const char *AgainHeld(const Link &l, wire::PlayerSet goes) {
    if (AnyBodyless(l)) {
        return "a member's body is still to come";
    }
    const char *why = nullptr;
    for (PlayerNo player : AllPlayers()) {
        why = why == nullptr && goes.Has(player) ? AgainWaits(player) : why;
    }
    return why;
}

// Each frame while a load is due: the way out asked for once it may start. Whether a story scene would begin there is asked in the act's step, by
// every copy of the group, and costs them a run of the town's arrival script: after one not taken the next is kAgainFrames later, ten seconds.
constexpr session::Tick kAgainFrames = 300;
// ... and after one dropped on its frame for what a player did just then (AgainStopped), which the look before an ask sees for nothing.
constexpr session::Tick kDroppedFrames = 15;
void AgainFrame(Link &l) {
    const PlayerNo          own = *LowestOf(l.start.own);
    const session::Tick     next = l.lockstep->Next();
    const bool              under_way = ActsPending(own) || LeaveUnderWay() || l.between;
    const char             *why = nullptr;
    if (l.again.Asks(l.again.Held(), under_way, true)) {
        why = OwnMenuUp(l) ? "a menu of its player's" : DoorWaits(l) ? "its meeting's offer" : Between(l) || l.loading != 0 || l.load || l.behind ? "another load or way" : AgainHeld(l, l.start.own);
        const std::optional<WayAgain> way = why == nullptr ? AgainWay() : std::nullopt;
        const std::optional<PlaceKey> place = way ? sync::KeyAhead(way->place) : std::nullopt;
        if (place && next < l.again_next) {
            return; // (asked a moment ago, and not taken: a story scene would begin there, or an event was first)
        }
        if (place && AskAct(own, way->act)) {
            l.again_place = *place;
            l.again.Asked();
            why = l.again_next != 0 ? "its step: an event, or a story scene to come there" : nullptr;
            l.again_next = next + kAgainFrames;
            if (why == nullptr) {
                coop::LogTold(g_told, "row: link load again asked next=" + std::to_string(next) + " place=" + PlaceName(*place));
            }
        }
    }
    if (why != nullptr && l.again_why != why) {
        coop::LogTold(g_told, std::string("row: link load again waits next=") + std::to_string(next) + " for=" + why);
        l.again_why = why;
    }
}

// The frame that way out would part the players on, on every copy of the group alike, after the step it was asked in: what may not be left
// then ends it, and its copy asks anew. True: it is dropped.
bool AgainStopped(Link &l, PlayerNo goer) {
    const char *const why = AgainAsked() ? AgainHeld(l, CopyOf(goer)) : nullptr;
    if (why != nullptr) {
        coop::LogTold(g_told, "row: link load again dropped player=" + std::to_string(goer.number()) + " for=" + why);
        AgainDropped();
        l.again_next = l.start.own.Has(goer) ? l.lockstep->Next() + kDroppedFrames : l.again_next;
    }
    return why != nullptr;
}

// A load of this copy's starts: the one asked for, or another, and then that is over. A place not known counts as the one asked for,
// so that no refusal asks for loads without end: a twin's, or an anchor's whose offer came first (its mode exit names a menu next); HasMet clears that one.
void AgainStarts(Link &l) {
    const std::optional<PlaceKey> place = sync::PlaceLoading();
    const bool                    there = !place || l.again_place.Same(*place);
    l.again.Starts(there, !there && (place->floor != 0 || place->door == 0));
    l.again_kept = l.again_kept || l.again.UnderWay();
}

// This copy's player is with others from here, by a state or by their coming: a place put outside the step would be this copy's alone.
void KeptOver(Link &l) {
    if (std::exchange(l.again_kept, false)) {
        KeptPlaceOver();
    }
}

// The record a load of ours counts from, before that of whoever stood there first: its state was refused, so it is the one to be met, for as
// long as it stands in that town or in a house of it (whose key names the house's map, so its place is as it was at the refusal).
const state::LoadRecord *AgainRecord(const Link &l, const std::optional<PlaceKey> &place) {
    const std::optional<PlayerNo> giver = PlayerNo::FromNumber(l.again.Giver());
    if (!giver || SessionRow(*giver).away.stands != l.again_stands) {
        return nullptr;
    }
    return place && l.again_place.Same(*place) && !SwitchOn(TestSwitch::kLoadOwnCount) ? l.again.Record() : nullptr;
}
