// players_door.ipp: a floor's locked door in a row (part of players_row.cpp, included in place before players_own_event.ipp, whose DC2_ROW_OWN "door" it is;
// debug\test\tests\test_floor_door.py; coop-floor-doors). Jep, 2026-12-28.
//   door    the player stands at the floor's locked door (map event 348), at its point, with one of its key in the bag if the bag has none; from then on, as it
//           changes: "row: own door tick=<t> part=<the map's piece, as an event's thing> point=<its point on> tile=<the small map's> keys=<of its key, the
//           world's> at=<the players a press would find that door for, "-" none> open=<the floor's first gate is open>"
//   gate    the same at the floor's first exit gate (map event 300) with that floor's gate key (coop-floor-gates)

struct DoorRow {
    int         part = -1; // the map's piece
    bool        gate = false; // it is the exit gate, not the locked door
    std::string said;
};
// LOCAL, lifetime: process. The rows' own bookkeeping.
DoorRow g_door_row;

// The floor's locked door: the piece of the map with the point the scripts switch off as they open it ("key"; the fifth dungeon's is "door01").
constexpr int kLockedDoor = 348, kFirstGate = 300;
CFuncPoint *LockedDoor(CMapParts &part) {
    if (g_door_row.gate) {
        return EventPoint(part.func_point_mngr, kFirstGate);
    }
    CFuncPoint *const point = part.func_point_mngr.Search(const_cast<char *>("key"));
    return point != nullptr && (point->event.point_no == kLockedDoor || point->event.event_no == kLockedDoor) ? point : nullptr;
}
CMap *FloorMap() {
    return DngMainScene != nullptr ? DngMainScene->GetMap(DngMainScene->active_map) : nullptr;
}
int DoorKey() {
    const auto &save = GetSaveData()->save_dungeon;
    const int   floor = save.floor_id[save.stage_id];
    return g_door_row.gate ? GetGateKeyIndex(save.stage_id, floor) : GetKeyDoorIndex(save.stage_id, floor);
}
std::string StandAtDoor(CActionChara &body, bool gate) {
    g_door_row.gate = gate;
    CMap *const map = FloorMap();
    for (int i = 0; map != nullptr && i < map->place_parts_max; ++i) {
        CMapParts        &part = map->place_parts[i];
        CFuncPoint *const point = part.name[0] != 0 ? LockedDoor(part) : nullptr;
        if (point == nullptr) {
            continue;
        }
        sceVu0FMATRIX to_world;
        float         stand[4]{point->position[0], point->position[1], point->position[2], 1.0f};
        part.GetLWMatrix(to_world);
        sceVu0ApplyMatrix(stand, to_world, stand);
        // Who comes second stands a little apart, or the two bodies push each other away: a third of the point's reach, along the shorter of its level axes.
        sceVu0FMATRIX reach;
        point->frame.SetReference(&part.frame);
        point->frame.GetLWMatrix(reach);
        point->frame.DeleteReference();
        const auto   length = [&reach](int row) { return std::hypot(reach[row][0], reach[row][1], reach[row][2]); };
        const float *aside = length(0) < length(2) ? reach[0] : reach[2];
        for (coop::PlayerNo player : coop::AllPlayers()) {
            float at[4]{};
            if (CActionChara *const there = coop::BodyOf(player); there != nullptr && there != &body) {
                there->GetPosition(at);
                if (std::hypot(at[0] - stand[0], at[2] - stand[2]) < 1.0f) {
                    stand[0] += aside[0] / 3.0f;
                    stand[2] += aside[2] / 3.0f;
                    break;
                }
            }
        }
        body.SetPosition(stand[0], stand[1], stand[2]);
        if (g_door_row.part < 0 && coop::keys::CountOf(DoorKey()) <= 0) { // (once: who stands here after the door is open gets no second key)
            GetUserDataMan()->GetItem(DoorKey(), 1);
        }
        g_door_row.part = i;
        return "part=" + std::to_string(i) + " key=" + std::to_string(DoorKey());
    }
    return "nowhere (no locked door on this floor)";
}
void SayDoor(long long tick) {
    CMap *const map = FloorMap();
    if (g_door_row.part < 0 || PortLoopNo != LOOP_DUNGEON || map == nullptr || g_door_row.part >= map->place_parts_max) {
        return;
    }
    CMapParts        &part = map->place_parts[g_door_row.part];
    CFuncPoint *const point = LockedDoor(part);
    std::string at; // (whom the game's own check of a press finds at this door; none once it is open)
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (CActionChara *const body = coop::BodyOf(player); body != nullptr) {
            float stands[4]{};
            body->GetPosition(stands);
            at += map->GetEvent(stands, MAP_EVENT_CHECK_ACTION, nullptr) == point && point != nullptr ? std::to_string(player.number()) : "";
        }
    }
    const std::string said = "part=" + std::to_string(g_door_row.part) + " point=" + std::to_string(point != nullptr ? point->enable : -1) + " tile=" +
                             std::to_string(part.minimap_tile) + " keys=" + std::to_string(coop::keys::CountOf(DoorKey())) + " at=" + (at.empty() ? "-" : at) +
                             " open=" + (GetLocalFlag(0) != 0 ? "1" : "0");
    if (said != g_door_row.said) {
        Say("row: own door tick=" + std::to_string(tick) + " " + said);
        g_door_row.said = said;
    }
}

// A town's door (test_yes_takes_you.py). DC2_ROW_DOOR: the player stands at the place's own door to that map (-1: a house's way out).
void PlaceAtDoor(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    CMap         *maps[8]{};
    const int     count = scene != nullptr ? scene->GetActiveMap(maps, 8) : 0; // (a town's sub maps too, as its own door check looks)
    const char   *target = setup.value < 0 ? "exit" : GetMapName(static_cast<int>(setup.value), nullptr);
    if (body == nullptr || count <= 0 || target == nullptr) {
        Say("row: door nowhere (no body, no place or no such map)");
        return;
    }
    const auto at_door = [&](CFuncPoint &point, CMapParts *part) {
        float stand[4]{point.position[0], point.position[1], point.position[2], 1.0f};
        if (part != nullptr) {
            sceVu0FMATRIX to_world;
            part->GetLWMatrix(to_world);
            sceVu0ApplyMatrix(stand, to_world, stand);
        }
        const bool it = std::strcmp(point.event.target, target) == 0;
        char       line[200];
        std::snprintf(line, sizeof line, "row: door %s=%s map=%d at %.1f %.1f %.1f event=%d flags=%x player %d tick=%lld", it ? "target" : "seen", point.event.target,
                      SearchMapNo(point.event.target), stand[0], stand[1], stand[2], point.event.point_no, static_cast<unsigned>(point.event.flag), setup.player, tick);
        Say(line);
        if (it) {
            body->SetPosition(stand[0], stand[1], stand[2]);
        }
        return it;
    };
    const auto among = [&](CFuncPointMngr &points, CMapParts *part) {
        points.GetStart(FUNC_POINT_EVENT);
        while (CFuncPoint *point = points.Get()) {
            if ((point->event.flag & FUNC_EVENT_DOOR) != 0 && at_door(*point, part)) {
                return true;
            }
        }
        return false;
    };
    for (int no = 0; no < count; ++no) {
        CMap *const map = maps[no];
        if (among(map->func_point, nullptr)) {
            return;
        }
        for (int i = 0; i < map->place_parts_max; ++i) {
            if (map->place_parts[i].name[0] != 0 && among(map->place_parts[i].func_point_mngr, &map->place_parts[i])) {
                return;
            }
        }
    }
    Say(std::string("row: door nowhere (none here leads to ") + target + ")");
}
