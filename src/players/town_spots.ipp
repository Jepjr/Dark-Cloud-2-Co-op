// town_spots.ipp: the spots of a town that are their player's own event (event_slot.cpp's, inside its namespace; the design: debug\notes\own-event-chests.md;
// s10-own-event-town-chests). Jep, 2026-12-26.
// A number means another thing in each map, so both are named. Here is only what loads nothing, goes nowhere, opens no menu but the full bag's and plays
// no scene (the selftest town_spots reads each in every language). Any other spot is the town's event, everyone's, as before: so are the pick-ups of s17 (510)
// and s42 (520, 521), whose only word that they were taken is their point of the map, and no flag of the save.

struct TownSpot {
    const char *map;
    int         number;
};
constexpr TownSpot kTownSpots[] = {
    {"f01", 401},    // Jurak
    {"f01", 402},    // the egg
    {"m01", 401},    // the train, with no leave to go
    {"m01", 550},    // the two guards of the gate
    {"m06", 520},    // City Hall's shut door
    {"g02i02", 550}, // Lin
    {"g02i02", 551}, // Shirooza
    {"s01", 601},    // the dangerous path
    {"s05", 553},    // the Holy One's follower
    {"s05", 561},    // the fisherman with the bait
    {"s42", 510},    // the one at work
    {"s42", 550},    // the book
    {"i04h01", 400}, // Girard's house: a pick-up, once by a flag of the save set in the tick of the gift
};

bool IsTownSpot(int number) {
    CScene     &scene = *PlaceScene();
    const char *map = scene.GetMapName(scene.active_map);
    return map != nullptr && std::ranges::any_of(kTownSpots, [map, number](const TownSpot &spot) { return spot.number == number && std::strcmp(spot.map, map) == 0; });
}

// Asked by a press, it is one player's at a time, as a villager is. Walked into it bars the way (the guards put who comes back), so it takes each who comes.
bool SpotPressed(const CSceneEventData &asked) {
    return (asked.event.flag & (FUNC_EVENT_ACTION | FUNC_EVENT_ITEM)) != 0 || SwitchOn(TestSwitch::kSpotAsksOne);
}

// How often each villager is held still: a slot counts what its own script adds, for another player's may hold the same one.
using Holds = std::array<std::int8_t, kVillagers>;

Holds HoldsNow() {
    CVillagerMngr &villagers = PlaceScene()->villager_mngr;
    Holds          holds{};
    for (int at = 0; !OnFloor() && at < std::min(villagers.data_num, kVillagers); ++at) {
        holds[static_cast<std::size_t>(at)] = static_cast<std::int8_t>(villagers.data[at].stay);
    }
    return holds;
}

void NoteHolds(EventSlot &slot, const Holds &before) {
    const Holds now = HoldsNow();
    for (std::size_t at = 0; at < now.size(); ++at) {
        slot.holds[at] = static_cast<std::int8_t>(slot.holds[at] + now[at] - before[at]);
    }
}

// A talk or a spot that ends before its script's end: whom its script holds is let go.
void LetVillagersGo(EventSlot &slot) {
    CVillagerMngr &villagers = PlaceScene()->villager_mngr;
    for (int at = 0; at < std::min(villagers.data_num, kVillagers); ++at) {
        const int held = std::exchange(slot.holds[static_cast<std::size_t>(at)], std::int8_t{0});
        if (held == 0) {
            continue;
        }
        CVillagerData &villager = villagers.data[at];
        villager.stay = static_cast<decltype(villager.stay)>(std::max(villager.stay - held, 0));
        if (villager.stay == 0 && villager.place != nullptr) { // (another who speaks to it holds it still)
            villager.req_motion = villager.place->motion; // (StepVillager sets it and puts the villager where it stood)
        }
        if (SwitchOn(TestSwitch::kSpotHoldsOne)) {
            break;
        }
    }
}
