// players_room.ipp: what one event takes of the place's own room (part of players_row.cpp, included in place: no unit of its own;
// debug\test\measure\event_room.py; s10-own-event landing 0: does a slot for each player fit?). Jep, 2026-12-23. DC2_EVENT_ROOM unset: nothing here runs.
//   DC2_EVENT_ROOM=<none|chest|clown|talk>:<tick>   each frame's end, as it changes: "row: event room tick=<t> event=<the place's mode is an event's> mode=<the
//        floor's> stacks=<1..8: used/size in quadwords> main=<used>/<size> tex=<used>/<size> links=<used>/<size> blocks=<texture blocks in use, as
//        ranges>/<all> chars=<scene characters 8 to 23 in use>"
//   chest, clown (a floor): at <tick> player 1 is stood by the nearest shut chest (clown: it is made the clown's, of the two items it has),
//        ten ticks later its event is asked as player 1's. talk: the first live monster's words, asked the same way.
//        "row: event room asked <what> tick=<t> ..." or "row: event room none <why>".

constexpr int kFirstStack = 1, kLastStack = 8;      // CScene's (dng_main.cpp:778-786, editloop.cpp:842-850)
constexpr int kFirstEventChar = 8, kLastEventChar = 23; // what an event loads (dng_main.cpp:467)
constexpr int kChestLocked = 2, kChestTrap = 4, kChestClown = 128, kChestMap = 512; // treasure_box.luau's bits

// LOCAL, lifetime: process. The measurement's own bookkeeping.
struct EventRoom {
    bool        read = false;
    std::string what;
    long long   at = 0;
    bool        placed = false, asked = false;
    std::string said;
};
EventRoom g_event_room;

std::string Of(long long used, long long size) {
    return std::to_string(used) + "/" + std::to_string(size);
}

std::string Blocks() {
    std::string text;
    for (int i = 0; i < mgTexManager.block_max; ++i) {
        const auto used = [](int block) {
            return block < mgTexManager.block_max && (mgTexManager.blocks[block].texture != nullptr || mgTexManager.blocks[block].anime != nullptr);
        };
        if (!used(i)) {
            continue;
        }
        const int first = i;
        while (used(i + 1)) {
            ++i;
        }
        text += (text.empty() ? "" : ",") + std::to_string(first) + (i > first ? "-" + std::to_string(i) : "");
    }
    return text + "/" + std::to_string(mgTexManager.block_max);
}

std::string RoomNow(CScene &scene) {
    std::string stacks, chars;
    for (int i = kFirstStack; i <= kLastStack; ++i) {
        const mgCMemory *stack = scene.GetStack(i);
        stacks += (i > kFirstStack ? "," : "") + (stack != nullptr ? Of(stack->stack_used, stack->stack_size) : std::string("-"));
    }
    for (int i = kFirstEventChar; i <= kLastEventChar; ++i) {
        if (scene.IsActive(SCENE_DATA_CHARA, i)) {
            chars += (chars.empty() ? "" : ",") + std::to_string(i);
        }
    }
    const mgCMemory &main = *GetMainStack();
    const bool runs = PortLoopNo == LOOP_DUNGEON ? DngStatus.mode == DNG_STATUS_EVENT : PortLoopNo == LOOP_EDIT && PortTownControlMode == EDIT_CONTROL_EVENT;
    return "event=" + std::to_string(runs ? 1 : 0) + " mode=" + std::to_string(DngStatus.mode) + " stacks=" + stacks + " main=" +
           Of(main.stack_used, main.stack_size) + " tex=" + Of(mgTexManager.texture_num, mgTexManager.texture_max) + " links=" +
           Of(mgTexManager.hash_num, mgTexManager.hash_max) + " blocks=" + Blocks() + " chars=" + (chars.empty() ? "-" : chars);
}

int NearestChest(const float (&from)[4], float (&at)[4]) {
    int   found = -1;
    float nearest = 1e30f;
    for (int i = 0; TreasureBoxMan != nullptr && i < TREASURE_BOX_MAX; ++i) {
        CTreasureBox &box = TreasureBoxMan->box[i];
        float         pos[4]{};
        box.GetPosition(pos);
        const float away = (pos[0] - from[0]) * (pos[0] - from[0]) + (pos[2] - from[2]) * (pos[2] - from[2]);
        if (box.state == TREASURE_BOX_STATE_UNOPENED && (box.flags & (TREASURE_BOX_FLAG_MIMIC | kChestMap)) == 0 && box.item[0] > 0 && away < nearest) {
            nearest = away;
            found = i;
            std::copy(std::begin(pos), std::end(pos), std::begin(at));
        }
    }
    return found;
}

void Ask(EventRoom &room, long long tick) {
    const auto    player = *coop::PlayerNo::FromNumber(1);
    CActionChara *body = coop::BodyOf(player);
    const auto    say = [&](const std::string &text) { Say("row: event room " + text); };
    if (PortLoopNo != LOOP_DUNGEON || body == nullptr) {
        room.placed = room.asked = true;
        say("none: no floor or no body");
        return;
    }
    if (room.what == "talk") {
        room.placed = room.asked = true;
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            if (CActiveMonster *monster = ActiveMonster->GetActiveMonster(i); monster != nullptr) {
                EdEventInfo.monster_talk[0] = i + DNG_CHARA_SLOT_MONSTER; // (as dng_main.cpp's check of a press by a monster)
                EdEventInfo.monster_talk[1] = monster->monster_id;
                EdEventInfo.monster_talk[2] = monster->locate_param >= 0 ? monster->locate_param : 0;
                coop::AskFloorEvent(player, DNG_EVENT_MONSTER_TALK);
                say("asked talk tick=" + std::to_string(tick) + " monster=" + std::to_string(monster->monster_id) + " words=" + std::to_string(EdEventInfo.monster_talk[2]));
                return;
            }
        }
        say("none: no monster");
        return;
    }
    if (!room.placed) {
        room.placed = true;
        float from[4]{}, at[4]{};
        body->GetPosition(from);
        const int box = NearestChest(from, at);
        if (box < 0) {
            room.asked = true;
            say("none: no chest");
            return;
        }
        CTreasureBox &chest = TreasureBoxMan->box[box];
        chest.flags &= ~(kChestLocked | kChestTrap | kChestClown);
        if (room.what == "clown") {
            chest.flags |= kChestClown;
            chest.item[1] = chest.item[1] > 0 ? chest.item[1] : chest.item[0];
            chest.num[1] = chest.num[1] > 0 ? chest.num[1] : chest.num[0];
        }
        body->SetPosition(at[0] + 15.0f, at[1], at[2]);
        say("placed box=" + std::to_string(box) + " item=" + std::to_string(chest.item[0]) + " flags=" + std::to_string(chest.flags));
        return;
    }
    if (tick >= room.at + 10) {
        room.asked = true;
        coop::AskFloorEvent(player, DNG_EVENT_TREASURE_BOX);
        say("asked " + room.what + " tick=" + std::to_string(tick));
    }
}

void EventRoomFrame(long long tick) {
    EventRoom &room = g_event_room;
    if (!room.read) {
        room.read = true;
        if (const char *set = std::getenv("DC2_EVENT_ROOM"); set != nullptr) {
            const std::string text = set;
            const std::size_t colon = text.find(':');
            room.what = text.substr(0, colon);
            room.at = colon == std::string::npos ? 0 : std::atoll(text.c_str() + colon + 1);
        }
    }
    CScene *const scene = GetMainScene();
    if (room.what.empty() || scene == nullptr || mgTexManager.blocks == nullptr) {
        return;
    }
    if (!room.asked && tick >= room.at && room.what != "none") {
        Ask(room, tick);
    }
    if (std::string now = RoomNow(*scene); now != room.said) {
        Say("row: event room tick=" + std::to_string(tick) + " " + now);
        room.said = std::move(now);
    }
}
