// link_again.ipp: needed where a line drops while two friends stand in different parts of Palm Brinks (state load_again.hpp says why). This copy's place
// loaded again by the record of a state that was refused for its counts (part of link.cpp, included in place: no unit of its own; s14-friend-meets-host). Jep, 2026-12-23. The rule and its bound: state load_again.hpp. DC1's answer:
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
        case state::LoadAgain::Refusal::kSpent: what = "spent"; break; // (loaded by that player's record already, and it says no other)
        case state::LoadAgain::Refusal::kNoRecord: what = "none"; break; // (the giver has none: a process that loaded nothing linked)
    }
    if (!l.again.Due()) { // (no load here helps now: asked on, and the giver gives as something changed there or here: StateMayFit. Before, a hold till a place changed)
        l.again.HoldOver();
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

// The parts of the town that player's copy holds, by its word (players town_parts.hpp): in a house, where none is read, the one its door stands in.
TownRooms RoomsOf(PlayerNo player) {
    const PartsWord word = PartsWord::From(SessionRow(player).away.part);
    return word.rooms.Code() != 0 || !IsTownPart(word.own) ? word.rooms : TownRooms{{word.own}};
}
// ... and the part a load by them is asked with (0: not told, or elsewhere).
int PartAmong(PlayerNo player, int own) {
    return SessionRow(player).away.part == 0 ? 0 : PartToAsk(RoomsOf(player), own);
}

// That part, of the giver whose state was refused.
int PartOfGiver(const Link &l) {
    const std::optional<PlayerNo> giver = PlayerNo::FromNumber(l.again.For());
    return giver ? PartAmong(*giver, TownAround(*LowestOf(l.start.own))) : 0;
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
        const std::optional<WayAgain> way = why == nullptr ? AgainWay(own, PartOfGiver(l)) : std::nullopt;
        const std::optional<PlaceKey> place = way ? sync::KeyAhead(way->place) : std::nullopt;
        if (place && next < l.again_next) {
            return; // (asked a moment ago, and not taken: a story scene would begin there, or an event was first)
        }
        if (place && AskAct(own, way->act)) {
            l.again_place = *place;
            l.again.Asked();
            if (const std::optional<PlayerNo> giver = PlayerNo::FromNumber(l.again.For())) {
                l.back_inside.Asked(*giver, DoorBehind());
            }
            why = l.again_next != 0 ? "its step: an event, or a story scene to come there" : nullptr;
            l.again_next = next + kAgainFrames;
            if (why == nullptr) {
                coop::LogTold(g_told, "row: link load again asked next=" + std::to_string(next) + " place=" + PlaceName(*place));
            }
        }
    }
    if (const std::optional<PlayerNo> giver = PlayerNo::FromNumber(l.back_inside.Giver()); giver && !under_way && l.loading == 0 && !l.load && !l.behind && BodyOf(own) != nullptr) {
        const bool inside = DoorBehind() != 0;
        if (l.back_inside.Goes(inside, !inside && CurrentPlace() == Place::kTown && FieldAlone() && !OwnMenuUp(l), SessionRow(*giver).away.house)) {
            const bool asked = AskAct(own, PlayerAct{ActKind::kGoIn, {}, {}, {}, giver->number()});
            coop::LogTold(g_told, "row: link load again in by the door asked=" + std::to_string(asked ? 1 : 0) + " next=" + std::to_string(next));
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
// so that no refusal asks for loads without end: an anchor's whose offer came first (its mode exit names a menu next); HasMet clears that one.
void AgainStarts(Link &l) {
    const std::optional<PlaceKey> place = sync::PlaceLoading();
    const bool                    there = !place || l.again_place.Same(*place);
    l.again.Starts(there, !there && (place->floor != 0 || place->door == 0));
    if (l.again.Record() != nullptr) {
        l.back_inside.Loads();
    }
}

// The record a load of ours counts from, before that of whoever stood there first: its state was refused, so it is the one to be met, for as
// long as it stands in that town or in a house of it (whose key names the house's map, so its place is as it was at the refusal).
const state::LoadRecord *AgainRecord(const Link &l, const std::optional<PlaceKey> &place) {
    const std::optional<PlayerNo> giver = PlayerNo::FromNumber(l.again.Giver());
    if (!giver || SessionRow(*giver).away.stands != l.again_stands) {
        return nullptr;
    }
    return place && l.again_place.Same(*place) ? l.again.Record() : nullptr;
}

// ---- Palm Brinks' parts (s10-part-given, s10-part-each; core town_map.hpp) ----
// A state goes in only over the parts its giver holds: so who comes loads the town with those, slot 1's by the game's own way for a save made in a part
// (EditMapJump's 11 to 14), the others' after it (players town_parts.hpp), and nobody there does anything. DC1's answer: netplay_catchup.cpp:91, the
// giver's place by name, :1705 LeaveForState. Alike on every copy of the comer's group: it goes by the words of who stands there, as the villagers do.
// Nothing: the load brings what it brings alone.
std::optional<TownRooms> RoomsComing(const Link &l, int map_no) {
    if (!l.lockstep || !sync::Had().apart.Any() || TownMap(map_no, -1, false) != kTownOfParts) {
        return std::nullopt;
    }
    const std::optional<PlaceKey> place = sync::PlaceLoading();
    if (!place || place->floor != 0) {
        return std::nullopt;
    }
    const std::optional<PlayerNo> there = AgainRecord(l, place) != nullptr ? PlayerNo::FromNumber(l.again.Giver()) : StandsAt(*place);
    if (!there || SessionRow(*there).away.part == 0) {
        return std::nullopt;
    }
    const TownRooms rooms = RoomsOf(*there);
    coop::LogTold(g_told, "row: link parts of player=" + std::to_string(there->number()) + " parts=" + std::to_string(rooms.part[0]) + "," + std::to_string(rooms.part[1]) + "," +
                              std::to_string(rooms.part[2]) + " own=" + std::to_string(map_no));
    return rooms;
}

// ... and out of a house there, the one load no map jump is: beside a friend who stands outdoors. Before, it brought the part of its door alone in slot 1,
// the friend held two, and the town was loaded a second time before the two met.
void RoomsOutOfHouse(const Link &l) {
    const std::optional<PlaceKey> place = sync::PlaceLoading();
    const int                     around = TownAround(*LowestOf(l.start.own));
    if (!sync::Had().apart.Any() || !place || place->floor != 0 || !(around == kTownOfParts || IsTownPart(around))) {
        return;
    }
    const std::optional<PlayerNo> there = AgainRecord(l, place) != nullptr ? PlayerNo::FromNumber(l.again.Giver()) : StandsAt(*place);
    if (!there || SessionRow(*there).away.part == 0 || SessionRow(*there).away.house != 0) {
        return; // (in a house itself: it holds none)
    }
    const TownRooms rooms = PartsWord::From(SessionRow(*there).away.part).rooms;
    const bool      asked = RoomsAskedAtDoor(rooms);
    coop::LogTold(g_told, "row: link parts at the door of player=" + std::to_string(there->number()) + " parts=" + std::to_string(rooms.part[0]) + "," +
                              std::to_string(rooms.part[1]) + "," + std::to_string(rooms.part[2]) + " asked=" + std::to_string(asked ? 1 : 0));
}

// The parts of the town this copy holds, outdoors, as one number (0: not that town, or in a house: a house is read in a part's place).
int PartHere() {
    const int part = CurrentPlace() == Place::kTown && DoorBehind() == 0 ? TownAround(*LowestOf(g_link.start.own)) : 0;
    return part == kTownOfParts || IsTownPart(part) ? 1 + static_cast<int>(RoomsNow().Code()) : 0;
}

// Where a hold stands, and where its giver does: with the parts each has, as others may let the state in.
std::uint64_t HoldPlace() {
    const std::uint64_t place = PlaceHere();
    return place == 0 ? 0 : std::max<std::uint64_t>(1, place ^ static_cast<std::uint64_t>(PartHere()) * 0x9E3779B97F4A7C15ull);
}
