// link_town.ipp: where one stands who comes back after a long cut (part of link.cpp, included in place: no unit of its own; s10-return-other-floor).
// Jep, 2026-12-26 (Jep's rule). A copy cut off past the gone rule is a group of its own (DC1's answer: coop_worlds.cpp DropApart). Heard again on a floor: if
// the group it was cut from is on that floor still it stays, and the two meet by the ordinary rule; if not, its player goes to the dungeon's town, as a load
// of the game puts one, by the floor map's own way there. Who takes in whom is not said here (link_meet.ipp).

enum class OldGroup { kUnheard, kUnknown, kOnThisFloor, kElsewhere }; // (nothing heard of any of it; heard, and not said yet where it stands; ...)

// Where the group this copy was cut from stands, by its players' own words since the cut. One that loads, or has not said its floor yet, is unknown. The floor
// list and a scene are the floor they are on: the floor's number is asked, never the place's name (which has them as places of their own).
// quiet: a copy of it is not heard. It says nothing for the others: one that crashed would else keep this player on the floor for good.
OldGroup OldGroupStands(const Link &l, bool &quiet) {
    const wire::PlayerSet cut_from = !l.beside.empty() ? l.beside : l.lockstep->CutAt().in.Without(l.start.own).Without(l.lockstep->members().Now().in);
    bool                  known = false, unknown = false;
    for (PlayerNo player : AllPlayers()) {
        if (!cut_from.Has(player) || l.lockstep->Quit(player)) {
            continue;
        }
        const PlayerAway                &there = SessionRow(player).away;
        const std::optional<PlayerPlace> place = PlaceOfWord(there.map);
        if (l.lockstep->Silent(player)) {
            quiet = true;
        } else if (!session::SaysWhere({there.stands, there.number}, l.said_before[player.row()])) {
            unknown = true;
        } else if (there.floor != 0 && FloorWay(there.floor, there.build) == DoorBehind()) {
            return OldGroup::kOnThisFloor;
        } else {
            (there.floor != 0 || (place && place->kind == Place::kTown) ? known : unknown) = true;
        }
    }
    return unknown ? OldGroup::kUnknown : known ? OldGroup::kElsewhere : OldGroup::kUnheard;
}

// Who came back to its friends on this floor, and they have not said yet that they stand here, or said that they left: its screen stays black for that (HoldArrival).
bool BesideWaits(const Link &l) {
    bool quiet = false;
    if (l.beside.empty() || CurrentPlace() != Place::kDungeon) {
        return false;
    }
    const OldGroup stands = OldGroupStands(l, quiet);
    return stands == OldGroup::kUnknown || stands == OldGroup::kElsewhere;
}

// Each frame. Judged once a cut, and never before that group is heard: who goes to a floor again afterwards goes there by its own choice. Who has a friend
// beside it since is not sent from them.
void TownFrame(Link &l) {
    COOP_ZONE("link: the town follows");
    const session::Lockstep::CutFrames &cut = l.lockstep->CutAt();
    TownWay                            &way = l.town_way;
    const bool                          alone = l.lockstep->members().Now().in.Without(l.start.own).empty();
    l.beside = alone && !l.lockstep->CutFrom() ? l.beside : wire::PlayerSet(); // (they met, or this copy is cut off: judged as any)
    const bool beside = !l.beside.empty();
    if (!beside && (!l.lockstep->CutFrom() || !cut.past_gone || way.judged == cut.own)) {
        return;
    }
    if (l.load || l.loading != 0 || l.behind || Between(l) || !alone) {
        return;
    }
    const PlayerNo own = *LowestOf(l.start.own);
    bool           quiet = false;
    const OldGroup stands = OldGroupStands(l, quiet);
    if (beside && CurrentPlace() == Place::kDungeon && stands != OldGroup::kElsewhere) {
        return; // (there still, or nothing new heard of them: the meeting's. Gone on while this copy loaded: to the town, as any friend who comes)
    }
    if (stands == OldGroup::kUnheard || (stands == OldGroup::kUnknown && CurrentPlace() == Place::kDungeon)) {
        return;
    }
    if (stands == OldGroup::kOnThisFloor || CurrentPlace() != Place::kDungeon) {
        way = TownWay{.judged = cut.own};
        l.beside = {};
        coop::LogTold(g_told, std::string("row: link town way none player=") + std::to_string(own.number()) + " why=" +
                                  (stands == OldGroup::kOnThisFloor ? "its group is on this floor" : "it is on no floor") + " next=" + std::to_string(l.lockstep->Next()));
        return;
    }
    if (quiet && way.heard < 0) { // (more than one was cut off by the same cable: they are heard again one after the other, and one may be on this floor)
        way.heard = l.lockstep->Next();
        way.next = way.heard + kAgainFrames;
    }
    if (ActsPending(own) || l.lockstep->Next() < way.next) {
        return;
    }
    const char                    *why = OwnMenuUp(l) ? "a menu of its player's" : DoorWaits(l) ? "its meeting's offer" : nullptr;
    const std::optional<PlayerAct> act = why == nullptr ? TownAct(own, &why) : std::nullopt;
    if (act && AskAct(own, *act)) {
        way.next = l.lockstep->Next() + kAgainFrames;
        coop::LogTold(g_told, "row: link town way asked player=" + std::to_string(own.number()) + " next=" + std::to_string(l.lockstep->Next()));
    } else if (why != nullptr && way.why != why) {
        way.why = why;
        coop::LogTold(g_told, "row: link town way waits player=" + std::to_string(own.number()) + " for=" + why + " next=" + std::to_string(l.lockstep->Next()));
    }
}
