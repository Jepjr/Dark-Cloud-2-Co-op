// lobby_wire.cpp: the lobby's two messages (lobby_wire.hpp). Jep, 2026-12-09.
#include "coop/session/lobby_wire.hpp"

namespace coop::session {
namespace {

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
    w.put(say.who);
    w.put(say.asker);
    w.put(say.door);
    for (const std::int8_t steps : say.pieces) {
        w.put(steps);
    }
}

std::optional<LobbySay> ReadLobbySay(wire::Reader &r) {
    LobbySay say;
    say.profile = TakeName(r, true, "lobby say: profile");
    say.new_profile = TakeFlag(r, "lobby say: new profile");
    say.hero = TakeHero(r, "lobby say: hero");
    say.ready = TakeFlag(r, "lobby say: ready");
    say.bye = TakeFlag(r, "lobby say: bye");
    say.fit = r.take<std::uint64_t>("lobby say: fit"); // (any number: SayHeard judges it)
    say.who = r.take<std::uint64_t>("lobby say: who");
    say.asker = r.take<std::uint64_t>("lobby say: asker");
    say.door = r.take<std::uint16_t>("lobby say: door");
    for (std::int8_t &steps : say.pieces) {
        steps = r.take<std::int8_t>("lobby say: pieces"); // (any count: only its change is read)
    }
    r.fits(say.asker == 0 || say.who != say.asker, "lobby say: asks for itself", 0);
    r.fits(say.asker == 0 || say.who != 0 || (!say.ready && !say.bye && say.door == 0), "lobby say: a choice of nobody's", 0);
    r.fits(say.door == 0 || (say.who != 0 && !say.ready && !say.bye), "lobby say: a door with a choice", say.door);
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
        w.put(static_cast<std::int8_t>(seat.hover));
        w.put(seat.changes);
    }
    w.put(static_cast<std::uint8_t>(room.yours));
    w.put(static_cast<std::uint8_t>(room.start ? 1 : 0));
    w.put(static_cast<std::uint8_t>(room.profiles.size()));
    for (const std::string &profile : room.profiles) {
        PutName(w, profile);
    }
    w.put(static_cast<std::uint8_t>(room.closed ? 1 : 0));
    w.put(static_cast<std::uint8_t>(room.waits));
    w.put(static_cast<std::uint8_t>(room.unfit ? 1 : 0));
    w.put(room.may);
    for (const std::int16_t monster : room.monsters) {
        w.put(monster);
    }
    for (const WornItems &worn : room.worn) {
        for (const std::int16_t item : worn) {
            w.put(item);
        }
    }
    w.put(static_cast<std::uint8_t>(room.monica_met ? 1 : 0));
    for (const std::uint64_t who : room.asked) {
        w.put(who);
    }
}

std::optional<LobbyRoom> ReadLobbyRoom(wire::Reader &r) {
    LobbyRoom room;
    for (LobbySeat &seat : room.seats) {
        seat.state = static_cast<SeatState>(r.index(r.take<std::uint8_t>("lobby room: seat state"), static_cast<std::size_t>(SeatState::kCount),
                                                    "lobby room: seat state"));
        const bool open = seat.state == SeatState::kOpen;
        seat.name = TakeName(r, seat.state != SeatState::kReady, "lobby room: seat name"); // (a choosing player may be unnamed yet)
        seat.hero = TakeHero(r, "lobby room: seat hero");
        seat.hover = TakeHero(r, "lobby room: seat hover");
        seat.changes = r.take<std::uint8_t>("lobby room: seat changes");
        r.fits(seat.changes < 1u << kOutfitBoxesMost, "lobby room: seat changes", seat.changes);
        r.fits(!open || (seat.name.empty() && seat.hero == -1 && seat.hover == -1), "lobby room: an open seat with a player", seat.hero);
        r.fits(seat.state != SeatState::kReady || seat.hover == seat.hero, "lobby room: ready on another hero than its hover", seat.hover);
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
    room.waits = static_cast<JoinWait>(r.index(r.take<std::uint8_t>("lobby room: waits"), static_cast<std::size_t>(JoinWait::kCount), "lobby room: waits"));
    room.unfit = TakeFlag(r, "lobby room: unfit");
    room.may = r.take<std::uint32_t>("lobby room: may");
    r.fits(room.may >> kLobbyHeroes == 0, "lobby room: may", room.may);
    for (std::size_t number = 0; number < room.monsters.size(); ++number) {
        room.monsters[number] = static_cast<std::int16_t>(r.within(static_cast<int>(r.take<std::int16_t>("lobby room: monster")), kNoMonster, kLobbyMonsterMost, "lobby room: monster"));
        r.fits(room.monsters[number] == kNoMonster || (room.may >> number & 1) != 0, "lobby room: a monster nobody may play", room.monsters[number]);
    }
    for (WornItems &worn : room.worn) {
        for (std::int16_t &item : worn) {
            item = static_cast<std::int16_t>(r.within(static_cast<int>(r.take<std::int16_t>("lobby room: worn")), kNotWorn, kLobbyItemMost, "lobby room: worn"));
        }
    }
    room.monica_met = TakeFlag(r, "lobby room: monica met");
    r.fits(room.waits == JoinWait::kNone || (room.yours != 0 && !room.start), "lobby room: waits with no seat or with a start", room.yours);
    // a closed room, and one that says unfit, is the word alone: no seat of the reader's, no start, nothing listed (lobby_wire.hpp)
    bool any_seat = false;
    for (std::size_t s = 0; s < room.seats.size(); ++s) {
        any_seat = any_seat || room.seats[s].state != SeatState::kOpen;
        room.asked[s] = r.take<std::uint64_t>("lobby room: asked");
        r.fits(room.asked[s] == 0 || (room.seats[s].state != SeatState::kOpen && static_cast<int>(s) + 1 != room.yours), "lobby room: an open seat asked for", 0);
    }
    const bool alone = room.yours == 0 && !room.start && room.profiles.empty() && !any_seat && !room.monica_met;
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
