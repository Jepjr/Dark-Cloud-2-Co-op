// town_box.ipp: a town's chest or book, its opener's own event (event_slot.cpp's, inside its namespace; the design: debug\notes\own-event-chests.md;
// s10-own-event-town-chests). Jep, 2026-12-26.
// No script: the game's CEditEvent steps it (editevent.cpp), one object for the town, which a door has too. Here each player's is in its slot, and the
// game's object holds it for its one step, in its player's pass with its windows in; a door stays the town's own.

constexpr int kTownBox = EDIT_LOOP_EVENT_EDIT_EVENT; // the number the game asks CEditEvent by

bool IsBox(const EventSlot &slot) {
    return slot.event_no == kTownBox;
}
bool OpensChest(const EventSlot &slot) {
    return IsBox(slot) && (slot.asked.event.flag & FUNC_EVENT_TREASURE_BOX) != 0;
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
    if (box == nullptr || box->flag_no <= 0 || SwitchOn(TestSwitch::kBoxFlagLate)) {
        return;
    }
    if (CMapFlagData *const flags = GetSaveData()->GetMapFlag(PlaceScene()->GetMainMapNo()); flags != nullptr) {
        flags->SetFlag(box->flag_no, 1);
    }
    if (box->func_point != nullptr) {
        box->func_point->enable = 0;
    }
}

// The game's step of it, and what the town's loop does as it ends.
void StepBox(EventSlot &slot) {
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
void PutBoxBack(const EventSlot &slot) {
    CScene &scene = *PlaceScene();
    CMap   *map = scene.GetMap(scene.active_map);
    if (!OpensChest(slot) || map == nullptr || SwitchOn(TestSwitch::kBoxCutStays)) {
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
