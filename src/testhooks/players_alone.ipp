// players_alone.ipp: the setups of a copy that plays alone, nobody seated and no session (part of players_row.cpp, included in place: no unit
// of its own). Jep, 2026-12-28. With DC2_ROW_ALONE=1 the game's one player is put where a seated one is by the same setups, so a way to
// another place is timed alike in single player and with a friend (debug\test\measure\loads.py): DC2_ROW_STORY, DC2_ROW_PLACE_EXIT, DC2_ROW_AUTOSAVE.
// DC2_ROW_AUTOSAVE=<tick>: the game's autosave is on from that tick, alone or linked (without a window it is off).
void AutosaveOn(long long row_tick) {
    if (const char *const from = std::getenv("DC2_ROW_AUTOSAVE"); from != nullptr && row_tick > 0 && row_tick >= std::atoll(from)) {
        PortAutosave = true;
    }
}

void AloneSetups(long long row_tick) {
    static const bool on = std::getenv("DC2_ROW_ALONE") != nullptr && std::getenv("DC2_LINK_ROW") == nullptr;
    if (!on || row_tick <= 0) {
        return;
    }
    for (LocalRow::Setup &setup : g_row.story) {
        if (!setup.done && row_tick >= setup.tick) {
            setup.done = true;
            GetSaveData()->SetBitFlag(setup.player, static_cast<int>(setup.value));
        }
    }
    const coop::Place place = coop::CurrentPlace();
    for (LocalRow::Setup &setup : g_row.exits) {
        if (!setup.done && row_tick >= setup.tick && place != coop::Place::kNone) {
            place == coop::Place::kTown ? PlaceAtTownExit(setup, row_tick) : PlaceAtExit(setup, row_tick);
        }
    }
}
