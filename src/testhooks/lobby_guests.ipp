// lobby_guests.ipp: a part of lobby_row.cpp, included in place: the players nobody plays, for the lobby's pictures. Jep.
// DC2_LOBBY_GUESTS: one step. Past RoomSeats too, which the room itself never seats: the lobby is drawn for kMaxPlayers.
void GuestStep() {
    std::error_code gone;
    if (g_lobby_row.guests.empty() || coop::lobby::Room().role != coop::lobby::RoomRole::kHost || !std::filesystem::remove(g_lobby_row.guest_file, gone)) {
        return;
    }
    const std::size_t comma = std::min(g_lobby_row.guests.find(','), g_lobby_row.guests.size());
    std::string       name = g_lobby_row.guests.substr(0, comma);
    g_lobby_row.guests.erase(0, comma + 1);
    const char does = name.empty() ? ' ' : name.back();
    if (does == '!' || does == '-') {
        name.pop_back();
    }
    auto &seats = const_cast<coop::session::LobbyRoom &>(coop::lobby::Room().room).seats; // (a row's own hand in the room)
    auto  seat = std::find_if(seats.begin(), seats.end(), [&](const coop::session::LobbySeat &s) { return s.name == name; });
    if (seat == seats.end()) {
        seat = std::find_if(seats.begin(), seats.end(), [](const coop::session::LobbySeat &s) { return s.state == coop::session::SeatState::kOpen; });
    }
    if (seat == seats.end()) {
        return;
    }
    int hero = coop::NextPlayable(-1, 1, {coop::kMaxPlayers, true});
    for (auto before = seats.begin(); before != seat; ++before) {
        hero = coop::NextPlayable(hero, 1, {coop::kMaxPlayers, true});
    }
    *seat = does == '-'   ? coop::session::LobbySeat{}
            : does == '!' ? coop::session::LobbySeat{coop::session::SeatState::kReady, name, hero, hero}
                          : coop::session::LobbySeat{coop::session::SeatState::kChoosing, name, -1, hero};
}
