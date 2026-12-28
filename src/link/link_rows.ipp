// link_rows.ipp: the Roster's rows and all that goes to an arriver with them (part of link.cpp, included in place: no unit of its own). Jep, 2026-12-22.
void TakeIntoRoster(Link &l, PlayerNo player, std::optional<Character> pick); // (link_loads.ipp)

// The Roster's rows as an anchor carries them (its co-op part): each player's state, whether it said it quit, its hero, and whether the
// link took it in; then each player's hand (the item its own menu holds, as every copy's step has it: players' acts.cpp,
// DCO2-NEW-coop-s7-own-menu-acts), the count of its acts run (four bytes, low first) and its items on their way (each: whether, its mode,
// its landing place's kind, slot and hero, the item), then its Spectrumise's set-aside (an item: DCO2-NEW-coop-s7-own-menu-rest) and what a class change of its owes it (four bytes: s10-class-reward-kept); then the
// world's values of the game's statics an own part keeps for itself (view OwnStaticsWorld: the menu's refresh count, which a copy that
// comes back had its own of, s7-drop-hold); then the session settings in force, a byte each (players SessionSettingsBytes: the arriver
// plays on the leader's, DCO2-NEW-coop-s7-host-settings); then whose the game's globals are
// (players lead::Globals); then the parts of no fixed length, each after its own (four bytes, low first):
// the world's words the group has (core words_had.hpp: the frames after put none in twice, s9-world-words), the words this copy keeps for
// players apart and where its last look lay behind the record (s9-words-kept: should the arriver come to lead, it goes on saying them), the
// towns' things, the hero trades' rows (asks, counts and turns: summed, s9-trade-apart); last every profile's bag the world keeps (players
// BagsCarried: DCO2-NEW-coop-s7-profile-bags, so a seat's bag and a profile's kept bag are the leader's on the arriver). Read back through
// the checked reader. After the questions, other mods' values that outlive a place (players ModValuesCarried) and the items between players (players
// items_between.hpp), then the lent heroes and the item board as they are played (players loan.hpp AsPlayed), then the story as the group came onto its floor (players before_fight.hpp; taken
// at the area's start too, after the arriver's own load of that floor), then the game's own values of every player (players PlayersValuesCarried; taken at the area's start: TakeSwapValues). Last, in a town's save alone, the load record its town is loaded by (link_newcomer.ipp TownRecord; none: no bytes), and its `away` rows say where the giver's group stands.
constexpr std::size_t kRowBytes = 4;
constexpr std::size_t kFlightBytes = 5 + PlayerUserData::kPlaceBytes;
constexpr std::size_t kHandBytes = PlayerUserData::kPlaceBytes + 4 + PlayerUserData::kFlights * kFlightBytes + PlayerUserData::kPlaceBytes + 4;
// The row's hero: of a player out, its pick if it is on its way in, else none (kNoHero).
constexpr unsigned char kNoHero = 0xFF;
unsigned char HeroByte(const roster::Entry &entry) {
    const std::optional<Character> hero = entry.state != roster::Member::kOut ? std::optional<Character>(entry.character) : roster::PickOf(entry.player);
    return hero ? static_cast<unsigned char>(hero->number()) : kNoHero;
}
std::vector<unsigned char> RowsBytes(const Link &l, const std::vector<unsigned char> &away, const std::vector<unsigned char> *town_record) { // (nullptr: no town's save)
    std::vector<unsigned char> bytes;
    for (PlayerNo player : AllPlayers()) {
        const roster::Entry entry = roster::Of(player);
        bytes.push_back(static_cast<unsigned char>(entry.state));
        bytes.push_back(roster::GoneByte(player));
        bytes.push_back(HeroByte(entry));
        bytes.push_back(l.took[player.row()] ? 1 : 0);
    }
    for (PlayerNo player : AllPlayers()) {
        const PlayerUserData &user = SessionRow(player).user;
        bytes.insert(bytes.end(), user.hand.begin(), user.hand.end());
        for (int shift = 0; shift < 32; shift += 8) {
            bytes.push_back(static_cast<unsigned char>(user.acts_run >> shift));
        }
        for (const PlayerUserData::Flight &flight : user.flights) {
            bytes.insert(bytes.end(), {flight.active, flight.mode, flight.dest_kind, flight.dest_no, flight.dest_hero});
            bytes.insert(bytes.end(), flight.item.begin(), flight.item.end());
        }
        bytes.insert(bytes.end(), user.aside.begin(), user.aside.end());
        bytes.insert(bytes.end(), {user.class_owed.what, user.class_owed.class_level, user.class_owed.entry, user.class_owed.item});
    }
    bytes.append_range(OwnStaticsWorld());
    bytes.append_range(SessionSettingsBytes());
    bytes.append_range(away);
    bytes.append_range(lead::Bytes(GlobalsNow()));
    for (const std::vector<unsigned char> &sized : {sync::Had().Bytes(), l.words.kept.Bytes(), LookBehind(l), sync::ThingsBytes(), trade::Bytes(), BagsCarried(), sync::StoryBytes(), swap::ModValuesCarried(), between::Bytes(), loan::AsPlayed(), before::Bytes(),
                                                    town_record == nullptr ? PlayersValuesCarried() : std::vector<unsigned char>{}, town_record != nullptr ? *town_record : std::vector<unsigned char>{}}) {
        for (int shift = 0; shift < 32; shift += 8) {
            bytes.push_back(static_cast<unsigned char>(sized.size() >> shift));
        }
        bytes.insert(bytes.end(), sized.begin(), sized.end());
    }
    return bytes;
}

// Where its parts of no fixed length begin, and those parts, in its order; nothing: the bytes are cut short, or are longer.
constexpr std::size_t kSizedParts = 13;
std::size_t SizedAt() {
    return static_cast<std::size_t>(kMaxPlayers) * (kRowBytes + kHandBytes) + OwnStaticsWorldBytes() + static_cast<std::size_t>(kSessionSettings) + sync::kAwayBytes +
           lead::kBytes;
}
std::optional<std::array<std::span<const unsigned char>, kSizedParts>> SizedParts(const std::vector<unsigned char> &bytes) {
    std::array<std::span<const unsigned char>, kSizedParts> parts;
    std::size_t                                             at = SizedAt();
    if (bytes.size() < at) {
        return std::nullopt;
    }
    for (std::span<const unsigned char> &one : parts) {
        std::size_t size = 0;
        for (std::size_t i = 0; bytes.size() - at >= 4 && i < 4; ++i) {
            size |= static_cast<std::size_t>(bytes[at + i]) << (8 * i);
        }
        if (bytes.size() - at < 4 || bytes.size() - at - 4 < size) {
            return std::nullopt;
        }
        one = std::span(bytes).subspan(at + 4, size);
        at += 4 + size;
    }
    return at == bytes.size() ? std::optional(parts) : std::nullopt;
}

// An arriver's Roster as its anchor's rows say (in player order: each in or gone taken in as its hero, a gone one then out as
// it left), each one the link took joined to the place as the leader's are. Its answer: the globals
// the place's start decides by (players TakeGlobals). Nothing: the part is not this build's.
std::optional<lead::Globals> TakeRows(Link &l, const std::vector<unsigned char> &bytes) {
    constexpr std::size_t kHandsAt = static_cast<std::size_t>(kMaxPlayers) * kRowBytes;
    constexpr std::size_t kStaticsAt = kHandsAt + static_cast<std::size_t>(kMaxPlayers) * kHandBytes;
    const std::size_t     settings_at = kStaticsAt + OwnStaticsWorldBytes();
    const std::size_t     away_at = settings_at + static_cast<std::size_t>(kSessionSettings);
    const std::size_t     globals_at = away_at + sync::kAwayBytes;
    const auto            sized = SizedParts(bytes);
    if (!sized) {
        return std::nullopt;
    }
    const auto &[had, kept, behind, things, trades, bags, story, mod_values, items, played, story_before, values, town_record] = *sized; // (town_record: read before, TownRecordTaken)
    if (!CarriedBagsFit(bags.data(), bags.size()) || !swap::ModValuesFit(mod_values.data(), mod_values.size()) || !loan::AsPlayedFits(played) || !before::Fits(story_before) ||
        (l.arrival->head()->town ? !values.empty() : !PlayersValuesFit(values.data(), values.size()))) {
        return std::nullopt;
    }
    for (PlayerNo player : AllPlayers()) {
        if (!HandFits(&bytes[kHandsAt + static_cast<std::size_t>(player.row()) * kHandBytes])) {
            return std::nullopt;
        }
    }
    for (PlayerNo player : AllPlayers()) {
        const unsigned char *row = &bytes[static_cast<std::size_t>(player.row()) * 4];
        if (row[0] > static_cast<unsigned char>(roster::Member::kGone) || !roster::LeaveOf(player, row[1]) || row[3] > 1 ||
            (!Character::FromNumber(row[2]) && (row[0] != static_cast<unsigned char>(roster::Member::kOut) || row[2] != kNoHero))) {
            return std::nullopt;
        }
    }
    const std::optional<lead::Globals> globals = lead::Read(std::span(bytes).subspan(globals_at, lead::kBytes));
    if (!globals || !WordsHad{}.Take(had.data(), had.size()) || !session::KeptWords{}.Take(kept.data(), kept.size(), l.start.session) ||
        !sync::ShadowBehindFits(behind.data(), behind.size())) {
        return std::nullopt;
    }
    // Every part is read whole before the first is in force: one that is none of this build's leaves this copy's settings, trades and things its own.
    const auto parts = [&](bool put) {
        return TakeSessionSettings(bytes.data() + settings_at, static_cast<std::size_t>(kSessionSettings), put) && trade::Take(trades.data(), trades.size(), put) &&
               sync::TakeThings(things, put) && sync::TakeStory(story, put) && between::Take(items.data(), items.size(), put);
    };
    if (!parts(false)) {
        return std::nullopt;
    }
    if (!parts(true)) {
        coop::LogLine("FAULT: link: arriving: a part of the anchor that was checked does not go in\n");
        return std::nullopt;
    }
    WordsHad carried;
    (void)carried.Take(had.data(), had.size()); // (read whole above)
    std::vector<PlayerNo> order;
    for (PlayerNo player : AllPlayers()) {
        order.push_back(player);
    }
    std::ranges::stable_partition(order, [&](PlayerNo player) { // (who quit first: another may play that hero by now, and who quit holds it no more)
        return bytes[static_cast<std::size_t>(player.row()) * 4] == static_cast<unsigned char>(roster::Member::kGone) &&
               bytes[static_cast<std::size_t>(player.row()) * 4 + 1] == 1;
    });
    for (PlayerNo player : order) {
        const unsigned char *row = &bytes[static_cast<std::size_t>(player.row()) * 4];
        const auto           state = static_cast<roster::Member>(row[0]);
        if (state == roster::Member::kOut) {
            roster::ComesAs(player, Character::FromNumber(row[2]));
            continue;
        }
        TakeIntoRoster(l, player, Character::FromNumber(row[2]));
        l.took[player.row()] = row[3] != 0;
        if (state == roster::Member::kGone) {
            roster::Apply(*roster::LeaveOf(player, row[1])); // (as on the copy whose rows these are; read above)
        }
    }
    for (PlayerNo player : AllPlayers()) { // (after the Roster took each in: a join starts its record)
        const unsigned char *hand = &bytes[kHandsAt + static_cast<std::size_t>(player.row()) * kHandBytes];
        PlayerUserData      &user = SessionRow(player).user;
        std::copy(hand, hand + PlayerUserData::kPlaceBytes, user.hand.begin());
        user.acts_run = 0;
        for (int i = 0; i < 4; ++i) {
            user.acts_run |= static_cast<std::uint32_t>(hand[PlayerUserData::kPlaceBytes + static_cast<std::size_t>(i)]) << (8 * i);
        }
        const unsigned char *flight = hand + PlayerUserData::kPlaceBytes + 4;
        for (PlayerUserData::Flight &into : user.flights) {
            into.active = flight[0];
            into.mode = flight[1];
            into.dest_kind = flight[2];
            into.dest_no = flight[3];
            into.dest_hero = flight[4];
            std::copy(flight + 5, flight + kFlightBytes, into.item.begin());
            flight += kFlightBytes;
        }
        std::copy(flight, flight + PlayerUserData::kPlaceBytes, user.aside.begin());
        const unsigned char *const owed = flight + PlayerUserData::kPlaceBytes;
        user.class_owed = PlayerUserData::ClassOwed{owed[0], owed[1], owed[2], owed[3]};
    }
    TakeOwnStaticsWorld(bytes.data() + kStaticsAt);
    (void)sync::Had().Take(had.data(), had.size()); // (read whole above, both)
    (void)l.words.kept.Take(kept.data(), kept.size(), l.start.session);
    sync::TakeAway(bytes.data() + away_at);
    (void)trade::Take(trades.data(), trades.size()); // (again: a player taken in starts with none)
    (void)between::Take(items.data(), items.size()); // (the same)
    l.words.behind.assign(behind.begin(), behind.end());
    TakeCarriedBags(bags.data(), bags.size()); // (after the Roster took each in: its joins gave bags from this copy's own store)
    swap::TakeModValues(mod_values.data(), mod_values.size());
    (void)before::Take(story_before); // (its fit read above)
    loan::TakeAsPlayed(played); // (over the document's, whose heroes and board are as a save has them; the bags are played ones already)
    return globals;
}

// At the anchor's area start: every player's own values as its giver had them at this moment (a town's save carries none). false: not this copy's.
bool TakeSwapValues(const std::vector<unsigned char> &bytes) {
    const auto sized = SizedParts(bytes);
    if (sized) {
        (void)before::Take((*sized)[kSizedParts - 3]); // (this copy's own load of the floor said it came there now)
    }
    return !sized || (*sized)[kSizedParts - 2].empty() || TakePlayersValues((*sized)[kSizedParts - 2].data(), (*sized)[kSizedParts - 2].size());
}
