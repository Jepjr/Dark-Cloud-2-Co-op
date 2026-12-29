// talk_end.ipp: a town's own talk, or a floor's locked door, that is cut after something kept has changed (event_slot.cpp's, inside its namespace; the design:
// debug\notes\own-event-cut.md; s10-own-event-cut). Jep, 2026-12-26.
// DC1's answer: coop_town.cpp FeedRoomEventPad (DCO-873): where a talk's player is gone, its pad gets presses, "so retail's own script ends it".
// Here in the tick of the cut, for the body goes on it, or the script the talk runs in: the script is resumed, as each tick would, till it is over.
// What it reads meanwhile of a message (its state) and of the pad (cancel) says "read", so a message closes and a choice is "no"; a body's motion, which only
// the world's step moves, is over. Its sequences and reads go on by the event's own step after each resume, as EventLoop has it: a door's leaf stands
// where they take it, and a script waits for them (s10-floor-key-doors).

constexpr int kResumesMost = 600; // far more than the longest rest: a talk's about 45 (one message, a fade, the bag's menu), a door's about 200

// SHARED, lifetime: tick. Whether a talk is being ended now: no tick begins or ends with it on. sum: none.
bool g_talk_ends = false;

// SHARED, lifetime: tick. The save's record before a talk's tick (all but the photos' pixels and the flags): written and read inside one tick. sum: none.
std::vector<unsigned char> g_record_before;
// SHARED, lifetime: tick. Its save flags, the same. sum: none.
TalkFlags::Flags g_flags_before{};

// The record's parts, in order: around the two stores of pixels and the flags.
template <class Fn> void EachRecordPart(CSaveData &save, Fn &&fn) {
    const auto *const base = reinterpret_cast<const unsigned char *>(&save);
    CInventUserData  &photos = save.user_data.invent_data;
    std::pair<const unsigned char *, std::size_t> apart[] = {{reinterpret_cast<const unsigned char *>(&photos.photo_work), sizeof photos.photo_work},
                                                             {reinterpret_cast<const unsigned char *>(&save.bit_flag), sizeof save.bit_flag}};
    std::ranges::sort(apart);
    const unsigned char *from = base;
    for (const auto &[at, bytes] : apart) {
        fn(from, static_cast<std::size_t>(at - from));
        from = at + bytes;
    }
    fn(from, static_cast<std::size_t>(base + sizeof(CSaveData) - from));
}

TalkFlags::Flags FlagsNow() {
    TalkFlags::Flags flags{};
    std::ranges::copy(GetSaveData()->bit_flag, flags.begin());
    return flags;
}

// Around a resume of the talk's script: whether it changed anything the save keeps, by whichever of its calls. What it changed stays changed.
void RecordAside() {
    g_record_before.clear();
    if (CSaveData *const save = GetSaveData(); save != nullptr) {
        EachRecordPart(*save, [](const unsigned char *at, std::size_t bytes) { g_record_before.insert(g_record_before.end(), at, at + bytes); });
        g_flags_before = FlagsNow();
    }
}
// (Anything but a flag.)
bool ThingsChanged() {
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
bool RecordChanged() {
    return !g_record_before.empty() && (FlagsNow() != g_flags_before || ThingsChanged());
}
// The resume is over: the flags it turned are kept with the talk (scene_flags.hpp).
void NoteFlags(EventSlot &slot) {
    if (!g_record_before.empty()) {
        slot.flags.Resumed(g_flags_before, FlagsNow(), ThingsChanged());
    }
}

// The script the talk asked for does not come: what it had marked for the scene in it goes back, and the next talk asks again.
void PutFlagsBack(const EventSlot &slot) {
    for (int flag = 0; flag < SAVE_BIT_FLAG_MAX; ++flag) {
        if (slot.flags.Turned(static_cast<std::size_t>(flag))) {
            const int was = GetSaveData()->GetBitFlag(flag) != 0 ? 0 : 1;
            GetSaveData()->SetBitFlag(flag, was);
            LogLine("players: save flag %d is %d again: the scene it stands for did not come", flag, was);
        }
    }
}

// What the script asked for in this resume that no rest of a talk may do: another script, a jump, the editor, a menu but the full bag's (its items
// stay in the bag's overflow places, and the player's next main menu opens on them).
bool AsksForMore() {
    if (EdEventInfo.command_mode == EVENT_COMMAND_SUB_MODE) {
        return MenuArg.open_type != MENU_OPEN_MAIN_TOWN_ITEM_OVER && MenuArg.open_type != MENU_OPEN_MAIN_DUNGEON_ITEM_OVER;
    }
    return EdEventInfo.command_mode == EVENT_COMMAND_DOOR || (EdEventInfo.request != EVENT_REQUEST_NONE && EdEventInfo.request != EVENT_REQUEST_END);
}

// The rest of the player's event, in its pass with its slot in. What the player sees of it is put back by who called (CallEventOff). The camera its script
// gives back as it ends and the scene's fade are left as they are: in a cut from outside the event's tick they are those of whom this copy shows.
void EndByScript(PlayerNo player) {
    EventSlot &slot = SlotOf(player);
    if (PassingPlayer() != player) { // (the bag in the globals is another's)
        LogLine("players: player %d's own event with %d is not ended by its script: not in its pass", player.number(), slot.thing);
        return;
    }
    CScene     &scene = *PlaceScene();
    auto *const camera = static_cast<mgCCameraFollow *>(scene.GetCamera(scene.before_camera)); // (as _RESET_FOLLOW_CAMERA writes it)
    std::optional<mgCCameraFollow> camera_before;
    if (camera != nullptr) {
        camera_before.emplace(*camera);
    }
    const CFadeInOut fade_before = scene.fade;
    const Holds held = HoldsNow();
    int         resumes = 0;
    bool        loads = EdEventInfo.request == EVENT_REQUEST_LOAD_SCRIPT; // (it waited to load another: its rest is that one)
    bool        more = loads;
    g_talk_ends = true;
    while (!EventScript.end && !more && resumes < kResumesMost) {
        EdEventInfo.request = EVENT_REQUEST_NONE;
        EdEventInfo.command_mode = EVENT_COMMAND_RUN;
        RecordAside();
        EventScript.resume();
        NoteFlags(slot);
        ++resumes;
        if (!EventScript.end && OnFloor()) { // (a door's; a town's talk waits for none of it but in m06)
            EdEventStep();
        }
        more = AsksForMore();
        loads = EdEventInfo.request == EVENT_REQUEST_LOAD_SCRIPT;
    }
    g_talk_ends = false;
    if (loads) {
        PutFlagsBack(slot);
    }
    NoteHolds(slot, held); // (as TickTalk counts them: PutTalkBack takes off what is left)
    if (camera != nullptr) {
        *camera = *camera_before;
    }
    scene.fade = fade_before;
    LogLine("players: player %d's own %s with %d %s by its script, unseen: %d resumes", player.number(), OnFloor() ? "door" : "talk", slot.thing,
            EventScript.end ? "is ended" : more ? "asks for more and is not ended" : "goes on and on and is not ended", resumes);
}
