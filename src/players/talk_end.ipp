// talk_end.ipp: a town's own talk that is cut after its script changed something kept (event_slot.cpp's, inside its namespace; the design:
// debug\notes\own-event-cut.md; s10-own-event-cut). Jep, 2026-12-26.
// DC1's answer: coop_town.cpp FeedRoomEventPad (DCO-873): where a talk's player is gone, its pad gets presses, "so retail's own script ends it".
// Here in the tick of the cut, for the body goes on it, or the script the talk runs in: the script is resumed, as each tick would, till it is over.
// What it reads meanwhile of a message (its state) and of the pad (cancel) says "read", so a message closes and a choice is "no".

constexpr int kResumesMost = 600; // far more than the longest rest of a talk (about 45: one message, a fade, the bag's menu)

// SHARED, lifetime: tick. Whether a talk is being ended now: no tick begins or ends with it on. sum: none.
bool g_talk_ends = false;

// SHARED, lifetime: tick. The save's record before a talk's tick (all but the photos' pixels): written and read inside one tick. sum: none.
std::vector<unsigned char> g_record_before;

// The record's parts, in order: around the two stores of pixels.
template <class Fn> void EachRecordPart(CSaveData &save, Fn &&fn) {
    const auto *const base = reinterpret_cast<const unsigned char *>(&save);
    const auto        at = [base](const void *place) { return static_cast<std::size_t>(static_cast<const unsigned char *>(place) - base); };
    CInventUserData  &photos = save.user_data.invent_data;
    const std::size_t pixels = at(&photos.photo_work);
    fn(base, pixels);
    fn(base + pixels + sizeof photos.photo_work, sizeof(CSaveData) - pixels - sizeof photos.photo_work);
}

// Around a tick of the talk's script: whether it changed anything the save keeps, by whichever of its calls. What it changed stays changed.
void RecordAside() {
    g_record_before.clear();
    if (CSaveData *const save = GetSaveData(); save != nullptr) {
        EachRecordPart(*save, [](const unsigned char *at, std::size_t bytes) { g_record_before.insert(g_record_before.end(), at, at + bytes); });
    }
}
bool RecordChanged() {
    CSaveData *const save = GetSaveData();
    std::size_t      from = 0;
    bool             changed = false;
    if (save != nullptr && !g_record_before.empty()) {
        EachRecordPart(*save, [&](const unsigned char *at, std::size_t bytes) {
            changed = changed || std::memcmp(g_record_before.data() + from, at, bytes) != 0;
            from += bytes;
        });
    }
    return changed;
}

// What the script asked for in this resume that no rest of a talk may do: another script, a jump, the editor, a menu but the full bag's (its items
// stay in the bag's overflow places, and the player's next main menu opens on them).
bool AsksForMore() {
    if (EdEventInfo.command_mode == EVENT_COMMAND_SUB_MODE) {
        return MenuArg.open_type != MENU_OPEN_MAIN_TOWN_ITEM_OVER && MenuArg.open_type != MENU_OPEN_MAIN_DUNGEON_ITEM_OVER;
    }
    return EdEventInfo.command_mode == EVENT_COMMAND_DOOR || (EdEventInfo.request != EVENT_REQUEST_NONE && EdEventInfo.request != EVENT_REQUEST_END);
}

// The rest of the player's talk, in its pass with its slot in. What the player sees of it is put back by who called (CallEventOff).
void EndTalkByScript(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    if (PassingPlayer() != player) { // (the bag in the globals is another's)
        LogLine("players: player %d's own talk with %d is not ended by its script: not in its pass", player.number(), slot.thing);
        return;
    }
    const auto stays = [&slot] {
        const CVillagerData *const villager = VillagerOf(slot);
        return villager != nullptr ? static_cast<int>(villager->stay) : 0;
    };
    const int stay = stays();
    int       resumes = 0;
    bool      loads = EdEventInfo.request == EVENT_REQUEST_LOAD_SCRIPT; // (it waited to load another: its rest is that one)
    bool      more = loads;
    g_talk_ends = true;
    while (!EventScript.end && !more && resumes < kResumesMost) {
        EdEventInfo.request = EVENT_REQUEST_NONE;
        EdEventInfo.command_mode = EVENT_COMMAND_RUN;
        EventScript.resume();
        ++resumes;
        more = AsksForMore();
        loads = EdEventInfo.request == EVENT_REQUEST_LOAD_SCRIPT;
    }
    g_talk_ends = false;
    if (loads && !slot.told) {
        GetSaveData()->SetBitFlag(kCameraFlag, 0); // (the scene it stands for is in the script that does not come: the next talk asks again)
    }
    slot.holds += stays() - stay; // (as TickTalk counts them: PutTalkBack takes off what is left)
    LogLine("players: player %d's own talk with %d %s by its script, unseen: %d resumes", player.number(), slot.thing,
            EventScript.end ? "is ended" : more ? "asks for more and is not ended" : "goes on and on and is not ended", resumes);
}
