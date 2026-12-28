// players_own_event.ipp: the own events' rows (part of players_row.cpp, included in place: no unit of its own; debug\test\tests\
// test_own_event.py; s10-own-event). Jep, 2026-12-23.
// Every running slot, as it changes: "row: own event tick=<t> player=<n> event=<number> thing=<chest or monster, -1 none> menu=<the menu it
// waits for, 0 none> floor=<the floor's own mode; a town's control mode, 1 the walk>", and "row: own event tick=<t> player=<n> none" once it is over.
// Beside it, as it changes: "row: own things tick=<t> player=<n> block=<first> memory=<from>+<size> own=<pictures> elsewhere=<pictures> words=<open words>
// tables=<message tables not this copy's>"
// (event_slot.hpp EventSeen), and "row: own place tick=<t> memory=<from>+<size> fishing=<0/1>": the place's own stack 5.
// With DC2_ROW_OWN, as it changes, what of a body the game's check for a floor's event looks at first (dng_main.cpp IsEventRun): "row: may ask <n> tick=<t>
// free=<its program lets it> holds=<what it carries> landed=<0/1> eye=<0/1>".
// DC2_ROW_AUTOSAVE=<tick>: the game's autosave is on from that tick (without a window it is off).
// DC2_ROW_OWN=<tick>:<player>:<what>;...   (or a wait in the tick's place, script_reads.cpp) on every copy alike, each said "row: own set <what> player=<n> tick=<t> ...":
//   talk    the player stands by the nearest live monster that is no boss, which has words (the game's own talk check answers a monster form
//           alone; its debug switch, monster_talk, lets a hero ask it): the row's press starts the talk
//   villager  in a town: the player stands by the town's villager of its own number (the first for player 1, ...) among those whose talk area is
//           their own spot, so each player has one
//   shop    in a town: the player stands by the keeper who sells in the open (villager 33 of Palm Brinks, palm_brinks_talk.luau), each player at a side;
//           with that one not about, the first villager is given the number, and so the keeper's talk
//   coins   in a town: the player stands by the coin collector (villager 4, as "shop" does) with both rare coins in its bag, the collector's request taken on
//   garment in a town: the player stands by the tailor (villager 11), its garment finished and not yet given
//   with    in a town: the player stands by the villager a player was last put by, at its other side, and so the town keeps that villager still: it does so for
//           player 1 alone (editloop.cpp StayNearVillager), and from player 2 alone a villager walks on
// After "villager", "shop", "coins", "garment" and "paint", every fifth tick of the next sixty: "row: own stand tick=<t> player=<n> villager=<slot> away=<how far> reach=<how near a talk is asked: the villager's own, or 30>"
//   counter in a house: the player stands before the counter of the first villager who is asked over one (its talk area is not its own spot): that area is in
//           the counter, so a step from it towards where player 1 came in, each player at a side. Player 1 is put there first
//   box     in a town: the player stands by the town's closed chest of its own number (the first for player 1, ...); it holds one Bread for player 1's,
//           one Cheese for player 2's, so whose gift is whose is seen in the bags
//   samebox in a town: the player stands by the first closed chest, each at a side
//   book    in a town: the player stands by the first book or notice, each at a side
//   guards  in Palm Brinks: the player stands in the spot of the gate's two guards (event 550), each at a side; the spot is on, and two villagers beside each other in
//           the scene are the guards if none are about
//   phrase, safe   in Palm Brinks: as "villager", and that villager is given the number, and the town the side quests, of one who asks for a
//           phrase to join, or for the number of the mayor's safe (two name entries)
//   paint   in a town: the player stands by Parn (villager 5, as "shop" does), who waits for the Golden Paint (an item choice) and has not joined; the paint is on
//           the first place of the player's bag
//   purse   every player has 5,000 of its own and 3 Bread on the first place of its bag's second line (where the shop's page goes from the first of
//           its goods), and one Shield Kit is left to buy (the game sells 21 in all)
//   save    in Palm Brinks: the player stands at its first save crystal, beside whoever stands there
//   shot    the picture this copy last drew, where the player is at it: <its folder>\own-<tick>.png
//   kit     its own shop's page says yes to one Shield Kit, as a press on its question does (view own_shop.cpp)
//   here    nothing: where the player stands is where "home" takes it
//   home    from that tick on, as soon as no event of its own runs: the player stands again where "here", "villager" or "shop" found it (a press asks no second talk)
//   stone   the player stands by the floor's geostone (made here on a floor that has none)
//   boulder one of the floor's random stones stands by the player (every floor has them, those it does not show far below it: automap.cpp)
//   chest   the player stands by the chest DC2_ROW_PLACE_CHEST last stood somebody by
//   lock    that chest is locked, no trap on it
//   force   that chest is locked and trapped (the trap that takes life)
//   mimic   that chest hides a mimic: the monster it holds is the nearest live one's kind
//   flags   nothing: that chest's lock, trap and mimic bits, said
//   kill    the monster the player's own event talks to has no life left, as another's last blow leaves it
//   fade    its screen is faded out to black as the bag-full menu's script does before that menu ("row: own fade left" says it)
//   level   its weapon goes up a level, as far as its notice says it (the game's guide of levelling up looks at that alone)
//   unread  nobody has seen a guide of levelling up yet in this save
//   clear   the floor's monsters are gone, and the mimics but that chest's: the next look of the game finds the floor cleared (event 1500, everyone's)

// The word a name entry that is open here is right with, as it changes: "row: own word tick=<t> <the word>", and "none" once it is shut.
// With DC2_ROW_SHOP_SAY, as it changes: "row: own shop tick=<t> money=<player 1's>/<player 2's> kits=<bought> bags=<item>x<how many>,.../<player 2's>",
// and "row: own kept tick=<t> coins=<the collector's request: 1 taken on, 2 done>/<the collector's place in the party, 128 in> garment=<the tailor's two> stone=<the
// flag "a geostone was told of"> windows=<the place's message windows open on this copy> paint=<Parn's two>",
// and "row: own save tick=<t> waits=<1: this copy's player has said yes to its save, and a friend's talk is half done>",
// and "row: own words tick=<t> player=<n> window=<which of its talk's messages and choices, from 1> said=<0 revealing, 1 a page's end, 2 read to its end>".

struct OwnRowSet {
    long long   tick = 0;
    int         player = 0;
    std::string what;
    bool        done = false;
    int         wait = -1; // RowWaitRead's: no tick till its line came
};
struct OwnRowSay {
    bool                   read = false;
    std::vector<OwnRowSet> sets;
    std::string            said[coop::kMaxPlayers], asks[coop::kMaxPlayers], things[coop::kMaxPlayers], place, shop, word, kept, boxes, town, words[coop::kMaxPlayers];
    int                    windows[coop::kMaxPlayers]{}, serial[coop::kMaxPlayers]{};
    int                    fish_mark = -1;
    bool                   save_waits = false;
    float                  home[coop::kMaxPlayers][4]{};
    std::string            guards;
    int                    villager[coop::kMaxPlayers]{}, last_villager = 0; // (scene slots; 0: put by none)
    long long              stood[coop::kMaxPlayers]{};
};
// LOCAL, lifetime: process. The rows' own bookkeeping.
OwnRowSay g_own_row;

constexpr float kBeside = 15.0f; // (as PlaceAtChest's)

void ReadOwnRow(OwnRowSay &row) {
    row.read = true;
    const char *text = std::getenv("DC2_ROW_OWN");
    while (text != nullptr && *text) {
        OwnRowSet one;
        char      what[16]{};
        bool      read = false;
        if (*text == '@') {
            one.wait = coop::testhooks::RowWaitRead(text, "DC2_ROW_OWN", 0);
            one.tick = LocalRow::kWaiting;
            read = std::sscanf(text, "%d:%15[a-z]", &one.player, what) == 2;
        } else {
            read = std::sscanf(text, "%lld:%d:%15[a-z]", &one.tick, &one.player, what) == 3;
        }
        if (read) {
            one.what = what;
            row.sets.push_back(one);
        }
        text = std::strchr(text, ';');
        text = text != nullptr ? text + 1 : nullptr;
    }
}

std::string StandByMonster(CActionChara &body) {
    float at[4]{}, pos[4]{}, stand[4]{};
    int   found = -1;
    float nearest = 0.0f;
    body.GetPosition(at);
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *monster = LiveMonster(i);
        if (monster == nullptr || monster->tbl == nullptr || monster->tbl->boss != 0) {
            continue;
        }
        monster->GetPosition(pos);
        if (const float away = GroundDistance(at, pos); found < 0 || away < nearest) {
            found = i;
            nearest = away;
            std::copy(std::begin(pos), std::end(pos), std::begin(stand));
        }
    }
    if (found < 0) {
        return "nowhere (no monster)";
    }
    CActiveMonster *monster = LiveMonster(found);
    monster->locate_param = std::max<int>(monster->locate_param, 0); // (which of its words: the first)
    dngGetDebugInfo()->monster_talk = 1;
    body.SetPosition(stand[0] + kBeside, stand[1], stand[2]);
    return "monster=" + std::to_string(found) + " id=" + std::to_string(monster->monster_id);
}

int NearestKind(CActionChara &body) {
    float at[4]{}, pos[4]{}, nearest = 0.0f;
    int   kind = -1;
    body.GetPosition(at);
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *monster = LiveMonster(i);
        if (monster == nullptr || monster->tbl == nullptr || monster->tbl->boss != 0) {
            continue;
        }
        monster->GetPosition(pos);
        if (const float away = GroundDistance(at, pos); kind < 0 || away < nearest) {
            kind = monster->monster_id;
            nearest = away;
        }
    }
    return kind;
}

void NoteVillager(coop::PlayerNo player, int slot, long long at) {
    g_own_row.villager[player.row()] = g_own_row.last_villager = slot;
    g_own_row.stood[player.row()] = at;
}

std::string StandWith(coop::PlayerNo player, CActionChara &body) {
    CScene *const      scene = GetMainScene();
    const int          slot = g_own_row.last_villager;
    CCharacter2 *const villager = scene != nullptr && slot > 0 && scene->IsActive(1, slot) != 0 ? scene->GetCharacter(slot) : nullptr;
    if (villager == nullptr) {
        return "nowhere (nobody was put by a villager)";
    }
    float at[4]{};
    villager->GetPosition(at);
    body.GetPosition(g_own_row.home[player.row()]);
    body.SetPosition(at[0], at[1], at[2] + 12.0f);
    return "villager=" + std::to_string(slot);
}

void SayStand(coop::PlayerNo player, long long at) {
    const int       slot = g_own_row.villager[player.row()];
    const long long since = at - g_own_row.stood[player.row()];
    if (slot == 0 || since > 60 || since % 5 != 0 || GetMainScene() == nullptr) {
        return;
    }
    CCharacter2 *const  villager = GetMainScene()->GetCharacter(slot);
    CActionChara *const body = coop::BodyOf(player);
    if (villager == nullptr || body == nullptr) {
        return;
    }
    float stands[4]{}, own[4]{}, area[4]{};
    GetMainScene()->villager_mngr.GetTalkRect(slot, area);
    villager->GetPosition(stands);
    body->GetPosition(own);
    char said[120];
    std::snprintf(said, sizeof said, "row: own stand tick=%lld player=%d villager=%d away=%.1f reach=%.0f", at, player.number(), slot, mgDistVector(stands, own),
                  area[3] > 0.0f ? area[3] : 30.0f);
    Say(said);
}

std::string StandByVillager(coop::PlayerNo player, CActionChara &body, long long tick, int number = 0) {
    CScene *scene = GetMainScene();
    int     nth = 0;
    for (int slot = SCENE_VILLAGER_SLOT_TOP; scene != nullptr && slot < SCENE_TALK_SLOT_END; ++slot) {
        float        rect[4]{}, at[4]{};
        CCharacter2 *villager = scene->IsActive(1, slot) != 0 ? scene->GetCharacter(slot) : nullptr;
        if (villager == nullptr || scene->villager_mngr.GetTalkRect(slot, rect) != 0 || ++nth < player.number()) {
            continue;
        }
        villager->GetPosition(at);
        body.GetPosition(g_own_row.home[player.row()]);
        body.SetPosition(at[0] + 12.0f, at[1], at[2]); // (as PlaceAtVillager's)
        if (number != 0) {
            scene->SetCharaNo(slot, number);
        }
        NoteVillager(player, slot, tick);
        return "villager=" + std::to_string(slot);
    }
    return "nowhere (villagers=" + std::to_string(nth) + ")";
}

std::string StandAtCounter(coop::PlayerNo player, CActionChara &body);

// The player beside the town's villager of that number; one not about: the first villager is given it, and so its talk (in a shop the keeper behind the
// counter, the player before it).
std::string StandByNumber(coop::PlayerNo player, CActionChara &body, int number, long long tick) {
    CScene *const scene = GetMainScene();
    int           found = -1, first = -1;
    std::string   there;
    for (int slot = SCENE_VILLAGER_SLOT_TOP; scene != nullptr && slot < SCENE_TALK_SLOT_END; ++slot) {
        float rect[4]{};
        if (scene->IsActive(1, slot) == 0 || scene->GetCharacter(slot) == nullptr || scene->villager_mngr.GetTalkRect(slot, rect) != 0) {
            continue;
        }
        there += " " + std::to_string(scene->GetCharaNo(slot));
        first = first < 0 ? slot : first;
        found = scene->GetCharaNo(slot) == number ? slot : found;
    }
    const bool made = found < 0;
    for (int slot = SCENE_VILLAGER_SLOT_TOP; made && first < 0 && scene != nullptr && slot < SCENE_TALK_SLOT_END; ++slot) {
        if (scene->IsActive(1, slot) != 0 && scene->GetCharacter(slot) != nullptr) {
            scene->SetCharaNo(slot, number);
            return StandAtCounter(player, body);
        }
    }
    if (made && first < 0) {
        return "nowhere (no villager)";
    }
    if (made) {
        found = first;
        scene->SetCharaNo(found, number);
    }
    float stands[4]{};
    scene->GetCharacter(found)->GetPosition(stands);
    body.GetPosition(g_own_row.home[player.row()]);
    body.SetPosition(stands[0] + (player.row() % 2 == 0 ? 12.0f : -12.0f), stands[1], stands[2]);
    NoteVillager(player, found, tick);
    return "villager=" + std::to_string(found) + " made=" + (made ? "1" : "0") + " there:" + there;
}

// The save as the coin collector's talk (palm_brinks_quests.luau), the tailor's (villager_recruitment.luau) or Parn's (npc_dialogue.luau) asks for it: the
// town's first request done, the villager's own taken on, the villager not joined yet, and the coins or the paint in the player's own bag or the garment finished.
constexpr int kCollector = 4, kCollectorAsks = 2, kCoins[] = {201, 202}, kTailor = 11, kTailorAsks = 7, kSmithsLeft = 104, kTailorAt = 8, kStoneTold = 31;
constexpr int kParn = 5, kParnAsks = 1, kParnInParty = 22, kPaint = 376;

std::string AskReady(coop::PlayerNo player, CActionChara &body, int villager, long long tick) {
    CSaveData *const save = GetSaveData();
    const bool       coins = villager == kCollector, paint = villager == kParn;
    const int        asks = coins ? kCollectorAsks : paint ? kParnAsks : kTailorAsks;
    if (save == nullptr) {
        return "nowhere (no save)";
    }
    QUEST_PLAY_DATA *const requests = save->quest_data.play;
    requests[0].accepted = requests[0].cleared = 1;
    requests[asks].accepted = 1;
    requests[asks].cleared = 0;
    PARTY_CHARA_INFO &person = GetUserDataMan()->party_chara[(paint ? kParnInParty : villager) - 1];
    person.status = 0; // (this moment's save has both joined already: as one who never has)
    person.chara_no = -1;
    person.point = 0;
    if (coins) {
        save->SetBitFlag(kSmithsLeft, 1);
        coop::WithBagInGame(player, [](void *) {
            for (int coin : kCoins) {
                GetUserDataMan()->GetItem(coin, 1);
            }
        }, nullptr);
    } else if (paint) {
        coop::WithBagInGame(player, [](void *) {
            CGameDataUsed *places = GetUserDataMan()->used_data;
            GetUserDataMan()->GetItem(kPaint, 1);
            for (CGameDataUsed &place : std::span(GetUserDataMan()->used_data)) {
                if (place.item_no == kPaint) {
                    std::swap(place, places[0]); // (where the picker's cursor starts)
                    return;
                }
            }
        }, nullptr);
    } else {
        save->SetShortFlag(kTailorAt, 2);
    }
    return StandByNumber(player, body, villager, tick);
}

std::string StandAtCounter(coop::PlayerNo player, CActionChara &body) {
    CScene *const scene = GetMainScene();
    for (int slot = SCENE_VILLAGER_SLOT_TOP; scene != nullptr && slot < SCENE_TALK_SLOT_END; ++slot) {
        CCharacter2 *const keeper = scene->IsActive(1, slot) != 0 ? scene->GetCharacter(slot) : nullptr;
        float              area[4]{}, at[4]{}, turn[4]{};
        if (keeper == nullptr || scene->villager_mngr.GetTalkRect(slot, area) == 0) {
            continue;
        }
        const float range = area[3] > 0.0f ? area[3] : 30.0f;
        keeper->GetPosition(at);
        keeper->GetRotation(turn);
        sceVu0FMATRIX to_world;
        mgUnitMatrix(to_world);
        mgCreateMatrixPY(to_world, at, turn[1]);
        area[3] = 1.0f;
        sceVu0ApplyMatrix(at, to_world, area); // (as the game's own look for a talk: scenevillager.cpp GetTalkEvent)
        body.GetPosition(g_own_row.home[player.row()]);
        const float *const came = g_own_row.home[coop::BodyOf(*coop::PlayerNo::FromRow(0)) != nullptr ? 0 : player.row()];
        const float        dx = came[0] - at[0], dz = came[2] - at[2], away = std::max(std::sqrt(dx * dx + dz * dz), 1.0f);
        constexpr float    kBefore = 22.0f; // (the area reaches 30: near enough for the press, clear of the counter)
        const float        side = player.row() % 2 == 0 ? 8.0f : -8.0f;
        body.SetPosition(at[0] + (dx * kBefore - dz * side) / away, g_own_row.home[player.row()][1], at[2] + (dz * kBefore + dx * side) / away);
        char said[120];
        std::snprintf(said, sizeof said, "villager=%d number=%d area=%.0f,%.0f range=%.0f", slot, scene->GetCharaNo(slot), at[0], at[2], range);
        return said;
    }
    return "nowhere (nobody asked over a counter)";
}

// The town's nth closed chest, or its first book, and all of them told, for a row's writer to see.
std::string StandAtBox(coop::PlayerNo player, CActionChara &body, bool own) {
    CScene *const scene = GetMainScene();
    CMap *const   map = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    const int     wanted = own ? player.number() : 1;
    int           found = -1, nth = 0;
    std::string   there;
    float         stands[4]{};
    for (int i = 0; map != nullptr && i < map->tr_box_num; ++i) {
        CMapTreasureBox *const box = map->GetTrBox(i);
        if (box == nullptr || box->active == 0) {
            continue;
        }
        float at[4]{};
        box->GetWorldPosition(at); // (it may stand on a building's part)
        char one[80];
        std::snprintf(one, sizeof one, " %d=%dx%d@%.0f,%.0f,%.0f", i, box->item_no, box->item_num, at[0], at[1], at[2]);
        there += one;
        if (++nth == wanted) {
            found = i;
            std::copy(std::begin(at), std::end(at), std::begin(stands));
        }
    }
    if (found < 0) {
        return "nowhere there:" + there;
    }
    CMapTreasureBox *const box = map->GetTrBox(found);
    constexpr int          kGifts[] = {0x10C, 0x10D};
    box->item_no = kGifts[own ? player.row() % 2 : 0];
    box->item_num = 1;
    body.GetPosition(g_own_row.home[player.row()]);
    body.SetPosition(stands[0] + (player.row() % 2 == 0 ? 12.0f : -12.0f), stands[1], stands[2]);
    // (a chest without a flag comes back, one off or on a building that is not shown cannot be opened: a row that stands by such a one says nothing)
    return "box=" + std::to_string(found) + " item=" + std::to_string(box->item_no) + " flag=" + std::to_string(box->flag_no) + " press=" +
           std::to_string(box->func_point != nullptr && box->func_point->enable != 0 ? 1 : 0) + " shown=" +
           std::to_string(box->GetShow() != 0 && (box->parts == nullptr || box->parts->GetShow() != 0) ? 1 : 0) + " there:" + there;
}

std::string StandAtBook(coop::PlayerNo player, CActionChara &body) {
    CScene *const scene = GetMainScene();
    CMap *const   map = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    std::string   there;
    CFuncPoint   *book = nullptr;
    if (map != nullptr) {
        map->func_point.GetStart(FUNC_POINT_EVENT);
        for (CFuncPoint *point = map->func_point.Get(); point != nullptr; point = map->func_point.Get()) {
            if ((point->event.flag & FUNC_EVENT_BOOK) != 0) {
                char one[80];
                std::snprintf(one, sizeof one, " %.0f,%.0f,%.0f", point->position[0], point->position[1], point->position[2]);
                there += one;
                book = book == nullptr ? point : book;
            }
        }
        map->func_point.GetEnd();
    }
    if (book == nullptr) {
        return "nowhere there:" + there;
    }
    body.GetPosition(g_own_row.home[player.row()]);
    body.SetPosition(book->position[0] + (player.row() % 2 == 0 ? 3.0f : -3.0f), book->position[1], book->position[2]);
    return "book there:" + there;
}

// The town's control mode as it changes: "row: own town tick=<t> mode=<1 the walk>".
void SayTown(long long tick) {
    const std::string said = std::getenv("DC2_ROW_SHOP_SAY") != nullptr && PortLoopNo == LOOP_EDIT ? "mode=" + std::to_string(PortTownControlMode) : "";
    if (!said.empty() && said != std::exchange(g_own_row.town, said)) {
        Say("row: own town tick=" + std::to_string(tick) + " " + said);
    }
}

// The town's closed chests, as one is opened or shut or gone: "row: own boxes tick=<t> closed=<how many> taken=<how many of all the save has as taken> lids=<a chest's number:its lid's turn in hundredths>,...".
void SayBoxes(long long tick) {
    CScene *const scene = std::getenv("DC2_ROW_SHOP_SAY") != nullptr && PortLoopNo == LOOP_EDIT ? GetMainScene() : nullptr;
    CMap *const   map = scene != nullptr ? scene->GetMap(scene->active_map) : nullptr;
    if (map == nullptr) {
        return;
    }
    int                 closed = 0, taken = 0;
    std::string         lids;
    CMapFlagData *const flags = GetSaveData()->GetMapFlag(scene->GetMainMapNo());
    for (int i = 0; i < map->tr_box_num; ++i) {
        CMapTreasureBox *const box = map->GetTrBox(i);
        taken += box != nullptr && box->flag_no > 0 && flags != nullptr && flags->GetFlag(box->flag_no) != 0 ? 1 : 0;
        if (box == nullptr || box->active == 0) {
            continue;
        }
        ++closed;
        float     turn[4]{};
        mgCFrame *lid = box->CObjectFrame::frame != nullptr ? box->CObjectFrame::frame->SearchFrame("top") : nullptr;
        if (lid != nullptr) {
            lid->GetRotation(turn);
        }
        if (turn[0] != 0.0f) {
            lids += (lids.empty() ? "" : ",") + std::to_string(i) + ":" + std::to_string(std::lround(turn[0] * 100.0f));
        }
    }
    const std::string said = "closed=" + std::to_string(closed) + " taken=" + std::to_string(taken) + " lids=" + (lids.empty() ? "none" : lids);
    if (said != std::exchange(g_own_row.boxes, said)) {
        Say("row: own boxes tick=" + std::to_string(tick) + " " + said);
    }
}

constexpr int kGuard = 50, kGuardsSpot = 550; // (m01.luau talk_to_gate_guards: the one of that number and the next in the scene)

std::string StandAtGuards(coop::PlayerNo player, CActionChara &body) {
    CScene *const scene = GetMainScene();
    CMap *const   map = scene != nullptr && scene->GetMainMapNo() == 10 ? scene->GetMap(scene->active_map) : nullptr;
    CFuncPoint   *spot = nullptr;
    if (map != nullptr) {
        map->func_point.GetStart(FUNC_POINT_EVENT);
        for (CFuncPoint *point = map->func_point.Get(); point != nullptr; point = map->func_point.Get()) {
            spot = point->event.point_no == kGuardsSpot ? point : spot;
        }
        map->func_point.GetEnd();
    }
    if (spot == nullptr) {
        return "nowhere (no spot)";
    }
    for (int slot = SCENE_VILLAGER_SLOT_TOP; scene->SearchCharaID(kGuard) < 0 && slot + 1 < SCENE_TALK_SLOT_END; ++slot) {
        if (scene->IsActive(1, slot) != 0 && scene->IsActive(1, slot + 1) != 0) {
            scene->SetCharaNo(slot, kGuard);
            scene->SetCharaNo(slot + 1, kGuard + 1);
        }
    }
    spot->enable = 1;
    body.GetPosition(g_own_row.home[player.row()]);
    body.SetPosition(spot->position[0] + (player.row() % 2 == 0 ? 8.0f : -8.0f), spot->position[1], spot->position[2]);
    return "guard=" + std::to_string(scene->SearchCharaID(kGuard));
}

// The guards, as their holds change: "row: own guards tick=<t> holds=<how often the first is held still>/<the second>".
void SayGuards(long long tick) {
    CScene *const scene = std::getenv("DC2_ROW_SHOP_SAY") != nullptr && PortLoopNo == LOOP_EDIT ? GetMainScene() : nullptr;
    const int     guard = scene != nullptr ? scene->SearchCharaID(kGuard) : -1;
    if (guard < 0) {
        return;
    }
    std::string said;
    for (int slot : {guard, guard + 1}) {
        const int at = scene->villager_mngr.SearchDataIDatCharaID(slot);
        said += (said.empty() ? "" : "/") + (at >= 0 ? std::to_string(scene->villager_mngr.GetData(at)->stay) : std::string("none"));
    }
    if (said != std::exchange(g_own_row.guards, said)) {
        Say("row: own guards tick=" + std::to_string(tick) + " holds=" + said);
    }
}

std::string StandAtCrystal(coop::PlayerNo player, CActionChara &body) {
    constexpr float kCrystal[] = {559.3f, 4.1f, 120.1f}; // Palm Brinks' first (scenevillager.cpp GameObjInfo, map 10)
    if (GetMainScene() == nullptr || GetMainScene()->GetMainMapNo() != 10) {
        return "nowhere (not Palm Brinks)";
    }
    body.GetPosition(g_own_row.home[player.row()]);
    body.SetPosition(kCrystal[0] + 10.0f, kCrystal[1], kCrystal[2] + 8.0f * static_cast<float>(player.row())); // (it asks within 20)
    return "crystal=0 there=" + std::to_string(GetMainScene()->IsActive(1, 0x7A) != 0 ? 1 : 0);
}

std::string AskKit(coop::PlayerNo player) {
    if (!coop::OwnRow(player).PlaysNow()) {
        return "not here";
    }
    constexpr int kPrice = 500;
    coop::AskAct(player, coop::shop::BuyAct({.item = ITEM_ID_SHIELD_KIT, .count = 1, .mode = SHOP_SELL_MODE_MONEY, .total = kPrice}));
    return "price=" + std::to_string(kPrice);
}

// Every player's purse and Bread; false: one has none of its own here.
bool FillPurses() {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto bag = coop::roster::In(player) ? coop::LiveBagOf(player) : std::nullopt;
        if (!bag) {
            if (coop::roster::In(player)) {
                return false;
            }
            continue;
        }
        *bag->gilda = 5000;
        coop::WithBagInGame(player, [](void *) {
            constexpr int  kBread = 0x10C, kSecondLine = 6;
            CGameDataUsed *places = GetUserDataMan()->used_data;
            GetUserDataMan()->GetItem(kBread, 3);
            for (CGameDataUsed &place : std::span(GetUserDataMan()->used_data)) {
                if (place.item_no == kBread) {
                    std::swap(place, places[kSecondLine]);
                    return;
                }
            }
        }, nullptr);
    }
    return true;
}

// What each player's bag has, by the item's number.
std::string ItemsInBag(coop::PlayerNo player) {
    std::map<int, int> items;
    coop::WithBagInGame(player, [](void *sum) {
        for (CGameDataUsed &place : std::span(GetUserDataMan()->used_data)) {
            if (place.item_no > 0) {
                (*static_cast<std::map<int, int> *>(sum))[place.item_no] += place.GetNum();
            }
        }
    }, &items);
    std::string said;
    for (const auto &[item, many] : items) {
        said += (said.empty() ? "" : ",") + std::to_string(item) + "x" + std::to_string(many);
    }
    return said;
}

std::string OwnShot(coop::PlayerNo player, long long at) {
    // (in an event that is everyone's: its player's copy)
    if (!(coop::OwnRow(player).PlaysNow() || coop::testhooks::PlaysHere(player)) || std::getenv("DC2_ROW_LOG") == nullptr) {
        return "not here";
    }
    std::vector<std::uint8_t>   pixels;
    std::uint32_t               width = 0, height = 0;
    const std::filesystem::path path = std::filesystem::path(std::getenv("DC2_ROW_LOG")).parent_path() / ("own-" + std::to_string(at) + ".png");
    const bool ok = (gfx::ReadbackTexture(gfx::kPreviousFrame, pixels, width, height) || gfx::ReadbackFrame(pixels, width, height)) &&
                    gfx::WritePng(path, pixels.data(), width, height);
    return ok ? "made" : "none";
}

void SayShop(long long tick) {
    if (std::getenv("DC2_ROW_SHOP_SAY") == nullptr || GetUserDataMan() == nullptr) {
        return;
    }
    std::string money, bags;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto bag = coop::roster::In(player) ? coop::LiveBagOf(player) : std::nullopt;
        money += (player.row() > 0 ? "/" : "") + std::to_string(bag ? *bag->gilda : 0);
        bags += (player.row() > 0 ? "/" : "") + (bag ? ItemsInBag(player) : std::string());
    }
    std::string said = "money=" + money + " kits=" + std::to_string(GetUserDataMan()->special_item_bought) + " bags=" + bags;
    if (said != std::exchange(g_own_row.shop, said)) {
        Say("row: own shop tick=" + std::to_string(tick) + " " + said);
    }
    CSaveData *const save = GetSaveData();
    int              open = 0;
    for (int window = 0; GetMainScene() != nullptr && window < 4; ++window) {
        const ClsMes *const mes = GetMainScene()->GetMessage(window);
        open += mes != nullptr && mes->open != 0 && mes->mes_no != -1 ? 1 : 0;
    }
    said = "coins=" + std::to_string(GetQuestRequestStatus(kCollectorAsks)) + "/" + std::to_string(GetUserDataMan()->GetPartyCharaStatus(kCollector)) +
           " garment=" + std::to_string(GetQuestRequestStatus(kTailorAsks)) + "/" + std::to_string(GetUserDataMan()->GetPartyCharaStatus(kTailor)) +
           " stone=" + std::to_string(save != nullptr ? save->GetBitFlag(kStoneTold) : -1) + " windows=" + std::to_string(open) + " paint=" +
           std::to_string(GetQuestRequestStatus(kParnAsks)) + "/" + std::to_string(GetUserDataMan()->GetPartyCharaStatus(kParnInParty));
    if (said != std::exchange(g_own_row.kept, said)) {
        Say("row: own kept tick=" + std::to_string(tick) + " " + said);
    }
    if (const bool waits = coop::OwnSaveWaits(); waits != std::exchange(g_own_row.save_waits, waits)) { // (after what the talk left: a row reads their order)
        Say("row: own save tick=" + std::to_string(tick) + " waits=" + (waits ? "1" : "0"));
    }
}

std::string StandByStone(CActionChara &body) {
    float at[4]{};
    body.GetPosition(at);
    const bool made = GeoStone.flag == 0;
    if (made) {
        GeoStone.SetPosition(at[0], at[1] + 20.0f, at[2]); // (its reach is measured 20 below it: dng_event.cpp CheckEvent)
        GeoStone.SetFlag(1);
    } else {
        GeoStone.GetPosition(at);
        body.SetPosition(at[0] + kBeside, at[1] - 20.0f, at[2]);
    }
    return std::string("made=") + (made ? "1" : "0");
}

std::string OwnRowDo(const OwnRowSet &set, coop::PlayerNo player, CActionChara &body, long long at) {
    if (set.what == "shot") {
        return OwnShot(player, at);
    }
    if (set.what == "talk") {
        return StandByMonster(body);
    }
    if (set.what == "villager") {
        return StandByVillager(player, body, at);
    }
    if (set.what == "phrase" || set.what == "safe") { // (palm_brinks_talk.luau: villagers 25 and 17; their requests 19 and 12)
        QuestRequestClear(0, 0);
        if (set.what == "safe") {
            QuestRequestSetFlag(12, 1);
        }
        return StandByVillager(player, body, at, set.what == "phrase" ? 25 : 17);
    }
    if (set.what == "shop") {
        return StandByNumber(player, body, 33, at);
    }
    if (set.what == "coins" || set.what == "garment" || set.what == "paint") {
        return AskReady(player, body, set.what == "coins" ? kCollector : set.what == "paint" ? kParn : kTailor, at);
    }
    if (set.what == "with") {
        return StandWith(player, body);
    }
    if (set.what == "counter") {
        return StandAtCounter(player, body);
    }
    if (set.what == "box" || set.what == "samebox") {
        return StandAtBox(player, body, set.what == "box");
    }
    if (set.what == "book") {
        return StandAtBook(player, body);
    }
    if (set.what == "guards") {
        return StandAtGuards(player, body);
    }
    if (set.what == "save") {
        return StandAtCrystal(player, body);
    }
    if (set.what == "purse") {
        GetUserDataMan()->special_item_bought = 0x14;
        return FillPurses() ? "money=5000 kits=20" : "none (no bag of its own)";
    }
    if (set.what == "kit") {
        return AskKit(player);
    }
    if (set.what == "here") {
        body.GetPosition(g_own_row.home[player.row()]);
        const char *const map = GetMainScene() != nullptr ? GetMainScene()->GetMapName(GetMainScene()->active_map) : nullptr;
        return std::string("noted map=") + (map != nullptr ? map : "none");
    }
    if (set.what == "home") {
        const float *const home = g_own_row.home[player.row()];
        body.SetPosition(home[0], home[1], home[2]);
        return "back";
    }
    if (set.what == "stone") {
        return StandByStone(body);
    }
    if (set.what == "chest" || set.what == "lock" || set.what == "force" || set.what == "mimic" || set.what == "flags") {
        if (g_row.chest < 0) {
            return "nowhere (no chest)";
        }
        CTreasureBox &box = TreasureBoxMan->box[g_row.chest];
        constexpr int kLock = 2, kTrap = 4, kTakesLife = 8, kTraps = kTrap | kTakesLife | 16 | 32 | 128; // treasure_chest.luau's bits
        if (set.what == "flags") {
            return "chest=" + std::to_string(g_row.chest) + " lock=" + std::to_string((box.flags & kLock) != 0) + " trap=" + std::to_string((box.flags & kTrap) != 0) +
                   " mimic=" + std::to_string((box.flags & TREASURE_BOX_FLAG_MIMIC) != 0) + " state=" + std::to_string(static_cast<int>(box.state));
        }
        if (set.what == "lock") {
            box.flags = (box.flags & ~kTraps) | kLock;
        } else if (set.what == "force") {
            box.flags = (box.flags & ~kTraps) | kLock | kTrap | kTakesLife;
        } else if (set.what == "mimic") {
            const int kind = NearestKind(body);
            if (kind < 0) {
                return "nowhere (no monster)";
            }
            box.flags = (box.flags & ~(kTraps | kLock)) | TREASURE_BOX_FLAG_MIMIC;
            box.item[0] = static_cast<s16>(kind);
        } else {
            float at[4]{};
            box.GetPosition(at);
            body.SetPosition(at[0] + kBeside, at[1], at[2]);
        }
        return "chest=" + std::to_string(g_row.chest);
    }
    if (set.what == "kill") {
        CActiveMonster *monster = LiveMonster(coop::EventThing(player));
        if (monster == nullptr) {
            return "nobody (no talk runs)";
        }
        monster->life = 0;
        return "monster=" + std::to_string(coop::EventThing(player));
    }
    if (set.what == "fade") {
        const coop::OwnFadeSwap swap = coop::BeginOwnFade(player, coop::OwnFadeFrom::kClear);
        GetMainScene()->fade.FadeOut(1, 0.0f, 0.0f, 0.0f);
        coop::EndOwnFade(swap);
        return "black";
    }
    if (set.what == "boulder") {
        CMapParts *const stone = AutoMapGen.random_stone[0];
        if (stone == nullptr) {
            return "nowhere (this floor's map has none)";
        }
        float at[4]{};
        body.GetPosition(at);
        stone->SetPosition(at[0] + kBeside, at[1], at[2]);
        return std::string("found=") + (AutoMapGen.SearchRandomStone(at, 30.0f) != nullptr ? "1" : "0"); // (as the game's own check looks: dng_main.cpp IsEventRun)
    }
    if (set.what == "level") {
        if (!coop::BeginOwnPass(player)) { // (the notice is each player's: bodies.cpp)
            return "nobody (no pass)";
        }
        LevelupInfo.SetLevelUpInfo(320, 224, 0, 2);
        coop::EndOwnPass();
        return "seen=" + std::to_string(DngSaveData->GetBitFlag(SAVE_FLAG_GUIDE_LEVEL_UP));
    }
    if (set.what == "unread") {
        const int seen = DngSaveData->GetBitFlag(SAVE_FLAG_GUIDE_LEVEL_UP);
        DngSaveData->SetBitFlag(SAVE_FLAG_GUIDE_LEVEL_UP, 0);
        return "seen=" + std::to_string(seen);
    }
    if (set.what == "clear") {
        CTreasureBox *const held = g_row.chest >= 0 ? &TreasureBoxMan->box[g_row.chest] : nullptr;
        const int           mimic = held != nullptr ? held->flags & TREASURE_BOX_FLAG_MIMIC : 0;
        const int           gone = MonstersGone();
        if (held != nullptr) {
            held->flags |= mimic;
        }
        return "monsters=" + std::to_string(gone);
    }
    return "unknown";
}

// The last message or choice of the player's own talk and what the step reads of it: a row presses on these lines, not on a time.
void SayTalk(OwnRowSay &row, coop::PlayerNo player, long long tick) {
    if (std::getenv("DC2_ROW_SHOP_SAY") == nullptr) {
        return;
    }
    if (!coop::HasEvent(player)) {
        row.windows[player.row()] = 0;
        row.words[player.row()].clear();
        return;
    }
    int last = 0, said = 0;
    for (const coop::TextWindowNow &window : coop::TextWindowsOf(player)) {
        if (static_cast<int>(window.serial) > last) {
            last = static_cast<int>(window.serial);
            said = window.said;
        }
    }
    if (last == 0) {
        return;
    }
    row.windows[player.row()] += last != std::exchange(row.serial[player.row()], last) ? 1 : 0;
    std::string words = "window=" + std::to_string(row.windows[player.row()]) + " said=" + std::to_string(said);
    if (words != row.words[player.row()]) {
        Say("row: own words tick=" + std::to_string(tick) + " player=" + std::to_string(player.number()) + " " + words);
        row.words[player.row()] = std::move(words);
    }
}

void OwnEventFrame(long long at, long long tick) {
    OwnRowSay &row = g_own_row;
    if (!row.read) {
        ReadOwnRow(row);
    }
    if (const char *const from = std::getenv("DC2_ROW_AUTOSAVE"); from != nullptr && tick >= std::atoll(from)) {
        PortAutosave = true;
    }
    for (OwnRowSet &set : row.sets) {
        if (set.wait >= 0 && set.tick == LocalRow::kWaiting && tick > 0 && coop::testhooks::RowWaitDue(set.wait, at)) {
            set.tick = at;
        }
        const auto    player = coop::PlayerNo::FromNumber(set.player);
        CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
        if (!set.done && at >= set.tick && body != nullptr && (set.what != "home" || !coop::HasEvent(*player))) {
            set.done = true;
            const std::string said = OwnRowDo(set, *player, *body, at);
            Say("row: own set " + set.what + " player=" + std::to_string(set.player) + " tick=" + std::to_string(at) + " " + said);
        }
    }
    SayShop(tick);
    SayBoxes(tick);
    SayTown(tick);
    SayGuards(tick);
    if (const std::string word = NameRegiMenuPtr != nullptr ? Nameregi_Target.keyword : "none"; word != row.word && !(row.word.empty() && word == "none")) {
        Say("row: own word tick=" + std::to_string(tick) + " " + word);
        row.word = word;
    }
    const coop::EventSeen place = PortLoopNo == LOOP_DUNGEON ? coop::PlaceStackNow() : coop::EventSeen{};
    const std::string     lies = "memory=" + std::to_string(place.memory) + "+" + std::to_string(place.size) + " fishing=" + std::to_string(coop::SubGameTakerNow() ? 1 : 0);
    if (coop::AnyEvent() && lies != row.place) {
        Say("row: own place tick=" + std::to_string(tick) + " " + lies);
        row.place = lies;
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto        seen = PortLoopNo == LOOP_DUNGEON ? coop::EventSeenNow(player) : std::nullopt;
        const std::string things = !seen ? std::string() : "block=" + std::to_string(seen->block) + " memory=" + std::to_string(seen->memory) + "+" + std::to_string(seen->size) +
                                                              " own=" + std::to_string(seen->own) + " elsewhere=" + std::to_string(seen->elsewhere) + " words=" + std::to_string(seen->words) +
                                                              " tables=" + std::to_string(seen->tables);
        if (!things.empty() && things != row.things[player.row()]) {
            Say("row: own things tick=" + std::to_string(tick) + " player=" + std::to_string(player.number()) + " " + things);
        }
        row.things[player.row()] = things;
        SayTalk(row, player, tick);
        SayStand(player, at);
        const std::string said = !coop::HasEvent(player) ? std::string("none")
                                                         : "event=" + std::to_string(coop::EventNumber(player)) + " thing=" + std::to_string(coop::EventThing(player)) +
                                                               " menu=" + std::to_string(coop::EventMenuNo(player)) + " floor=" + std::to_string(PortLoopNo == LOOP_EDIT ? PortTownControlMode : static_cast<int>(DngStatus.mode));
        std::string &last = row.said[player.row()];
        if (said != last && !(last.empty() && said == "none")) {
            Say("row: own event tick=" + std::to_string(tick) + " player=" + std::to_string(player.number()) + " " + said);
        }
        last = said;
        const CActionChara *body = !row.sets.empty() && PortLoopNo == LOOP_DUNGEON ? coop::BodyOf(player) : nullptr;
        if (body != nullptr) {
            const std::string asks = "free=" + std::to_string(body->menu_flag != 0) + " holds=" + std::to_string(static_cast<int>(body->hold_type)) +
                                     " landed=" + std::to_string(body->move_check.landed != 0) + " eye=" + std::to_string(coop::InEyeView(player));
            if (asks != row.asks[player.row()]) {
                Say("row: may ask " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " " + asks);
            }
            row.asks[player.row()] = asks;
        }
    }
}

// A fishing's mark as its own draw looks for it, by its name in any block (fishingobj.cpp), as the answer changes (DC2_ROW_FISH_MARK).
void SayFishMark(long long tick) {
    if (std::getenv("DC2_ROW_FISH_MARK") == nullptr || !coop::SubGameTakerNow()) {
        return;
    }
    if (const int found = mgTexManager.GetTexture("fish_juji", -1) != nullptr ? 1 : 0; found != std::exchange(g_own_row.fish_mark, found)) {
        Say("row: fish mark=" + std::to_string(found) + " tick=" + std::to_string(tick) + " loop=" + std::to_string(PortLoopNo));
    }
}

// The place's event taker and what an event's loop last read as "the player"; a player's own event (event_slot.hpp) is a line of its own,
// its player the taker.
void SayEvent(long long tick) {
    SayFishMark(tick);
    const coop::EventRunStats runs = coop::GetEventRunStats();
    const auto                sub = coop::SubGameTakerNow();
    const auto                say = [&](std::optional<coop::PlayerNo> taker) {
        char line[160];
        std::snprintf(line, sizeof line, "row: event tick=%lld taker=%d sub=%d loops=%ld as=%d slot=%d once=%d", tick, taker ? taker->number() : 0,
                      sub ? sub->number() : 0, runs.loops, runs.as, runs.slot, runs.most_once);
        Say(line);
    };
    const bool loops = runs.loops != g_row.event_loops;
    g_row.event_loops = runs.loops;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::HasEvent(player)) {
            say(player);
        }
    }
    if (const auto taker = coop::EventTakerNow(); taker || sub || (!coop::AnyEvent() && (loops || runs.most_once > 1))) {
        say(taker);
    }
}
