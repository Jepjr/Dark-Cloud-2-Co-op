// link_frame.ipp: the link row's frame (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
namespace {
// How many of the item each player in has, in their order.
std::string AllHold(int item_no) {
    std::string each;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const std::optional<coop::PlayerBag> bag = coop::BagOf(player, item_no);
        each += bag ? (each.empty() ? "" : "/") + std::to_string(bag->count) : "";
    }
    return each.empty() ? "-" : each;
}

// Of DC2_ROW_PARTED's <both> the lowest player in finds three at frame 60, on every copy alike: a join row (DC2_LINK_JOIN) seats nobody,
// so the players' setups (DC2_ROW_FIND) do nothing in one.
void PartedStock(long long frame) {
    constexpr long long                 kStockAt = 60; // (every copy plays it: an arriver starts from the first frame's world)
    LinkRow                            &row = g_link_row;
    const std::optional<coop::PlayerNo> finder = coop::roster::LowestIn();
    if (row.parted_both == 0 || frame != kStockAt || !finder) {
        return;
    }
    coop::WithBagInGame(*finder, [](void *item) { GetUserDataMan()->GetItem(*static_cast<int *>(item), 3); }, &row.parted_both);
    Say("row: parted stock player=" + std::to_string(finder->number()) + " frame=" + std::to_string(frame));
}

// The other group's own use of DC2_ROW_PARTED's <both>, at its frame <use>: the parted copy plays that frame in no group but its own,
// and takes this one's world as it stands after it.
void PartedUses(coop::PlayerNo parted, long long frame) {
    LinkRow                            &row = g_link_row;
    const std::optional<coop::PlayerNo> own = coop::testhooks::FirstHere();
    if (row.parted_both == 0 || row.parted_used || frame != row.parted_use || !own || own == parted) {
        return;
    }
    row.parted_used = true;
    coop::WithBagInGame(*own, [](void *item) { GetUserDataMan()->DeleteItem(*static_cast<int *>(item), 1); }, &row.parted_both);
    Say("row: parted uses copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame));
}

// A chest opened in a group apart (DC2_ROW_PARTED; s9-world-words): its copy opens it at its first frame cut off, after that
// frame's compare began, so it is a change of the group's own as a step's would be.
void PartedFrame(const coop::link::Now &now) {
    LinkRow                            &row = g_link_row;
    const std::optional<coop::PlayerNo> player = coop::testhooks::LinkSeats().FirstOf(row.parted_copy);
    if (!player) {
        return;
    }
    const std::string frame = std::to_string(now.next - 1);
    if (row.words_wait_copy == coop::testhooks::ThisCopy()) {
        coop::link::WordsWaitForTest(true);
    }
    if (row.parted_copy == coop::testhooks::ThisCopy()) {
        row.parted_cut = now.cut_off && row.parted_cut < 0 ? now.next - 1 : row.parted_cut;
        if (now.cut_off && !row.parted_done && now.next - 1 - row.parted_cut >= row.parted_after) {
            row.parted_done = true;
            coop::sync::SetMapBit(row.parted_map, row.parted_bit);
            coop::WithBagInGame(*player, [](void *item) { GetUserDataMan()->GetItem(*static_cast<int *>(item), 1); }, &row.parted_item);
            coop::WithBagInGame(*player, [](void *item) { GetUserDataMan()->DeleteItem(*static_cast<int *>(item), 1); }, &row.parted_spent);
            coop::WithBagInGame(*player, [](void *item) { GetUserDataMan()->DeleteItem(*static_cast<int *>(item), 1); }, &row.parted_both);
            Say("row: parted opens copy=" + std::to_string(row.parted_copy) + " frame=" + frame);
        }
    }
    PartedStock(now.next - 1);
    PartedUses(*player, now.next - 1);
    const std::optional<coop::PlayerBag> bag = coop::BagOf(*player, row.parted_item);
    const std::string said = std::string("on=") + (coop::sync::MapBit(row.parted_map, row.parted_bit) ? "1" : "0") + " has=" +
                             std::to_string(bag ? bag->count : -1) + " all=" + AllHold(row.parted_item) + " spent=" + AllHold(row.parted_spent) +
                             (row.parted_both != 0 ? " both=" + AllHold(row.parted_both) : "");
    if (said != row.parted_said) {
        row.parted_said = said;
        Say("row: parted chest frame=" + frame + " " + said);
    }
}

// What each side does while a cable is out (DC2_ROW_KEPT; s9-drop-kept): the cut copy at its first frame cut off, the copy it was cut from
// at the first frame it holds that copy's player at rest. Each opens a chest of its own and the same third one, an item out of each to its
// player's bag, finds a key item of its own and one that is counted, and spends money.
void KeptFrame(const coop::link::Now &now) {
    LinkRow                            &row = g_link_row;
    const std::optional<coop::PlayerNo> cut = coop::testhooks::LinkSeats().FirstOf(row.kept_copy), own = coop::testhooks::FirstHere();
    constexpr int                       kSpends[] = {10, 20};
    if (!cut || !own) {
        return;
    }
    const int side = own == cut ? 0 : 1;
    if (now.next == row.kept_from) { // (together, on every copy alike: money for both to spend)
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (const auto bag = coop::LiveBagOf(player); bag && coop::roster::In(player)) {
                *bag->gilda = 500;
            }
        }
    }
    if (!row.kept_done && now.next > row.kept_from && (side == 0 ? now.cut_off : now.counts.silence_holds > 0)) {
        row.kept_done = true;
        coop::sync::SetMapBit(row.kept_map, row.kept_bits[side]);
        coop::sync::SetMapBit(row.kept_map, row.kept_bits[2]);
        const auto give = [&](int item_no, int count) {
            std::pair<int, int> one{item_no, count};
            coop::WithBagInGame(*own, [](void *what) {
                const auto &[item, many] = *static_cast<std::pair<int, int> *>(what);
                GetUserDataMan()->GetItem(item, many);
            }, &one);
        };
        give(row.kept_item, 2);
        give(row.kept_keys[side], 1);
        give(row.kept_counted, 1);
        if (const auto bag = coop::LiveBagOf(*own)) {
            *bag->gilda -= kSpends[side];
        }
        Say("row: kept acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(now.next - 1));
    }
    std::string said = "chests=";
    for (const int bit : row.kept_bits) {
        said += coop::sync::MapBit(row.kept_map, bit) ? '1' : '0';
    }
    said += " items=" + AllHold(row.kept_item) + " keys=" + AllHold(row.kept_keys[0]) + "," + AllHold(row.kept_keys[1]) + " counted=" +
            AllHold(row.kept_counted) + " gilda=";
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto bag = coop::LiveBagOf(player);
        said += bag && coop::roster::In(player) ? std::to_string(*bag->gilda) + "/" : "";
    }
    if (said != row.kept_said) {
        row.kept_said = said;
        Say("row: kept frame=" + std::to_string(now.next - 1) + " " + said);
    }
}

// A player's world map closed on a map of the town's (DC2_ROW_WORLD_MAP): once each time the group's frame comes, which a replay does again.
void WorldMapFrame(const coop::link::Now &now) {
    const bool came = std::exchange(g_link_row.world_map_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    if (const char *taken = std::getenv("DC2_ROW_TAKEN"); came && taken != nullptr && std::atoll(taken) == static_cast<long long>(now.next)) {
        coop::link::TakenForTest(); // (in play the link took each of them in: else no body of theirs joins a town whose mode starts anew)
    }
    const char        *maps = std::getenv("DC2_ROW_WORLD_MAP");
    std::istringstream setups(maps != nullptr ? maps : "");
    for (std::string setup; came && setups >> setup;) {
        long long frame = 0;
        char      name[32]{}; // (a map's number, or its name as the scripts have it: f01, i03h03)
        int       number = 0, floor = 0, alone = 0; // (alone: on that copy only, as a player's way is while it is cut off: the others hear nothing of it)
        if (std::sscanf(setup.c_str(), "%lld:%d:%31[^:]:%d:%d", &frame, &number, name, &floor, &alone) < 3 || static_cast<long long>(now.next) != frame ||
            (alone != 0 && alone != coop::testhooks::ThisCopy())) {
            continue;
        }
        if (alone != 0 && !g_link_row.world_map_taken.insert(setup).second) {
            continue; // (that copy's own way, gone already: a replay of the giver's frames holds no second one)
        }
        char      *end = nullptr;
        const long given = std::strtol(name, &end, 10);
        const bool named = *end != '\0';
        const int  map = named ? SearchMapNo(name) : static_cast<int>(given);
        if (map < 0) {
            Say("row: link world map nowhere: no map is named " + std::string(name));
            continue;
        }
        if (const auto player = coop::PlayerNo::FromNumber(number); player && coop::BodyOf(*player) != nullptr) {
            if (floor > 0) {
                coop::link::TakenForTest(); // (the dungeon's first event runs on the tick its mode starts: they stand there by then, as in play)
            }
            coop::LeaveByMenu(*player, floor > 0 ? LOOP_DUNGEON : LOOP_EDIT, map, floor);
            Say("row: link world map player=" + std::to_string(number) + " map=" + std::to_string(map) + " frame=" + std::to_string(frame) + (named ? " name=" + std::string(name) : std::string()));
        }
    }
}

// The album with everyone together (DC2_ROW_ALBUM=<player>:<frame>:<place>; s9-photos-together): emptied at frame 60, given pictures 0 to 2 at
// 100; from that frame the player's own menu, open on its copy, throws the picture in the place away. A frame is taken once.
void AlbumFrame(const coop::link::Now &now) {
    const char *album = std::getenv("DC2_ROW_ALBUM");
    const bool  came = std::exchange(g_link_row.album_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    int         player = 0, place = 0;
    long long   out = 0;
    if (album == nullptr || !came || std::sscanf(album, "%d:%lld:%d", &player, &out, &place) != 3) {
        return;
    }
    const long long frame = now.next - 1;
    if (frame == 60) {
        coop::sync::RowPicturesGone(-1, 257);
    } else if (frame == 100) {
        coop::sync::RowPictures(0, 3);
    } else if (const auto of = coop::PlayerNo::FromNumber(player); frame == out && of && coop::testhooks::PlaysHere(*of)) {
        coop::PictureOutForTest(player, place);
        Say("row: album out asked player=" + std::to_string(player) + " frame=" + std::to_string(frame));
    }
    if (const std::string said = coop::sync::RowPicturesSaid(); said != g_link_row.things_said) {
        g_link_row.things_said = said;
        Say("row: album frame=" + std::to_string(frame) + said);
    }
}

// The host's Shared aquarium setting switched while fish come in (DC2_ROW_AQUARIUM_OWN; s10-aquarium-setting), by the frame alone on every
// copy: the shared aquarium emptied at 60, fish 0 in at 100; Off asked by player 1 at 150; at 250 each player puts fish 20+<p> in the game's
// record in its own pass (its own aquarium while Off); On at 350; fish 30 into the shared one at 450; Off at 550; On at 650.
void AquariumOwnFrame(long long frame) {
    if (std::getenv("DC2_ROW_AQUARIUM_OWN") == nullptr) {
        return;
    }
    const auto ask = [](int value) {
        if (const auto leader = coop::PlayerNo::FromNumber(1); leader && coop::testhooks::PlaysHere(*leader)) {
            coop::ChangeSessionSetting(*leader, coop::SessionSetting::kAquariumShared, value);
        }
    };
    if (frame == 60) {
        coop::sync::RowFishGone(-1);
    } else if (frame == 100) {
        coop::sync::RowFish(0, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE);
    } else if (frame == 150 || frame == 550) {
        ask(0);
    } else if (frame == 350 || frame == 650) {
        ask(1);
    } else if (frame == 450) {
        coop::sync::RowFish(30, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE);
    } else if (frame == 250) {
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (coop::roster::In(player) && coop::BeginOwnPass(player)) {
                coop::sync::RowFish(20 + player.number(), AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE, true);
                coop::EndOwnPass();
            }
        }
    }
    char line[200];
    int  at = std::snprintf(line, sizeof line, " own=%d shared=%llx", coop::AquariumOwnInGame() ? 1 : 0,
                            static_cast<unsigned long long>(coop::SharedAquarium() != nullptr ? coop::sync::RowFishNumbers(*coop::SharedAquarium()) : 0));
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CFishAquarium own;
        if (coop::roster::In(player) && coop::CopyOwnAquarium(player, own) && at > 0 && at < static_cast<int>(sizeof line)) {
            at += std::snprintf(line + at, sizeof line - static_cast<std::size_t>(at), " p%d=%llx", player.number(),
                                static_cast<unsigned long long>(coop::sync::RowFishNumbers(own)));
        }
    }
    if (line != g_link_row.aquarium_own_said) {
        g_link_row.aquarium_own_said = line;
        Say("row: aquariums frame=" + std::to_string(frame) + line);
    }
}

// The state for who comes, held back until a player's own event has had that many stretches of reads, each over (DC2_ROW_OFFER_AT_READ;
// s10-read-wait). This runs after the frame's look at the offers, so the first one free is the next frame's: where the script asks for files as one stretch ends, the frame right after that ask.
void OfferAtReadFrame(const coop::link::Now &now) {
    LinkRow &row = g_link_row;
    if (std::getenv("DC2_ROW_OFFER_AT_READ") == nullptr) {
        return;
    }
    const bool reads = coop::EventReadsUnderWay();
    if (reads != row.event_reads) {
        row.event_reads = reads;
        if (!reads && row.offer_at_read > 0) {
            --row.offer_at_read; // (at 0 for good: from there on the link's own rule decides)
        }
        Say("row: event reads frame=" + std::to_string(now.next - 1) + " under way=" + (reads ? "1" : "0"));
    }
    coop::link::OfferWaitsForTest(row.offer_at_read > 0);
}

// The aquarium as its players' own menus change it together (DC2_ROW_AQUARIUM; s9-aquarium-acts), said by every copy as it changes.
void AquariumFrame(const coop::link::Now &now) {
    const bool came = std::exchange(g_link_row.aquarium_next, static_cast<long long>(now.next)) != static_cast<long long>(now.next);
    if (came) {
        AquariumOwnFrame(static_cast<long long>(now.next) - 1);
    }
    if (std::getenv("DC2_ROW_AQUARIUM") == nullptr || !came) {
        return;
    }
    if (const std::string said = coop::sync::RowFishSaid(); said != g_link_row.things_said) {
        g_link_row.things_said = said;
        Say("row: aquarium frame=" + std::to_string(now.next - 1) + said);
    }
}

// Buildings put down by two groups apart (DC2_ROW_BUILD; s9-items-by-id), at one frame of each group's own.
void BuildFrame(const coop::link::Now &now) {
    LinkRow                            &row = g_link_row;
    const std::optional<coop::PlayerNo> parted = coop::testhooks::LinkSeats().FirstOf(row.build_copy);
    if (!parted) {
        return;
    }
    const long long frame = now.next - 1;
    constexpr long long kPartsFrom = 160; // (copy c cut off by then: the row's own DC2_ROW_CABLE)
    constexpr long long kBuilds = 175;
    constexpr long long kActsEnd = kBuilds + 3; // each group's last act: one of kRowDone made, so its word is in after all its others
    constexpr long long kPartsFar = 1100;       // ... and no parting goes on past this frame: the row fails by name
    constexpr int       kGroups = 2;            // copy c's and the one it was cut from
    // The parting ends once the words of both groups are in: asked of the record, which every copy of a group has alike on a frame
    // (one that takes these frames again as it comes back too), never of a clock or a set frame; copy c comes back no sooner.
    const int  done = coop::sync::RowHeld(coop::sync::kRowDone);
    const bool parting = frame >= kPartsFrom && frame < kPartsFar && done < kGroups;
    const bool window = !now.cut_off && parting;
    const bool apart = now.cut_off || window || row.build_window; // (the frame the last words went in on is said as apart still)
    row.build_window = window;
    coop::link::HeldPartsForTest(window ? parted : std::nullopt);
    coop::link::ReturnWaitsForTest(now.cut_off && parting);
    if (frame > kActsEnd && !parting && !row.build_over) {
        row.build_over = true;
        Say(std::string("row: parting ") + (done >= kGroups ? "over" : "never over") + " frame=" + std::to_string(frame) + " in=" + std::to_string(done));
    }
    if (frame == kActsEnd) {
        coop::sync::RowHold(coop::sync::kRowDone, done + 1);
    }
    if (frame == 60) {
        coop::sync::RowHold(coop::sync::kRowDone, 0);
        row.build_part = row.build_part != 0 ? row.build_part : coop::sync::RowHouse();
        coop::sync::RowHold(row.build_part, row.build_held);
    }
    if (row.build_moves) {
        using coop::sync::RowAct;
        constexpr std::pair<long long, RowAct> kActs[] = {{100, RowAct::kTogether}, {110, RowAct::kRaises}, {kBuilds, RowAct::kMoves}, {kBuilds + 1, RowAct::kBuilds}, {kBuilds + 2, RowAct::kMakes}};
        if (frame == 60) {
            coop::sync::RowHold(coop::sync::kRowDestroyed, 3);
            row.build_old = coop::sync::RowOld(row.build_part);
            coop::sync::RowHold(row.build_old, 2);
        }
        for (const auto &[at, act] : kActs) { // (by the frame alone, as below)
            if (frame == at) {
                Say("row: moved act=" + std::to_string(static_cast<int>(act)) + " frame=" + std::to_string(frame) + coop::sync::RowMove(act, row.build_part, now.cut_off));
            }
        }
        if (const std::string said = coop::sync::RowTown(row.build_part, row.build_old); !said.empty() && said != row.things_said) {
            row.things_said = said;
            Say("row: town frame=" + std::to_string(frame) + " apart=" + (apart ? "1" : "0") + said);
        }
        return;
    }
    if (row.build_plain) { // (test_items_plain_town: by the frame alone, as below)
        constexpr int kSubjects[] = {101, 102}; // the cut copy's, then the other group's
        constexpr int kMedals[] = {5, 7};
        if (frame == kBuilds) {
            coop::sync::RowPlain(kSubjects[now.cut_off ? 0 : 1], kMedals[now.cut_off ? 0 : 1]);
            Say("row: plain acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame) + " cut=" + (now.cut_off ? "1" : "0"));
        }
        if (const std::string said = coop::sync::RowPlainSaid(kSubjects); said != row.things_said) {
            row.things_said = said;
            Say("row: plain frame=" + std::to_string(frame) + " apart=" + (apart ? "1" : "0") + said);
        }
        return;
    }
    if (row.build_photos) { // (test_photos_apart_town: by the frame and the record alone, as below)
        constexpr int kEvery = 257; // (from -1: a picture of no row's too)
        if (frame == 60) {
            coop::sync::RowPicturesGone(-1, kEvery);
        }
        if (frame == 100) {
            coop::sync::RowPictures(0, 20);
        }
        if (frame == kBuilds) {
            now.cut_off ? coop::sync::RowPictures(20, 10) : coop::sync::RowPictures(30, 6);
            if (!now.cut_off) {
                coop::sync::RowPicturesGone(0, 1);
            }
            Say("row: photos acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame) + " cut=" + (now.cut_off ? "1" : "0"));
        }
        if (frame > kBuilds && coop::sync::RowPicturesWait(5)) {
            Say("row: photos room frame=" + std::to_string(frame) + " kept=" + std::to_string(coop::sync::RowPicturesKept()));
            coop::sync::RowPicturesGone(1, 5);
        }
        if (const std::string said = coop::sync::RowPicturesSaid(); said != row.things_said) {
            row.things_said = said;
            Say("row: photos frame=" + std::to_string(frame) + " apart=" + (apart ? "1" : "0") + said);
        }
        return;
    }
    if (row.build_fish) { // (test_aquarium_apart_town: by the frame and the record alone, as above)
        if (frame == 60) {
            coop::sync::RowFishGone(-1);
        }
        if (frame == 100) {
            coop::sync::RowFish(0, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE);
        }
        if (frame == kBuilds && now.cut_off) {
            for (int number = 1; number <= 5; ++number) {
                coop::sync::RowFish(number, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE);
            }
            for (int number = 6; number <= 9; ++number) {
                coop::sync::RowFish(number, AQUARIUM_TANK_SECOND, BREEDFISH_SEX_FEMALE);
            }
            coop::sync::RowFish(10, AQUARIUM_TANK_BREED, BREEDFISH_SEX_MALE);
            coop::sync::RowFish(11, AQUARIUM_TANK_BREED, BREEDFISH_SEX_FEMALE);
        } else if (frame == kBuilds) {
            coop::sync::RowFishGone(0);
            coop::sync::RowFish(12, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_FEMALE);
        }
        if (frame == kBuilds) {
            Say("row: fish acts copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame) + " cut=" + (now.cut_off ? "1" : "0"));
        }
        if (const std::string said = coop::sync::RowFishSaid(); said != row.things_said) {
            row.things_said = said;
            Say("row: fish frame=" + std::to_string(frame) + " apart=" + (apart ? "1" : "0") + said);
        }
        return;
    }
    if (frame == kBuilds) { // (the group the player was cut from, by its frame alone: a copy that takes its frames again does the same)
        const coop::sync::RowPutting own = coop::sync::RowBuild(row.build_part, now.cut_off ? coop::sync::RowSpot::kLast : coop::sync::RowSpot::kFirst);
        const coop::sync::RowPutting same = coop::sync::RowBuild(row.build_part, coop::sync::RowSpot::kSame);
        Say("row: built copy=" + std::to_string(coop::testhooks::ThisCopy()) + " frame=" + std::to_string(frame) + " put=" +
            std::to_string((own.put ? 1 : 0) + (same.put ? 1 : 0)) + " upper=" + std::to_string(same.upper));
        row.build_upper = same.upper;
    }
    if (const std::string said = coop::sync::RowThings(row.build_part) + " upper=" + std::to_string(coop::sync::RowHeld(row.build_upper)); said != row.things_said) {
        row.things_said = said;
        Say("row: things frame=" + std::to_string(frame) + " apart=" + (apart ? "1" : "0") + said);
    }
}

// A town's culture points (DC2_ROW_CULTURE; test_culture_kept.py), by the frame alone as above.
void CultureFrame(const coop::link::Now &now) {
    LinkRow &row = g_link_row;
    if (row.culture_wanted <= 0) {
        return;
    }
    const long long frame = now.next - 1;
    if (frame == row.culture_frame) {
        Say("row: culture up " + coop::sync::RowCultureUp(row.culture_wanted) + " frame=" + std::to_string(frame));
    }
    if (const std::string said = coop::sync::RowCulture(); said != row.culture_said) {
        row.culture_said = said;
        Say("row: culture " + (said.empty() ? std::string("in no town") : said) + " frame=" + std::to_string(frame));
    }
}
} // namespace

#include "coop/testhooks/link_kept.ipp"
#include "coop/testhooks/link_ship.ipp"

// DC2_LINK_LATE_SEAT: copy 1's friend seated in its game under way, as the lobby's room does (lobby_talk.cpp).
void LateSeat(long long row_tick, const coop::link::Now &now) {
    if (!g_link_row.late_seat || g_link_row.seated || coop::testhooks::ThisCopy() != 1 || row_tick < 100) {
        return;
    }
    const std::optional<coop::PlayerNo> friend_no = coop::testhooks::LinkSeats().FirstOf(g_link_row.join_copy);
    const char                         *none = "";
    const int                           town = coop::JoinTown(&none);
    const std::optional<int>            port = friend_no && town >= 0 ? PeerPort(g_link_row.join_copy) : std::nullopt;
    std::string                         why = town < 0 ? std::string("no town now: ") + none : "its copy said no port";
    int                                 hero = -1;
    if (const char *heroes = std::getenv("DC2_ROW_HEROES"); heroes != nullptr && friend_no) {
        std::istringstream picks(heroes);
        for (int player = 0; player <= friend_no->row() && picks >> hero; ++player) {
        }
    }
    if (port && coop::link::TakeArriver(*friend_no, coop::transport::Address{0x7F000001u, static_cast<std::uint16_t>(*port)}, coop::Character::FromNumber(hero), "", town, &why)) {
        g_link_row.seated = true;
        Say("row: link late seat player=" + std::to_string(friend_no->number()) + " hero=" + std::to_string(hero) + " town=" + std::to_string(town) +
            " frame=" + std::to_string(now.next - 1));
    } else if (g_link_row.seat_waits != why) {
        g_link_row.seat_waits = why;
        Say("row: link late seat waits why=" + why);
    }
}

#include "coop/testhooks/link_invent.ipp"

// DC2_ROW_WINDOW_CLOSE: the player's close, from a thread of its own, as the game's stands in a wait. LOCAL, lifetime: process.
static std::atomic<long long> g_row_frame_ms{-1};
static void CloseWhenStood(int copy, long long ms) {
    while (g_row_frame_ms.load() < 0 || coop::transport::Endpoint::NowMs() - g_row_frame_ms.load() < ms) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    Say("row: link window asked copy=" + std::to_string(copy) + " stood_ms=" + std::to_string(ms));
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
}

void coop::testhooks::LinkRowFrame(long long row_tick) {
    Configure();
    if (!coop::testhooks::LinkRow()) {
        return;
    }
    if (row_tick >= 0 && g_link_row.window_copy == coop::testhooks::ThisCopy()) {
        if (g_row_frame_ms.exchange(coop::transport::Endpoint::NowMs()) < 0) {
            std::thread(CloseWhenStood, g_link_row.window_copy, g_link_row.window_ms).detach();
        }
    }
    if (row_tick >= 0 && g_link_row.word_copy == coop::testhooks::ThisCopy()) {
        coop::link::WordFramesForTest(g_link_row.word_frames);
    }
    RandRowFrame(row_tick);
    LogRowFrame(row_tick);
    if (!g_link_row.opened && row_tick >= -1) {
        g_link_row.opened = true;
        Meet();
        if (g_link_row.late_copy == coop::testhooks::ThisCopy() && g_link_row.late_ms > 0) {
            Say("row: link open late copy=" + std::to_string(g_link_row.late_copy) + " ms=" + std::to_string(g_link_row.late_ms));
            std::this_thread::sleep_for(std::chrono::milliseconds(g_link_row.late_ms));
        }
        Open();
        return;
    }
    const coop::link::Now now = coop::link::Status();
    NoticeLines(row_tick);
    // (an arriver's catch-up runs at no clock's pace, view PaceBehind: the real-time clock once it is with its group)
    if (!g_link_row.started && row_tick >= 0 && !now.behind) {
        g_link_row.started = true;
        if (g_link_row.paced) {
            ClockSetUnbounded(false);
            Say("row: link paced tick=" + std::to_string(row_tick));
        }
    }
    if (!now.linked) {
        return;
    }
    coop::testhooks::ListLinesUnseated(row_tick); // (before the loads' lines: a load of the frame the list closes in stands after its close)
    LoadLines(row_tick, now);
    LateSeat(row_tick, now);
    if (g_link_row.way_taken && row_tick >= 0 && !now.arriving && !now.behind && coop::AtFloorList()) {
        g_link_row.way_taken = false;
        coop::link::WayTakenForTest();
        Say("row: link way taken copy=" + std::to_string(coop::testhooks::ThisCopy()) + " tick=" + std::to_string(row_tick));
    }
    // (a join row's copies count their ticks from different areas' starts: each turns it on as it has taken the group's frame 1,
    // the arriver in its replay, so it is one frame of the world's on every copy)
    // (a copy that comes back takes the anchor again, its count as the anchor's: on again at its frame 1, as the arriver's)
    if (now.arriving && now.rejoins != g_link_row.clock_rejoins) {
        g_link_row.clock_rejoins = now.rejoins;
        g_link_row.clock_on = false;
    }
    if (const bool due = g_link_row.join_copy > 1 || now.rejoins > 0 ? now.next - 1 >= 1 : row_tick >= 1; !g_link_row.clock_on && due) {
        // The game counts play time from a save's load on (the title's load: PlayTimeCount(1)); a saved moment resumes with the
        // count as its recording left it, off. Each copy turns it on at the row's first tick, after the moment's own check.
        g_link_row.clock_on = true;
        PlayTimeCount(1);
    }
    coop::testhooks::LinkLines(row_tick, Say);
    FadeLines(row_tick);
    PartedFrame(now);
    OfferAtReadFrame(now);
    KeptFrame(now);
    coop::testhooks::ModRowFrame(Say);
    CutRowFrame(now, row_tick);
    ShipFrame(now);
    WorldMapFrame(now);
    BuildFrame(now);
    CultureFrame(now);
    AlbumFrame(now);
    InventFrame(now);
    AquariumFrame(now);
    // The frame just taken is the one the next step runs: a change now is in its sum and in none before it.
    if (!g_link_row.planted && g_link_row.desync_copy == coop::testhooks::ThisCopy() && now.next - 1 == g_link_row.desync_frame) {
        g_link_row.planted = true;
        coop::RandSetWorldState(coop::RandWorldState() ^ 1u);
        Say("row: link planted frame=" + std::to_string(g_link_row.desync_frame));
    }
    for (const bool out : {true, false}) { // the world's screen fade on its cue (DC2_ROW_SCREEN_FADE), at the frame just taken
        bool           &done = out ? g_link_row.screen_out_done : g_link_row.screen_in_done;
        const long long at = out ? g_link_row.screen_out : g_link_row.screen_in;
        CScene         *scene = GetMainScene();
        if (done || at < 0 || now.next - 1 != at || scene == nullptr) {
            continue;
        }
        done = true;
        if (out) {
            scene->fade.FadeOut(g_link_row.screen_frames, 0.0f, 0.0f, 0.0f);
        } else {
            scene->fade.FadeIn(g_link_row.screen_frames);
        }
        Say("row: screen fade frame=" + std::to_string(at) + " to=" + (out ? "out" : "in"));
    }
    if (row_tick % 100 == 0) {
        CountsLine(row_tick, now);
    }
    if (now.moves != g_link_row.moves_said) {
        g_link_row.moves_said = now.moves;
        Say("row: link moved tick=" + std::to_string(row_tick) + " moves=" + std::to_string(now.moves));
    }
    for (coop::PlayerNo player : coop::AllPlayers()) { // a player's out as the member table took it, and again should it be named left after
        const coop::session::Departure &gone = now.departed[player.row()];
        if (const int says = gone.left ? 2 : 1; gone.taken >= 0 && g_link_row.gone_said[player.row()] < says) {
            g_link_row.gone_said[player.row()] = says;
            std::string out = gone.why < coop::session::OutWhy::kCount ? coop::session::OutWhyName(gone.why) : "-";
            std::replace(out.begin(), out.end(), ' ', '_');
            Say("row: link gone player=" + std::to_string(player.number()) + " why=" + (gone.left ? "left" : "dropped") + " frame=" +
                std::to_string(gone.taken) + " tick=" + std::to_string(row_tick) + " out=" + out);
        }
    }
    if (CUserDataManager *user = GetUserDataMan(); user != nullptr && user->last_refresh_time != g_link_row.refreshed) {
        g_link_row.refreshed = user->last_refresh_time; // the save's clock at the world's last refresh (UserDataRefresh)
        Say("row: link refreshed frame=" + std::to_string(now.next - 1) + " at=" + std::to_string(static_cast<long long>(user->last_refresh_time)));
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (const std::uint32_t run = coop::SessionRow(player).user.acts_run; run != g_link_row.acts_said[player.row()]) {
            g_link_row.acts_said[player.row()] = run;
            Say("row: link acts frame=" + std::to_string(now.next - 1) + " player=" + std::to_string(player.number()) + " run=" + std::to_string(run));
        }
        if (const int won = coop::ActsWorldWon(player); won != g_link_row.world_won_said[player.row()]) {
            g_link_row.world_won_said[player.row()] = won;
            Say("row: link acts world frame=" + std::to_string(now.next - 1) + " player=" + std::to_string(player.number()) + " won=" + std::to_string(won));
        }
    }
    for (coop::PlayerNo player : coop::AllPlayers()) { // each player's body as it comes into the place, then every 10th frame of the group's
        CActionChara *body = coop::BodyOf(player);
        const bool    came = body != nullptr && !g_link_row.body_said[player.row()];
        g_link_row.body_said[player.row()] = body != nullptr;
        if (body != nullptr && (came || (now.next - 1) % 10 == 0)) {
            float                  pos[4]{}, turn[4]{};
            char                   line[192];
            const coop::PlayerHud &hud = coop::OwnRow(player).hud;
            const bool             shown = coop::IsView(player); // (its HUD as this copy drew it last)
            body->GetPosition(pos);
            body->GetRotation(turn);
            std::snprintf(line, sizeof line, "row: link body player=%d frame=%lld came=%d hero=%d at=%.1f,%.1f,%.1f hud=%d:%d/%d monster=%d faces=%.3f,%.3f", player.number(),
                          static_cast<long long>(now.next - 1), came ? 1 : 0, coop::BodyChrOf(player), pos[0], pos[1], pos[2],
                          shown ? hud.hero : -1, shown ? hud.hp : -1, shown ? hud.hp_max : -1, coop::testhooks::MonsterHeld(player), std::sin(turn[1]), std::cos(turn[1]));
            Say(line);
        }
    }
    if ((now.next - 1) % 10 == 0) {
        PoseLines(static_cast<long long>(now.next - 1));
    }
    FightLine(static_cast<long long>(now.next - 1));
    if (const int clock = GetPlayTimeCountFlag() != 0 ? 1 : 0; clock != g_link_row.clock) {
        g_link_row.clock = clock; // the world's play-time count, on or off (an own pause never stops it)
        Say("row: link clock frame=" + std::to_string(now.next - 1) + " on=" + std::to_string(clock));
    }
    if (const std::string options = OptionsWords(); options != g_link_row.options_said) {
        g_link_row.options_said = options; // the save's options between steps (a player's own, the session's Time Speed)
        Say("row: link options frame=" + std::to_string(now.next - 1) + " " + options);
    }
    if (const int hold = coop::WorldHeld() ? 1 : 0; hold != g_link_row.hold) {
        g_link_row.hold = hold; // the world's hold at the frame the step runs next (players.hpp HoldFrame), as this copy took it
        Say("row: link hold frame=" + std::to_string(now.next - 1) + " on=" + std::to_string(hold));
    }
    const int copy = coop::testhooks::ThisCopy();
    if (g_link_row.sleep_probe && !g_link_row.slept && row_tick >= 100) {
        g_link_row.slept = true; // (once: 100 sleeps of 1 ms, a tenth of a second)
        Say("row: link sleep copy=" + std::to_string(copy) + " " + coop::testhooks::SleepProbe(50));
    }
    // A silent member (s7-drop-hold), once, at its tick with its group: its game thread stalled (its reader thread reads on), or
    // its cable out (nothing in or out).
    const bool with = !now.arriving && !now.behind && !now.rejoining;
    if (const LinkRow::Cable &stall = g_link_row.stalls[g_link_row.stalls_done % 4];
        g_link_row.stalls_done < 4 && stall.copy == copy && stall.tick >= 0 && row_tick >= stall.tick && with) {
        ++g_link_row.stalls_done;
        const long long stall_ms = stall.ms >= 0 ? stall.ms : now.counts.silence_said_ms - stall.ms; // (below 0: that much past its silence time)
        Say("row: link stall copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(stall_ms) +
            " frame=" + std::to_string(now.next - 1));
        if (stall.ms < 0) {
            coop::link::FreezeForTest(stall_ms); // (its silence time is meant, and only a whole program that stops is silent)
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(stall_ms));
        Say("row: link stall over copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
    }
    if (g_link_row.crash.copy == copy && row_tick >= g_link_row.crash.tick && with && !g_link_row.crashed) {
        g_link_row.crashed = true;
        Say("row: link crash copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(g_link_row.crash.ms));
        CoopSeamCrash();
        std::this_thread::sleep_for(std::chrono::milliseconds(g_link_row.crash.ms));
        std::_Exit(0); // (as its crash window closed)
    }
    if (g_link_row.catchup_copy == copy) {
        SlowCatchup(row_tick, now.behind);
    }
    if (g_link_row.lag_copy == copy && !g_link_row.lagged && g_link_row.lag_tick >= 0 && row_tick >= g_link_row.lag_tick && with) {
        g_link_row.lagged = true; // (a slow link one way: its sends late from here, s7-input-delay)
        Say("row: link lag copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(g_link_row.lag_ms) +
            " frame=" + std::to_string(now.next - 1));
        coop::link::LagForTest(g_link_row.lag_ms);
    }
    if (g_link_row.rate_copy == copy && !g_link_row.rated && g_link_row.rate_tick >= 0 && row_tick >= g_link_row.rate_tick) {
        g_link_row.rated = true;
        Say("row: link rate copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " kbit=" + std::to_string(g_link_row.rate_kbit));
        coop::link::RateForTest(g_link_row.rate_kbit);
    }
    if (g_link_row.rated && g_link_row.rate_until > 0 && row_tick >= g_link_row.rate_until) {
        g_link_row.rate_until = 0;
        Say("row: link rate copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " kbit=0");
        coop::link::RateForTest(0);
    }
    if (g_link_row.cable_parts >= 0 && now.next < g_link_row.cable_parts && now.next + 20 >= g_link_row.cable_parts) { // (each frame: its lockstep may be new)
        coop::link::DeafForTest(g_link_row.cables[0].copy == copy ? g_link_row.cable_parts : g_link_row.cable_holds);
    }
    if (g_link_row.cables_done < 4) {
        LinkRow::Cable &cable = g_link_row.cables[g_link_row.cables_done];
        if (cable.copy == copy && cable.wait >= 0 && cable.tick == LinkRow::kWaiting && row_tick > 0 && coop::testhooks::RowWaitDue(cable.wait, row_tick)) {
            cable.tick = row_tick;
        }
        if (cable.copy != copy || cable.tick < 0) {
            g_link_row.cables_done = 4; // (no more for this copy: the list is in its order)
        } else if (row_tick >= cable.tick && (g_link_row.cables_done > 0 || now.next >= g_link_row.cable_parts) &&
                   (cable.coming_back ? now.arriving : with) && now.rejoins >= g_link_row.cables_done) { // (each after the copy came back)
            ++g_link_row.cables_done;
            Say("row: link cable out copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(cable.ms) +
                " frame=" + std::to_string(now.next - 1));
            coop::link::CutForTest(cable.ms, cable.sends_only);
            g_link_row.cable_back_ms = coop::transport::Endpoint::NowMs() + cable.ms;
        }
    }
    if (g_link_row.freeze_copy == copy && !g_link_row.frozen && g_link_row.freeze_tick >= 0 && row_tick >= g_link_row.freeze_tick && with &&
        now.all_with) {
        g_link_row.frozen = true;
        Say("row: link freeze copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(g_link_row.freeze_ms) +
            " frame=" + std::to_string(now.next - 1));
        coop::link::FreezeForTest(g_link_row.freeze_ms);
        coop::stands::Held(true); // (held on purpose: no line of a copy that stands still)
        std::this_thread::sleep_for(std::chrono::milliseconds(g_link_row.freeze_ms));
        coop::stands::Held(false);
        Say("row: link freeze over copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
    }
    if (g_link_row.stall_ask_copy == copy && !g_link_row.stalled_ask && now.rejoining && g_link_row.cable_back_ms >= 0 &&
        now.asked_ms >= g_link_row.cable_back_ms && !now.worded) {
        g_link_row.stalled_ask = true;
        Say("row: link stall ask copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick) + " ms=" + std::to_string(g_link_row.stall_ask_ms));
        coop::stands::Held(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(g_link_row.stall_ask_ms));
        coop::stands::Held(false);
        Say("row: link stall ask over copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
    }
    if (g_link_row.turn_copy == copy && g_link_row.turn_tick >= 0 && row_tick >= g_link_row.turn_tick) {
        TurnCamera(copy, row_tick);
    }
    if (g_link_row.die_said >= 0 || g_link_row.quit_said >= 0) { // (from the answer on they are plain ticks)
        if (FloorCallAnswered()) {
            g_link_row.die_tick = g_link_row.die_said >= 0 ? row_tick + g_link_row.die_said : g_link_row.die_tick;
            g_link_row.quit_tick = g_link_row.quit_said >= 0 ? row_tick + g_link_row.quit_said : g_link_row.quit_tick;
            g_link_row.die_said = g_link_row.quit_said = -1;
        }
    }
    if (g_link_row.die_copy == copy && g_link_row.die_tick >= 0 && row_tick >= g_link_row.die_tick) {
        Say("row: link die copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        std::_Exit(0); // (no exit handler: no Leave, nothing flushed but the row's own lines, said and flushed above)
    }
    if (g_link_row.quit_game_copy == copy && g_link_row.quit_game_tick >= 0 && row_tick >= g_link_row.quit_game_tick && !g_link_row.quit_game_done) {
        g_link_row.quit_game_done = true;
        Say("row: link quit game copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        const coop::link::Closed closed = coop::link::Quit(); // (the copy runs on: its title next)
        Say("row: link quit game closed copy=" + std::to_string(copy) + " held=" + (closed.held ? "1" : "0"));
    }
    // A copy that leaves and comes back, or restarts (s7-join-edges): once its group is whole (every member's copy with it).
    if (!g_link_row.closed_said && now.all_with && g_link_row.close_copy == copy && g_link_row.close_tick >= 0 && row_tick >= g_link_row.close_tick) {
        g_link_row.closed_said = true; // (DC2_ROW_CLOSE: its session ends here, the copy's row with it: LinkRowEnds)
        Say("row: link close copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        { // its config.json as the port last wrote it, the session's settings in force (session_settings.cpp CoopSeamConfigSaving)
            // (read whole into a buffer: no stream template of the game's own, which steplint would then read in this object)
            char        bytes[1 << 14];
            std::size_t got = 0;
            if (std::FILE *file = std::fopen((PathsSaveRoot() / ".." / "config.json").lexically_normal().string().c_str(), "rb"); file != nullptr) {
                got = std::fread(bytes, 1, sizeof bytes, file);
                std::fclose(file);
            }
            const std::string_view text(bytes, got);
            const std::size_t      at = text.find("\"more_monsters\"");
            const std::size_t      end = at == std::string_view::npos ? at : text.find_first_of(",}", at);
            const char *value = at == std::string_view::npos ? "none" : text.substr(at, end - at).find("true") != std::string_view::npos ? "true" : "false";
            Say(std::string("row: link config file more_monsters=") + value);
        }
        (void)coop::link::Close("the row's close (as Quit Game)");
        Say("row: link options closed " + OptionsWords());
        return;
    }
    if (!g_link_row.reopened && (now.all_with || (now.cut_off && g_link_row.back_copy == copy) || (now.parted && g_link_row.restart_copy == copy)) && ((g_link_row.back_copy == copy && g_link_row.back_tick >= 0 && row_tick >= g_link_row.back_tick) ||
                                                 (g_link_row.restart_copy == copy && g_link_row.restart_tick >= 0 && row_tick >= g_link_row.restart_tick))) {
        g_link_row.reopened = true;
        const bool back = g_link_row.back_copy == copy;
        Say(std::string(back ? "row: link leave back copy=" : "row: link restart copy=") + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        if (back) {
            (void)coop::link::Close("the row's leave: this copy comes back");
        } else {
            coop::link::DropForTest();
        }
        g_link_row.arrives = back || now.parted; // (one that dies in another place comes back to the session the others play on)
        // (the new link's counts start at 0, its lines said again; a copy that comes back takes the anchor's play-time count,
        // off: on again at its frame 1, as an arriver's)
        g_link_row.offers_said = g_link_row.anchors_said = g_link_row.moves_said = g_link_row.wait_ms_seen = 0;
        g_link_row.arrived_said = g_link_row.arriving_said = false;
        // (so does a joiner restarted: it asks its leader for an offer again, though it opens as it first did)
        g_link_row.clock_on = g_link_row.clock_on && !g_link_row.arrives && (back || g_link_row.join_copy != copy);
        if (std::all_of(std::begin(g_link_row.peer), std::end(g_link_row.peer), [](std::uint32_t at) { return at == 0; })) {
            // (one PC: its link closed the Endpoint the row opened at its start; opened again at the port it linked on, so the
            // other copy hears it at its address, as a copy restarted there)
            coop::transport::Options options;
            options.ports = coop::transport::PortRange{g_link_row.port, 1};
            options.loopback_only = true;
            options.shape = coop::transport::LinkShapeFromSwitches();
            g_link_row.endpoint = coop::transport::Endpoint::Open(options, &g_link_row.endpoint_why);
        }
        Open();
        return;
    }
    if (g_link_row.quit_copy == copy && (g_link_row.quit_at_offer ? now.offers > 0 : g_link_row.quit_tick >= 0 && (g_link_row.quit_at_frame ? now.next - 1 : row_tick) >= g_link_row.quit_tick)) {
        Say("row: link quit copy=" + std::to_string(copy) + " tick=" + std::to_string(row_tick));
        if (g_link_row.quit_lost_ms > 0) {
            Say("row: link quit lost copy=" + std::to_string(copy) + " ms=" + std::to_string(g_link_row.quit_lost_ms));
            coop::link::CutForTest(g_link_row.quit_lost_ms, true, [copy](const coop::wire::Datagram &datagram) {
                if (coop::session::GivesUp(datagram)) {
                    Say("row: link quit lost giveup copy=" + std::to_string(copy));
                }
            });
        }
        std::exit(0); // as a closed window ends the game (PumpHost): its exit handlers, the link's Leave first
    }
}
