// lobby_wire.cpp: the lobby's two messages (lobby_wire.hpp). Jep, 2026-12-09.
#include "coop/session/lobby_wire.hpp"

namespace coop::session {
namespace {

void PutName(wire::Writer &w, const std::string &name) {
    w.put(static_cast<std::uint8_t>(name.size()));
    w.bytes(name.data(), name.size());
}

// A name, its length first: empty allowed only where `empty_ok` (an open seat's).
std::string TakeName(wire::Reader &r, bool empty_ok, const char *name) {
    const auto  size = r.take<std::uint8_t>(name);
    std::string text;
    if (!r.fits(size <= kLobbyNameBytes && (empty_ok || size > 0), name, size)) {
        return text;
    }
    for (std::size_t i = 0; i < size && r.ok(); ++i) {
        const auto c = r.take<std::uint8_t>(name);
        r.fits(c >= 0x20 && c != 0x7F, name, c);
        text += static_cast<char>(c);
    }
    return text;
}

int TakeHero(wire::Reader &r, const char *name) {
    return r.within(static_cast<int>(r.take<std::int8_t>(name)), -1, kLobbyHeroes - 1, name);
}

bool TakeFlag(wire::Reader &r, const char *name) {
    return r.within(r.take<std::uint8_t>(name), 0, 1, name) == 1;
}

} // namespace

bool NameFits(const std::string &name) {
    if (name.empty() || name.size() > kLobbyNameBytes) {
        return false;
    }
    for (const char c : name) {
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x20 || b == 0x7F) {
            return false;
        }
    }
    return true;
}

void WriteLobbySay(wire::Writer &w, const LobbySay &say) {
    PutName(w, say.profile);
    w.put(static_cast<std::uint8_t>(say.new_profile ? 1 : 0));
    w.put(static_cast<std::int8_t>(say.hero));
    w.put(static_cast<std::uint8_t>(say.ready ? 1 : 0));
    w.put(static_cast<std::uint8_t>(say.bye ? 1 : 0));
    w.put(say.fit);
}

std::optional<LobbySay> ReadLobbySay(wire::Reader &r) {
    LobbySay say;
    say.profile = TakeName(r, true, "lobby say: profile");
    say.new_profile = TakeFlag(r, "lobby say: new profile");
    say.hero = TakeHero(r, "lobby say: hero");
    say.ready = TakeFlag(r, "lobby say: ready");
    say.bye = TakeFlag(r, "lobby say: bye");
    say.fit = r.take<std::uint64_t>("lobby say: fit"); // (any number: SayHeard judges it)
    r.fits(!say.ready || say.hero >= 0, "lobby say: ready with no hero", say.hero);
    r.fits(!say.bye || !say.ready, "lobby say: bye while ready", 0);
    r.fits(!say.ready || !say.profile.empty(), "lobby say: ready with no profile", 0);
    if (!r.done("lobby say")) {
        return std::nullopt;
    }
    return say;
}

void WriteLobbyRoom(wire::Writer &w, const LobbyRoom &room) {
    for (const LobbySeat &seat : room.seats) {
        w.put(static_cast<std::uint8_t>(seat.state));
        PutName(w, seat.name);
        w.put(static_cast<std::int8_t>(seat.hero));
    }
    w.put(static_cast<std::uint8_t>(room.yours));
    w.put(static_cast<std::uint8_t>(room.start ? 1 : 0));
    w.put(static_cast<std::uint8_t>(room.profiles.size()));
    for (const std::string &profile : room.profiles) {
        PutName(w, profile);
    }
    w.put(static_cast<std::uint8_t>(room.closed ? 1 : 0));
    w.put(static_cast<std::uint8_t>(room.waits ? 1 : 0));
    w.put(static_cast<std::uint8_t>(room.unfit ? 1 : 0));
}

std::optional<LobbyRoom> ReadLobbyRoom(wire::Reader &r) {
    LobbyRoom room;
    for (LobbySeat &seat : room.seats) {
        seat.state = static_cast<SeatState>(r.index(r.take<std::uint8_t>("lobby room: seat state"), static_cast<std::size_t>(SeatState::kCount),
                                                    "lobby room: seat state"));
        const bool open = seat.state == SeatState::kOpen;
        seat.name = TakeName(r, seat.state != SeatState::kReady, "lobby room: seat name"); // (a choosing player may be unnamed yet)
        seat.hero = TakeHero(r, "lobby room: seat hero");
        r.fits(!open || (seat.name.empty() && seat.hero == -1), "lobby room: an open seat with a player", seat.hero);
        r.fits(seat.state != SeatState::kReady || seat.hero >= 0, "lobby room: ready with no hero", seat.hero);
        // a seat's hero is its pick, never the hero under its cursor (DCO2-NEW-coop-s7-lobby-pick-profiles; DC1 coop_lobby.hpp
        // hover and pick): a choosing seat has none
        r.fits(seat.state == SeatState::kReady || seat.hero == -1, "lobby room: a hero on a seat not ready", seat.hero);
    }
    room.yours = r.within(static_cast<int>(r.take<std::uint8_t>("lobby room: yours")), 0, kMaxPlayers, "lobby room: yours");
    r.fits(room.yours == 0 || room.seats[static_cast<std::size_t>(room.yours - 1)].state != SeatState::kOpen, "lobby room: yours is open",
           room.yours);
    room.start = TakeFlag(r, "lobby room: start");
    const auto profiles = r.take<std::uint8_t>("lobby room: profiles");
    r.fits(profiles <= kLobbyProfilesMost, "lobby room: profiles", profiles);
    for (std::size_t i = 0; i < profiles && r.ok(); ++i) {
        room.profiles.push_back(TakeName(r, false, "lobby room: profile"));
    }
    room.closed = TakeFlag(r, "lobby room: closed");
    room.waits = TakeFlag(r, "lobby room: waits");
    room.unfit = TakeFlag(r, "lobby room: unfit");
    r.fits(!room.waits || (room.yours != 0 && !room.start), "lobby room: waits with no seat or with a start", room.yours);
    // a closed room, and one that says unfit, is the word alone: no seat of the reader's, no start, nothing listed (lobby_wire.hpp)
    bool any_seat = false;
    for (const LobbySeat &seat : room.seats) {
        any_seat = any_seat || seat.state != SeatState::kOpen;
    }
    const bool alone = room.yours == 0 && !room.start && room.profiles.empty() && !any_seat;
    r.fits(!room.closed || alone, "lobby room: closed with a seat or a start", room.yours);
    r.fits(!room.unfit || (alone && !room.closed), "lobby room: unfit with a seat or a start", room.yours);
    // two seats on one hero: each player a different hero (design-principles F2)
    for (std::size_t a = 0; a < room.seats.size(); ++a) {
        for (std::size_t b = a + 1; b < room.seats.size(); ++b) {
            r.fits(room.seats[a].hero < 0 || room.seats[a].hero != room.seats[b].hero, "lobby room: one hero on two seats", room.seats[a].hero);
        }
    }
    if (!r.done("lobby room")) {
        return std::nullopt;
    }
    return room;
}

} // namespace coop::session
