// town_box.ipp: a town's chest or book, or a house's window, its opener's own event (event_slot.cpp's, inside its namespace; the design: debug\notes\own-event-chests.md;
// s10-own-event-town-chests). Jep, 2026-12-26.
// No script: the game's CEditEvent steps it (editevent.cpp), one object for the town, which a door has too. Here each player's is in its slot, and the
// game's object holds it for its one step, in its player's pass with its windows in; a door stays the town's own.
// A house's window (house-window-own) is the first half of that door's event: the game's step asks its menu, which is its player's own (TalkAsksMenu),
// and goes on at its answer. Who picks Enter goes to the door, and the door is the town's: the event is handed to it there, as if asked at it (HouseEntered).

bool IsBox(const EventSlot &slot) {
    return slot.event_no == kTownBox;
}
bool OpensChest(const EventSlot &slot) {
    return IsBox(slot) && (slot.asked.event.flag & FUNC_EVENT_TREASURE_BOX) != 0;
}

// Whether the press found a house's window that can be its player's own. (A door with a number in arg3 calls that script as it starts, editloop.cpp
// EditStep's kEventDataCallFlag, which is the door's own flag: the town's.)
bool AsksHouse(const CSceneEventData &asked) {
    constexpr int kDoor = FUNC_EVENT_DOOR | FUNC_EVENT_ED_DOOR;
    return (asked.event.flag & kDoor) == kDoor && (asked.event.flag & (FUNC_EVENT_TREASURE_BOX | FUNC_EVENT_BOOK)) == 0 &&
           asked.event.arg3 <= 0 && house::PartAt(asked.map_event.parts_no) != nullptr;
}

// Whether the house still stands where it stood: a builder may take it up under an open window. (Its place without its ground's height: in Balance Valley
// a ground sinks and rises by what is built on it and on the one opposite, and every house on it goes along: CEditMap::GroundBalance.)
bool HouseStands(const EventSlot &slot) {
    float             at[4]{};
    CEditParts *const part = house::PartAt(slot.thing);
    if (part != nullptr) {
        part->GetLocalPos(at);
    }
    return part != nullptr && std::equal(at, at + 3, slot.stone[0]);
}

const char *KindOf(const EventSlot &slot) {
    return IsHouse(slot) ? "house window" : IsBox(slot) ? "chest or book" : "talk";
}

// Its first tick (EditStep's start of it); the slot's mode holds its player still, as a talk's does.
void StartBox(EventSlot &slot) {
    slot.box.Reset();
    std::swap(EditEvent, slot.box);
    if (EditEvent.StartEvent(&slot.asked) != 0) {
        PortTownControlMode = EDIT_CONTROL_EVENT;
    }
    std::swap(EditEvent, slot.box);
}

CMapTreasureBox *ChestOf(int number) {
    CScene &scene = *PlaceScene();
    CMap   *map = scene.GetMap(scene.active_map);
    return map != nullptr ? map->GetTrBox(number) : nullptr;
}

// Whether that chest is there to open: shown, and not taken by the save (a friend's word sets the flag alone).
bool ChestStands(int number) {
    const CMapTreasureBox *const box = ChestOf(number);
    CMapFlagData *const          flags = GetSaveData()->GetMapFlag(PlaceScene()->GetMainMapNo());
    return box != nullptr && box->active != 0 && (box->flag_no <= 0 || flags == nullptr || flags->GetFlag(box->flag_no) == 0);
}

// It has given its item: taken, in the same step (DC1's coop_town.cpp PartnerOpenBox). The game sets its flag as its words close: they may stand for
// minutes now while the others play, and a save made meanwhile would hold the item and the chest.
void ChestGiven(int number) {
    const CMapTreasureBox *const box = ChestOf(number);
    if (box == nullptr || box->flag_no <= 0) {
        return;
    }
    if (CMapFlagData *const flags = GetSaveData()->GetMapFlag(PlaceScene()->GetMainMapNo()); flags != nullptr) {
        flags->SetFlag(box->flag_no, 1);
    }
    if (box->func_point != nullptr) {
        box->func_point->enable = 0;
    }
}

// The game's step of a house's window. While the town has an event of its own, or one asked, the window's end waits: the door is the town's one, and what
// a move changed in the town (EditAnalyzeChanged) is told by an event of the town's.
void StepHouse(PlayerNo player, EventSlot &slot) {
    LoopValues &world = g_event_in.world;
    const bool  opens = slot.box.step == EDIT_HOUSE_DOOR_STEP_OPEN_MENU && slot.box.type == EDIT_EVENT_TYPE_HOUSE_DOOR;
    if (!opens && (world.event_run != 0 || EditEvent.state == EDIT_EVENT_STATE_RUNNING)) {
        return;
    }
    CScene   &scene = *PlaceScene();
    const int asked = std::exchange(scene.event_run, 0);
    const int left = std::exchange(MenuArg.end_code, slot.end_code); // (this copy's menu argument is its own: what the window ended with is in the slot)
    std::swap(EditEvent, slot.box);
    const int result = EditEvent.Step(&scene);
    std::swap(EditEvent, slot.box);
    MenuArg.end_code = left;
    if (result == EDIT_EVENT_RESULT_MENU) {
        TalkAsksMenu(player);
    } else if (slot.box.type == EDIT_EVENT_TYPE_DOOR) {
        EditEvent = slot.box; // (its player picked Enter)
        slot.box.Reset();
        HouseEntered(player);
        PortTownControlMode = WalkMode();
    } else if (result != EDIT_EVENT_RESULT_CONTINUE) {
        EditDataSave();
        slot.box.Reset();
        PortTownControlMode = WalkMode();
        HouseWindowTold(player);
        if (scene.event_run != 0) { // (the town's, from the next step on)
            world.event_run = scene.event_run;
            world.event_no = scene.event_no;
            TownAsksFor(player);
        }
    }
    scene.event_run = asked;
}

// The game's step of it, and what the town's loop does as it ends.
void StepBox(PlayerNo player, EventSlot &slot) {
    if (IsHouse(slot)) {
        StepHouse(player, slot);
        return;
    }
    std::swap(EditEvent, slot.box);
    const int result = EditEvent.Step(PlaceScene());
    if (OpensChest(slot) && !slot.kept && RecordChanged()) { // (never by the step's number: a full bag has words of its own, and nothing given)
        slot.kept = true;
        ChestGiven(slot.thing);
    }
    if (result != EDIT_EVENT_RESULT_CONTINUE) {
        EditDataSave();
        EditEvent.Reset();
        PortTownControlMode = WalkMode();
    }
    std::swap(EditEvent, slot.box);
}

// Cut before its end: a chest that has given its item goes at once (else as its words close), and one that has not is shut again.
void PutBoxBack(PlayerNo player, const EventSlot &slot) {
    if (IsHouse(slot)) {
        if (HouseWindowOpen(player)) {
            HouseWindowCut(player);
        }
        return;
    }
    CScene &scene = *PlaceScene();
    CMap   *map = scene.GetMap(scene.active_map);
    if (!OpensChest(slot) || map == nullptr) {
        return;
    }
    if (slot.kept) {
        map->DeleteTrBox(slot.thing, GetSaveData()->GetMapFlag(scene.GetMainMapNo()));
        return;
    }
    const CMapTreasureBox *const box = ChestOf(slot.thing);
    mgCFrame *const              lid = box != nullptr && box->CObjectFrame::frame != nullptr ? box->CObjectFrame::frame->SearchFrame("top") : nullptr;
    if (lid != nullptr) {
        lid->SetRotation(0.0f, 0.0f, 0.0f);
    }
}
