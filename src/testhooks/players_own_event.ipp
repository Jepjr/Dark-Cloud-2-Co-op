// players_own_event.ipp: the own events' rows (part of players_row.cpp, included in place: no unit of its own; debug\test\tests\
// test_own_event.py; s10-own-event). Jep, 2026-12-23.
// Every running slot, as it changes: "row: own event tick=<t> player=<n> event=<number> thing=<chest or monster, -1 none> menu=<the menu it
// waits for, 0 none> floor=<the floor's own mode>", and "row: own event tick=<t> player=<n> none" once it is over.
// Beside it, as it changes: "row: own things tick=<t> player=<n> block=<first> memory=<from>+<size> own=<pictures> elsewhere=<pictures> words=<open words>
// tables=<message tables not this copy's>"
// (event_slot.hpp EventSeen), and "row: own place tick=<t> memory=<from>+<size> fishing=<0/1>": the place's own stack 5.
// With DC2_ROW_OWN, as it changes, what of a body the game's check for a floor's event looks at first (dng_main.cpp IsEventRun): "row: may ask <n> tick=<t>
// free=<its program lets it> holds=<what it carries> landed=<0/1> eye=<0/1>".
// DC2_ROW_OWN=<tick>:<player>:<what>;...   (or a wait in the tick's place, script_reads.cpp) on every copy alike, each said "row: own set <what> player=<n> tick=<t> ...":
//   talk    the player stands by the nearest live monster that is no boss, which has words (the game's own talk check answers a monster form
//           alone; its debug switch, monster_talk, lets a hero ask it): the row's press starts the talk
//   stone   the player stands by the floor's geostone (made here on a floor that has none)
//   chest   the player stands by the chest DC2_ROW_PLACE_CHEST last stood somebody by
//   lock    that chest is locked, no trap on it
//   force   that chest is locked and trapped (the trap that takes life)
//   mimic   that chest hides a mimic: the monster it holds is the nearest live one's kind
//   flags   nothing: that chest's lock, trap and mimic bits, said
//   kill    the monster the player's own event talks to has no life left, as another's last blow leaves it
//   fade    its screen is faded out to black as the bag-full menu's script does before that menu ("row: own fade left" says it)
//   clear   the floor's monsters are gone, and the mimics but that chest's: the next look of the game finds the floor cleared (event 1500, everyone's)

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
    std::string            said[coop::kMaxPlayers], asks[coop::kMaxPlayers], things[coop::kMaxPlayers], place;
    int                    fish_mark = -1;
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

std::string OwnRowDo(const OwnRowSet &set, coop::PlayerNo player, CActionChara &body) {
    if (set.what == "talk") {
        return StandByMonster(body);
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

void OwnEventFrame(long long at, long long tick) {
    OwnRowSay &row = g_own_row;
    if (!row.read) {
        ReadOwnRow(row);
    }
    for (OwnRowSet &set : row.sets) {
        if (set.wait >= 0 && set.tick == LocalRow::kWaiting && tick > 0 && coop::testhooks::RowWaitDue(set.wait, at)) {
            set.tick = at;
        }
        const auto    player = coop::PlayerNo::FromNumber(set.player);
        CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
        if (!set.done && at >= set.tick && body != nullptr) {
            set.done = true;
            const std::string said = OwnRowDo(set, *player, *body);
            Say("row: own set " + set.what + " player=" + std::to_string(set.player) + " tick=" + std::to_string(at) + " " + said);
        }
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
        const std::string said = !coop::HasEvent(player) ? std::string("none")
                                                         : "event=" + std::to_string(coop::EventNumber(player)) + " thing=" + std::to_string(coop::EventThing(player)) +
                                                               " menu=" + std::to_string(coop::EventMenuNo(player)) + " floor=" + std::to_string(DngStatus.mode);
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
