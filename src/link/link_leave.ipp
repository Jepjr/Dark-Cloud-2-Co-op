// link_leave.ipp: one player takes a way out, the others stay (part of link.cpp, included in place: no unit of its own; s9-part-house,
// s9-floors-apart, design-principles G1, G2). Jep, 2026-12-16. DC1's answer: coop_worlds.cpp CoopWorldsTakeInterior, CoopWorldsTakeExitDecide
// (SplitTo), CoopWorldsGatePicker. Every copy knows the taker on the same step. On the taker's copy the others step out and it parts from
// the group (Lockstep::Part); on every other copy the taker steps out. A house's door parts within its step (CoopSeamTownDoorTaken), any
// other way out between two steps (LeaveFrame; players leave.hpp: the question's press, or the menu's act).

void StandOver(Link &l); // (link_loads.ipp: a word for a stop of this copy's game, taken back or taken on)

enum class Way { kTogether, kGoes, kStays, kWaits }; // nobody parts; this copy's players go, or stay; not now (DoorWaits)

// The way out that is no door: its arrival's number names what lies behind it (players.hpp kWayBehind), so two that came to a floor by
// themselves do not stand in one place there: each built its own (until a floor is built by an agreed number).
constexpr std::uint32_t kNoDoor = kWayBehind;

// LOCAL, lifetime: tick. Inside CoopSeamEventJump's own run of the event loop, which comes through the seam again.
struct JumpLook {
    bool inside = false;
};
JumpLook g_jump_look;

// A group's place is said before its load, so nobody is taken in where it stood (s9-items review, 1): its new number, standing nowhere
// until the place is built, on the step it goes, by every copy of the group alike: one that takes the group's frames again looks here too, or it
// finds the same in one look fewer and numbers it otherwise (a floor picked at its list, in the anchor's own frame: s10-list-desync).
void SayGoes(Link &l, wire::PlayerSet go) {
    l.between = true;
    l.numbered = true;
    l.forms = {}; // (the game ends every form at a floor's exit itself: dng_main.cpp:1157-1163)
    if (l.words.shadow && sync::Had().LooksAsGoes(go.bits())) {
        LookWords(l, true);
        TellKept(l);
    }
}

// On a floor till its opening is over too (an event nobody took), on the copy that comes and on the one there: the two are together once both
// play (DC1 coop_worlds.cpp:1699 MergeReady), so no opening is cut short, and the bodies can load (LoadBodiesAsGiver). The load leaves the
// opening asked for and the floor's mode its field's: it begins on the first step (dng_main.cpp:2361).
bool FloorOpens() {
    return CurrentPlace() == Place::kDungeon && (AskedNow().event || !WorldInField());
}

bool Between(Link &l) {
    const session::WayTaken way{l.loading > 0 || LeaveUnderWay() || l.again.UnderWay(), EventRuns(), FloorOpens(), AtFloorList()}; // (its own place again: the frame its mode ends in too)
    l.between = l.between && !way.over();
    l.built = l.built && (l.loading > 0 || !WorldInField());
    return session::StandsNowhere(l.between, way);
}

// Who goes as those players take a way out (a copy goes whole: one link, one place), and who stays: the group's members, one with no body here
// yet too (taken in anew while an event runs, its body waits for the event's end: players LoadJoinersBody).
// here: on a copy that goes, its own alone; the others that go do so on their own copies (s9-meet: they meet there).
std::pair<wire::PlayerSet, wire::PlayerSet> Sides(Link &l, wire::PlayerSet goes, bool here) {
    wire::PlayerSet present = GroupAt(l, l.lockstep->Next());
    for (PlayerNo player : AllPlayers()) {
        present = BodyOf(player) != nullptr ? present.With(wire::PlayerSet::Of(player)) : present;
    }
    return SidesOf(*l.ctl, l.start.own, goes, present, here);
}

bool AnyBody(wire::PlayerSet set) {
    bool any = false;
    for (PlayerNo player : AllPlayers()) {
        any = any || (set.Has(player) && BodyOf(player) != nullptr);
    }
    return any;
}

// Whether no other copy steps this place with this one: nobody of another copy is in its group.
bool AloneHere(Link &l) {
    return !l.lockstep || GroupAt(l, l.lockstep->Next()).Only(l.start.own) == GroupAt(l, l.lockstep->Next());
}

bool EveryCopyGoes(Link &l, wire::PlayerSet goes) {
    return Sides(l, goes, false).second.empty();
}

// Everyone here goes into a story scene, by that player's way: a split screen's window shows it once from here on (view window_copies.cpp; DC1
// coop_worlds.cpp:22039 CoopWorldsSceneSaid, kind 4). Someone stays: each copy that goes is a group of its own till they meet, so nothing is said.
void SayWayIn(Link &l, PlayerNo goer, wire::PlayerSet goes) {
    if (EveryCopyGoes(l, goes)) {
        WayInBegins(goer, Sides(l, goes, false).first.bits());
    }
}

// Everyone in the place goes by that door (a story scene to come behind it): one arrival, its number the same on every copy.
void AllGo(Link &l, std::uint32_t door) {
    const wire::PlayerSet all = Sides(l, wire::PlayerSet::All(), false).first;
    if (l.meeting) {
        MeetingEnds(l, "its players go on");
    }
    DoorNumbers(all, door);
    l.goers.Over();
    l.put_off.reset();
    SayGoes(l, all);
}

// A player leaves this place for good or till it is back, by a way out or by a cut: at once, or, while the event here is its own, once that is
// over (LeaveFrame): the copy that stays runs it on as that player's (DC1 coop_eventslots_ponds.ipp, coop-roompickup).
// in_place: by a cut, so it stands on in this place, in a group of its own.
void StepOutOrStand(Link &l, PlayerNo player, bool stands, bool keeps_where, bool in_place) {
    if (stands && InItsEvent(player)) {
        l.stands.Stands(player, {.cut = keeps_where, .in_place = in_place, .from = l.lockstep->Next()}); // (a way out's goer keeps no where: not cut off)
        return;
    }
    StepOut(player, keeps_where, in_place);
}

// Whether a player whose body still stands in its event here will not end it: it said since that it is in another place (its word is new when its
// arrival is later than that of everyone here), or it is not back after the gone rule's frames (its copy died: no word of it comes). By what
// every copy of the group has alike. The event runs on from there as that of who is here, its windows and its camera ended by itself.
bool EndsItNoMore(const Link &l, PlayerNo player) {
    if (l.lockstep->Next() - l.stands.Of(player).from > session::kHoldMost) {
        return true;
    }
    const PlayerAway &away = SessionRow(player).away;
    bool              newest = away.stands != 0 && StandsNow(l) != 0 && !StandsWithUs(l, player);
    for (PlayerNo each : AllPlayers()) {
        newest = newest && (each == player || l.stands.Has(each) || BodyOf(each) == nullptr || SessionRow(each).away.number < away.number);
    }
    return newest;
}

// On a copy that goes: of the others that go the same way, each copy's lowest player (session scene_goers.hpp: one of them starts the scene behind it).
wire::PlayerSet GoToo(Link &l, wire::PlayerSet goes) {
    const wire::PlayerSet go = Sides(l, goes, false).first;
    wire::PlayerSet       with;
    for (PlayerNo player : AllPlayers()) {
        with = go.Has(player) && !l.start.own.Has(player) && LowestOf(l.ctl->CopyOf(player)) == player ? with.With(wire::PlayerSet::Of(player)) : with;
    }
    return with;
}

// The taker goes, and those who said yes to its story scene: who goes along (their copies' players), who stays, their
// words, their bodies, the arrival's number. stands: on a copy that stays the taker's body is its event's until that is over (LeaveFrame steps it out then). In a frame this copy replays its own player's way
// out is one of the group's (DC1 netplay_api.ipp NetplayStarLeaverOut): this copy stays, as every copy that did not go stayed then.
// once: a script's jump, which no press asks again: it never waits for a meeting (DoorWaits). A meeting whose offer this copy has taken up is
// left to MeetingFrame then, which gives that offer back from the next place, as for any change of place by no door.
Way TakeWay(Link &l, PlayerNo goer, wire::PlayerSet goes, std::uint32_t door, bool stands, bool once = false) {
    const bool replays = Replays(l, l.lockstep->Next() - 1);
    if (const wire::PlayerSet stays = Sides(l, goes, false).second; !stays.empty() && !AnyBody(stays)) { // (the group's answer: the same on every copy)
        // Nobody who stands here would stay: a body comes in beside one that is here (players LoadJoinersBody, JoinPlace), so a member left
        // alone without one would never have it. The group goes as one, on every copy alike, and that body comes in at the next place.
        coop::LogTold(g_told, "row: link way player=" + std::to_string(goer.number()) + " takes everyone: who would stay has no body here");
        LeavePays(goer);
        AllGo(l, door);
        return Way::kTogether;
    }
    const bool here = !goes.Only(l.start.own).empty() && !replays;
    const wire::PlayerSet with = here ? GoToo(l, goes) : wire::PlayerSet();
    const auto [go, stay] = Sides(l, goes, here);
    if (here && stay.empty() && !once && DoorWaits(l)) { // (alone in its group: no other copy steps this door)
        if (!std::exchange(l.way_waits, true)) {
            coop::LogTold(g_told, "row: link door waits next=" + std::to_string(l.lockstep->Next()));
        }
        return Way::kWaits;
    }
    l.way_waits = false;
    LeavePays(goer); // (it goes from here on: a menu's way out is paid while its player stands here on every copy, players way_price.hpp)
    if (here && l.meeting && !(once && stay.empty() && l.arrival && l.arrival->head())) {
        MeetingEnds(l, "its player goes on");
    }
    if (here && stay.empty() && (!l.offers || (l.offers->Waiting().empty() && !l.offers->Open()))) {
        DoorNumbers(go, door); // (nobody else here, nor on the way: the game's own way)
        l.goers.Over();
        SayGoes(l, go);
        // The place its anchor starts at is left, and a way within the town's mode starts no area, so no newer one takes its place. Who came by it
        // replayed this way as a leaver's and stood on where nobody is, unlike from then on (DCO2-NEW-coop-s10-key-board).
        if (l.offers) {
            AnchorLeft(l);
            l.offers->Drop();
        }
        return Way::kTogether;
    }
    coop::LogTold(g_told, "row: link door player=" + std::to_string(goer.number()) + " next=" + std::to_string(l.lockstep->Next()) +
                              (here ? " goes" : " stays"));
    DoorWords(l, go, here);
    if (here) {
        StandOver(l);
        if (l.load) {
            l.load->Stop();
            l.load.reset();
        }
        l.lockstep->Part(); // (nobody is waited for: its reader thread says its last frames again, in the door's load too)
        if (l.offers) { // (an offer of the place it leaves is over, and so is every ask of it)
            AnchorLeft(l);
            l.offers.reset();
            l.offers = std::make_unique<session::Offers>(*l.endpoint, l.start.own, l.start.session);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if ((here ? stay : go).Has(player)) {
            StepOutOrStand(l, player, !here && stands, here, false); // (who stays may have said already that it stands elsewhere: cut off, and held here since; it says it once)
            l.took[player.row()] = false; // (until its In: JoinTaken)
            l.went[player.row()] = true;
            if (!here && !replays) { // (old news in a replay, as a player gone there is: FollowApplied)
                SayArea(player, false);
            }
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (go.Has(player)) {
            MenuGoes(player);
        }
    }
    DoorNumbers(go, door); // (after the step out: what a body kept says where it went from)
    if (here) {
        l.put_off.reset();
        l.goers.Goes(with, *LowestOf(l.start.own), SessionRow(*LowestOf(l.start.own)).away.number);
        SayGoes(l, go);
        return Way::kGoes;
    }
    return Way::kStays;
}

// Between two steps: who went by an event's question steps out once that event is over here (its own "no" ran to its end, its camera,
// its window and its lock given back by the game), and a way out asked in the last step parts the players.
void LeaveFrame(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        if (l.stands.Has(player) && l.took[player.row()]) { // (in again where its body still stands: the one body, its event its own to end)
            l.stands.Over(player);
        }
        if (l.stands.Has(player) && (!InItsEvent(player) || EndsItNoMore(l, player))) {
            StepOut(player, true, l.stands.Of(player).in_place); // (its copy went at the "yes": it may have said where it stands before this event was over here, and says it once)
            l.stands.Over(player);
        }
        if (session::AbsentHere(l.stands, sync::Had().apart, player)) { // (a menu of their event: one nobody took is answered by who is here, players OutsidePlayer)
            LetEventMenuGo(player);
            if (!l.stands.Has(player)) { // (a copy cut off: nobody is stepped out there, so no EndsItNoMore ends their talk)
                HandEventOn(player);
            }
        }
    }
    const std::optional<PlayerNo> goer = LeaveAsked();
    if (!goer) {
        if (l.lockstep && !l.behind && l.loading == 0 && !l.load) { // (a copy catching up has no time to spare: it asks at the "yes")
            const long long began = transport::Endpoint::NowMs();
            AskWaysAhead();
            if (const long long ms = transport::Endpoint::NowMs() - began; ms > 2) {
                coop::LogTold(g_told, "row: link ways ahead next=" + std::to_string(l.lockstep->Next()) + " ms=" + std::to_string(ms));
            }
        }
        return;
    }
    if (!LeavePayable()) {
        LeaveAnswered(false, AloneHere(l));
        sync::StoryWayTaken();
        return;
    }
    if (!l.lockstep || l.doors_for_all) {
        LeaveAnswered(true, AloneHere(l)); // (the plain game's, one PC's players: everyone in the place)
        return;
    }
    if (AgainStopped(l, *goer)) {
        return;
    }
    wire::PlayerSet goes = wire::PlayerSet::Of(*goer);
    if (LeaveToStory()) { // a story scene to come behind it: everyone in the session is asked first, the goer held (sync-story StoryWay)
        const sync::WayAsk ask = sync::StoryWay(*goer, goes);
        if (ask == sync::WayAsk::kAsks) {
            return;
        }
        if (ask == sync::WayAsk::kEnds || EveryCopyGoes(l, goes)) {
            LeaveAnswered(ask == sync::WayAsk::kGoes, AloneHere(l)); // (cancelled: nobody goes; everyone here said yes: the game's own way, nobody parts)
            sync::StoryWayTaken();
            return;
        }
    }
    if (g_on_leave != nullptr) {
        g_on_leave();
    }
    if (const Way way = TakeWay(l, *goer, goes, kNoDoor, true); way != Way::kWaits) {
        if (way == Way::kStays) {
            AskAlong(*goer, AlongAct()); // (who stays on a floor is asked to come along: view along_box.cpp)
        }
        if (way != Way::kStays && (l.again.UnderWay() || LeaveCalled())) {
            EndOwnMenuWithMode(); // (one its player opened since the way out was asked: a town's end of mode ends none)
        }
        LeaveAnswered(way != Way::kStays, way == Way::kGoes || AloneHere(l)); // (kGoes: it has parted)
        sync::StoryWayTaken();
    }
}

// A load of the whole place's group (a story's scene, a defeat: nobody parts), while others are apart: an arrival as well.
// A floor's monsters are a load of their own after its map's, in the one event that opens it: the same arrival.
void LoadNumbers(Link &l) {
    if (std::exchange(l.built, false) && !WorldInField()) {
        return;
    }
    if (!std::exchange(l.numbered, false) && sync::Had().apart.Any() && !l.rejoin) {
        const wire::PlayerSet group = GroupAt(l, l.lockstep->Next());
        DoorNumbers(group, kNoDoor);
        SayGoes(l, group);
        l.numbered = false;
    }
}
