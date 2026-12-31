// link_floor.ipp: the same floor for everyone who picks it (part of link.cpp, included in place: no unit of its own; s9-same-floor,
// design-principles G2). Jep, 2026-12-17. DC1's answer: coop_worlds.cpp CoopWorldsPeerFloorRand (a floor somebody stands on is built as
// that one's was), CoopWorldsAgreedFloorRand (nobody there: from numbers both sides have), CoopWorldsGatePicker.
// The game rolls a floor's plan, chests and monsters from the world's random stream at each visit, and each group's stream is its own. So
// while anybody is elsewhere the stream is put to one state as a floor is built: the one it was built from where a player stands on it, else
// one made of the last parting of everyone (WordsHad::parted), the floor and how many builds of it were made since, which two who pick it at once
// both have. Who stands on one build of a floor stands in one place (players OnFloor), so a meeting finds them as in a house
// (link_meet.ipp). Nobody there any more: that build has been counted, so it is a new floor, as in single player.

// The player of another group who stands at a place (a floor's build, a town's map, a house), by its own words: of several who was there
// first, as whom a comer asks. One key for every place (players PlaceKey; s9-town-record).
// One whose copy has fallen silent stands there still: every copy of a group builds a floor, picks a town's villagers and counts a load by this
// answer and must have the same one, while each hears a silence by its own clock (session Silent). Whom to ask leaves the silent out (MeetingWith).
// Nobody there, and the place a town outdoors: who stands in a house of it, whose group has that town loaded around the house (DC1's joiner lands in the
// town of the giver's house, by its checkpoint: netplay_catchup.cpp Checkpoint, building). A town loaded by this copy's own history alone never
// becomes that group's as its player follows them in: a house's door begins none of the town (s14-house-after-floor).
std::optional<PlayerNo> StandsAt(const PlaceKey &place) {
    PlayerAway      rows[kMaxPlayers];
    wire::PlayerSet parted;
    for (PlayerNo player : AllPlayers()) {
        rows[player.row()] = SessionRow(player).away;
        parted = sync::Had().apart.Of(player) == Apart::kParted ? parted.With(wire::PlayerSet::Of(player)) : parted;
    }
    return FirstThereOrInside(rows, parted, place, HouseOfTown);
}

// Whether the villagers a load asks for are the house's or part's (CoopSeamSubVillagers). SHARED, lifetime: tick (around one game call that
// runs alike on every copy of the group: CScene::LoadSubVillager).
bool g_sub_villagers = false;
// Whether the town's load that starts is a way out of a house (EditExitInterior). SHARED, lifetime: tick (told right before CoopSeamLoadStart, which takes it).
bool g_out_of_house = false;

// LOCAL, lifetime: process. RainForTest: set as a test's copy starts, before it has a session.
bool g_rain_for_test = false;

// Whether it rains on a floor, rolled by its way in before its map is loaded, so before FloorBuild (map/d/d02, d03, d04 load_floor: get_random_number_int(100),
// one in eight; no other dungeon's script rolls for a map). The rain is a map of its own, and who stands in another map stands in another place: a friend who
// came onto the host's floor with another roll never met the host. So the roll follows the map of who stands there, by that player's own word, and
// where nobody does the build that is agreed on, as the plan does. (Not in DC1: its floors have no weather.)
void FloorRoll(Link &l, int range, int *roll) {
    constexpr int kRainRange = 100, kRainOneIn = 8;
    if (range != kRainRange || AskingAhead() || CurrentPlace() != Place::kDungeon || !FloorWayEvent(EventNumberNow())) {
        return;
    }
    const std::optional<std::uint32_t> floor = sync::FloorBuilt();
    std::string                        from = "own";
    if (floor && l.lockstep && sync::Had().apart.Any()) {
        const std::optional<PlayerNo> there = StandsAt(PlaceKey{.floor = *floor});
        const std::optional<PlayerPlace> at = there ? PlaceOfWord(SessionRow(*there).away.map) : std::nullopt;
        const bool rain = at && at->kind == Place::kDungeon ? FloorInRain(SessionRow(*there).away.map)
                                                          : (there ? SessionRow(*there).away.build : sync::Had().NextBuild(*floor)) % kRainOneIn == 0;
        *roll = rain ? 0 : 1;
        from = there ? "player" + std::to_string(there->number()) : "agreed";
    } else if (g_rain_for_test) {
        *roll = 0;
        from = "test";
    }
    coop::LogTold(g_told, "row: link floor rain=" + std::to_string(*roll % kRainOneIn == 0 ? 1 : 0) + " floor=" + std::to_string(floor.value_or(0)) + " from=" + from);
}

void FloorBuild(Link &l) {
    COOP_ZONE("link: a floor to build");
    const std::optional<std::uint32_t> floor = sync::FloorBuilt();
    if (!floor) {
        return;
    }
    std::uint32_t build = RandWorldState();
    std::string   from = "own";
    if (l.lockstep && sync::Had().apart.Any()) {
        const std::optional<PlayerNo> there = StandsAt(PlaceKey{.floor = *floor});
        build = there ? SessionRow(*there).away.build : sync::Had().NextBuild(*floor);
        from = there ? "player" + std::to_string(there->number()) : "agreed";
        RandSetWorldState(build);
        sync::Had().Built(*floor, build);
    }
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player) && !SessionRow(player).away.away) {
            OnFloor(player, *floor, build);
        }
    }
    l.built = true;
    coop::LogTold(g_told, "row: link floor build floor=" + std::to_string(*floor) + " build=" + std::to_string(build) + " from=" + from +
                              " builds=" + std::to_string(sync::Had().builds[*floor]));
}

// A place's name in the log: "floor <n>", "town <map>", "town <map> house <door>".
std::string PlaceName(const PlaceKey &place) {
    if (place.floor != 0) {
        return "floor " + std::to_string(place.floor);
    }
    const std::optional<PlayerPlace> town = PlaceOfWord(place.map);
    return "town " + std::to_string(town ? town->map_no : -1) + (place.door != 0 ? " house " + std::to_string(place.door) : "");
}

// The player of another group who stands where a load goes (of several the first there, as whom a comer asks), and that place's name;
// none: why.
std::optional<PlayerNo> StandsWhere(const std::optional<PlaceKey> &place, std::string &where) {
    if (!place) {
        where = "it goes to no place a player stands in (the title, a menu)";
        return std::nullopt;
    }
    const std::optional<PlayerNo> there = StandsAt(*place);
    where = (there ? "" : "nobody of another group stands on ") + PlaceName(*place);
    if (there && !place->Same(KeyOf(SessionRow(*there).away))) {
        where += ", in its " + PlaceName(KeyOf(SessionRow(*there).away));
    }
    return there;
}

// What this copy heard of a player's copy's record: one a copy, said by the lowest of its players (session Ctl::Say).
state::LoadRecordHeard &RecordHeardOf(Link &l, PlayerNo player) {
    return l.records[LowestOf(CopyOf(player)).value_or(player).row()];
}

// ... and none of it any more, as its copy is gone or a new one took its seat: that one numbers its loads from 1 again.
void RecordGone(Link &l, PlayerNo player) {
    l.records[player.row()] = {};
    if (l.counted_from.first == static_cast<std::uint32_t>(player.number())) {
        l.counted_from = {};
    }
}

// For the rows: a player of another group stands on a floor by the words in here, and its copy's record is whole here: said once a floor
// and load, as what a load of this copy's can count from (test_come_along_floor's pick waits for it).
void SayFloorsHeard(Link &l) {
    for (PlayerNo player : AllPlayers()) {
        const std::uint32_t            floor = sync::Had().apart.Of(player) == Apart::kParted ? SessionRow(player).away.floor : 0;
        const state::LoadRecord *const record = floor != 0 ? RecordHeardOf(l, player).Whole() : nullptr;
        if (record != nullptr && std::exchange(l.floors_heard[player.row()], {floor, record->load}) != std::pair(floor, record->load)) {
            coop::LogTold(g_told, "row: link floor heard player=" + std::to_string(player.number()) + " floor=" + std::to_string(floor) + " load=" +
                                      std::to_string(record->load));
        }
    }
}

// A load's record (s9-return-in; state load_record.hpp; DC1's place checkpoint, netplay_catchup.cpp:85-160): the record a load that
// starts now counts from: that of the copy of the player who stands where it goes (`place`: sync PlaceLoading, or a go's place ahead,
// sync KeyAhead). None: it counts from its own history, as before, and why is said.
const state::LoadRecord *GroupRecord(Link &l, const std::optional<PlaceKey> &place, std::string &why, std::optional<PlayerNo> &whose) {
    const std::optional<PlayerNo> there = StandsWhere(place, why);
    if (!there) {
        return nullptr;
    }
    const state::LoadRecordHeard   &heard = RecordHeardOf(l, *there);
    const state::LoadRecord *const record = heard.Whole();
    if (record == nullptr) {
        why = "player " + std::to_string(there->number()) + " stands on " + why + " but its copy's record is not heard whole (load " + std::to_string(heard.Newest()) + ")";
        return nullptr;
    }
    why = "player " + std::to_string(there->number()) + "'s load " + std::to_string(record->load) + " on " + why;
    whose = there;
    return record;
}

// A load's start on a linked copy: its record is noted from here, counting from the group's where one stands where it goes. One place is
// several load calls before one frame (MainLoop's mode load, then dng_event.cpp's map and monsters, which go to "no floor": job 61876):
// the record found at the first is kept for the others (state::PlaceRecord), until the put of its meeting or a frame steps.
void LoadRecordStart(Link &l) {
    COOP_ZONE("link: the group's load record in");
    std::string                    why;
    const state::LoadRecord       *from = nullptr;
    const session::Tick            frame = l.lockstep->Next();
    AgainStarts(l);
    if (sync::Had().apart.Any()) {
        std::optional<PlayerNo>        whose;
        const std::optional<PlaceKey>  place = sync::PlaceLoading();
        const state::LoadRecord       *found = AgainRecord(l, place);
        if (found != nullptr) {
            whose = PlayerNo::FromNumber(l.again.Giver());
            why = "player " + std::to_string(l.again.Giver()) + "'s load " + std::to_string(found->load) + ", the refused state's, on " + PlaceName(*place);
        } else {
            found = GroupRecord(l, place, why, whose);
        }
        if (found != nullptr) {
            l.place_record.Found(*found, whose->number(), frame);
        } else if (place) {
            l.place_record.Over(); // (a place with no group's record: another place)
        }
        from = l.place_record.For(frame);
        if (from != nullptr && found == nullptr) {
            why = "player " + std::to_string(l.place_record.Player()) + "'s load " + std::to_string(from->load) + ", kept for this place's load calls before frame " +
                  std::to_string(frame) + " (" + why + ")";
        }
    } else {
        l.place_record.Over();
    }
    if (sync::Had().apart.Any() && CurrentPlace() == Place::kTown) { // (no word says it to the others: a match with a house of another part shows in both logs)
        coop::LogLine("link: load %lld starts in the town's part %d\n", l.loads, TownAround(*LowestOf(l.start.own)));
    }
    if (from != nullptr) {
        coop::LogLine("link: load %lld counts from %s (%zu arenas)\n", l.loads, why.c_str(), from->arenas.size());
    } else if (sync::Had().apart.Any()) {
        coop::LogLine("link: load %lld: no load record: %s\n", l.loads, why.c_str());
    }
    if (const std::optional<PlaceKey> place = sync::PlaceLoading(); l.again.UnderWay()) { // (a place not known: an anchor's own load, taken for it: AgainStarts)
        l.again.CountsBy(!place || AgainRecord(l, place) != nullptr);
    }
    l.counted_from = from != nullptr ? std::pair(l.place_record.Player(), from->load) : std::pair(0u, 0u);
    state::LoadRecordCounts(from);
}

// This copy's record (over all its loads) to the copies of these players (the one sender, words of one datagram).
void SayRecord(Link &l, wire::PlayerSet to) {
    if (!l.ctl || to.empty()) {
        return;
    }
    std::string held; // (each arena it holds, for the rows: a draw's, begun every frame, never one; job 55740)
    for (const state::LoadCounts &one : state::OwnLoadRecord().arenas) {
        char at[48];
        std::snprintf(at, sizeof at, " 0x%llx@%llu", static_cast<unsigned long long>(one.arena), static_cast<unsigned long long>(one.counts.generation));
        held += at;
    }
    coop::LogLine("link: record %u said, %zu arenas:%s\n", state::OwnLoadRecord().load, state::OwnLoadRecord().arenas.size(), held.c_str());
    for (const std::vector<unsigned char> &word : state::LoadRecordWords(state::OwnLoadRecord(), session::kCtlWordMost)) {
        unsigned char bytes[session::kCtlWordMost];
        wire::Writer  out(bytes);
        out.bytes(word.data(), word.size());
        l.ctl->Say(to, wire::Kind::kLoadRecord, out);
    }
}

// Who may come to stand where this copy stands, or it where they do: who is in its group or parted from it. Any other (a seat nobody
// took, a copy that died) is told as it comes in (RecordToArriver).
wire::PlayerSet RecordHearers(const Link &l) {
    return l.lockstep->members().Now().in.With(PartedFrom(l)).Without(l.start.own);
}

// ... at a start all are in from: every player of it. The members say so from frame 2 on alone: until then the leader's have nobody but its own first
// player, and its record went to nobody (s10-leader-record).
wire::PlayerSet RecordHearersAtStart(const Link &l) {
    return l.start.session.Without(l.start.own);
}

// A player another copy plays came in by an offer (its In applied on a live frame): its copy is told this copy's record, which it may
// never have heard: this copy's loads were before it (s9-record-with-join; DC1's checkpoint goes with the join: netplay_join.cpp:936-944).
void RecordToArriver(Link &l, PlayerNo player, session::Tick frame) {
    if (!l.start.own.Has(player) && frame >= l.lockstep->settings().own_from) {
        SayRecord(l, wire::PlayerSet::Of(player));
    }
}

// ... and its end: what it did, and its record to every copy it may meet. reload: a town's loaded again where its players stand (TownReloads), which is no
// load of this copy's by number: its lines say so.
void LoadRecordEnd(Link &l, const state::LoadCounted &counted, bool reload = false) {
    COOP_ZONE("link: the load record told");
    if (!reload) {
        l.again.Began(counted.arenas);
    }
    const std::string load = (reload ? "reload after load=" : "load=") + std::to_string(l.loads);
    coop::LogTold(g_told, "row: link load record " + load + " begun=" + std::to_string(counted.begun) + " set=" + std::to_string(counted.set) +
                              " refused=" + std::to_string(counted.refused) + " unbegun=" + std::to_string(counted.unbegun) + " ended=" + std::to_string(counted.ended) +
                              (counted.first_refused.empty() ? std::string() : " first=" + counted.first_refused));
    // (its textures by slot, what they cost on the wire, and the pool's next free slots: what the place enters next, alike on every copy
    // that loaded it, by whatever way: own_textures.hpp, s9-texture-map-jump)
    coop::LogTold(g_told, "row: link texture pool " + load + " textures=" + std::to_string(state::OwnLoadRecord().textures.size()) +
                              " bytes=" + std::to_string(state::LoadRecordBytes(state::OwnLoadRecord(), session::kCtlWordMost)) + " " + state::NextFreeSaid());
    SayRecord(l, RecordHearers(l));
}
