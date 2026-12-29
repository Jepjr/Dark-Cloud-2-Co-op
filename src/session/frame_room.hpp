// frame_room.hpp: what one player's frame may hold in the frame message, and a sender's commands cut to it. Jep, 2026-12-22.
// A copy says its own players' frames in one datagram, shared between them (lockstep_send.ipp Send), the oldest one another copy may
// lack first. A frame larger than its player's share would never go out, nor any after it, and the group would stand for them: so none is
// made. What a frame does not hold goes in the player's next ones, in its order. DC1 had no such bound: its commands were a few bytes
// each and one player a copy. Before this only the count of a frame's commands was held (kFrameCommandsMost), never their bytes: four
// mods' acts beside four of the world's words were 588 bytes where a copy of two players has 479 for each (DCO2-NEW-coop-s14-mod-state).
// Game-free: mod-selftest.cpp fills frames through these very lines.
#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

#include "coop/session/command.hpp"
#include "coop/session/delay.hpp"
#include "coop/session/lobby_wire.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::session {

inline constexpr int         kTotalsSent = 8;    // the last frames' totals in each message: a lost message's are in the next ones
inline constexpr std::size_t kInputBytes = 4 + 4 + 4 + 1 + 4 * 6 + 8 + 8 + 2 + 1 + 2 + 1 + 1; // (lockstep.cpp WriteInput)
inline constexpr std::size_t kFramesHead = 1 + 8 + 1; // a player's frames': whose, the first, how many

// An own player's share of a frame message: what is left after the fixed part, between so many own players.
constexpr std::size_t FrameShare(int own, std::size_t totals) {
    const std::size_t fixed = 2 * sizeof(wire::PlayerSet::Bits) + 8 + 8 + 8 * kMaxPlayers + 1 + 2 * kMaxPlayers + kTripSayBytes + 1 + totals * 16 + 1;
    return own > 0 ? (wire::kMaxPayload - fixed) / static_cast<std::size_t>(own) : 0;
}
// What a frame's commands may take in it, whatever else the message says: a frame alone always fits its player's share.
constexpr std::size_t FrameRoom(int own) {
    return FrameShare(std::max(own, 1), kTotalsSent) - kFramesHead - kInputBytes - 1;
}
constexpr std::size_t CommandWire(std::size_t size) { // a command's bytes in a frame: its kind, its length, its own
    return 2 + size;
}
inline constexpr int         kPadPorts = 2;   // the game's two pad ports (players pads.cpp kPorts)
inline constexpr std::size_t kInOutBytes = CommandWire(1 + 8 + 1 + 1 + 1) + CommandWire(1 + 1 + 8 + 1); // one player's in, its name empty, and its out
inline constexpr std::size_t kPlainActBytes = 1 + 3 * 3 + 1 + 2 + 1; // a menu's act with no note, what its menu saw after it (command.cpp Make: under kActNoteFrom)
static_assert(FrameRoom(kPadPorts) >= CommandWire(kMaxCommandBytes), "any one command goes in a frame of a copy of two players");
static_assert(FrameRoom(kPadPorts) >= kMaxPlayers * kInOutBytes, "every player's in and out, which never wait, go in one frame");
// Who comes, as a leader says it: its out, then its in with its profile's name, the longest there is.
inline constexpr std::size_t kPlainOutBytes = CommandWire(1 + 1 + 8 + 1);
inline constexpr std::size_t kComingBytes = kPlainOutBytes + CommandWire(1 + 8 + 1 + 1 + 1 + kLobbyNameBytes);
static_assert(FrameRoom(kPadPorts) >= 2 * kMaxPlayers * kPlainOutBytes + kComingBytes, "however many go in one frame, one who comes has room beside them");

inline std::size_t CommandBytes(const std::vector<Command> &commands) { // (their count before them)
    std::size_t size = 1;
    for (const Command &command : commands) {
        size += CommandWire(command.size());
    }
    return size;
}

// Whether one more may be said to come in this frame (link MakeOffers): an in never waits, so a frame that got more of them than it holds
// would never go out. commands: this frame's so far; the outs this copy's lockstep adds to it (Carried) have their room, one a player at
// most. The next one comes a frame later. Up to four players all go in one.
inline bool ComingFits(const std::vector<Command> &commands, int own) {
    std::size_t said = kMaxPlayers * kPlainOutBytes + kComingBytes;
    for (const Command &command : commands) {
        said += AsIn(command) || AsOut(command) ? CommandWire(command.size()) : 0; // (any other can wait)
    }
    return said <= FrameRoom(own);
}

// One frame's commands, cut where they are more than `room`: each piece as many as fit, in their order. A menu's acts with no note stay
// together (a lift is one batch: players acts.cpp OwnPlaces), unless they alone are over the room.
inline std::vector<std::vector<Command>> CutToRoom(const std::vector<Command> &commands, std::size_t room) {
    std::vector<std::vector<Command>> pieces;
    std::size_t                       used = 0;
    const auto plain = [](const Command &command) { return command.kind() == CommandKind::kAct && command.size() == kPlainActBytes; };
    for (std::size_t at = 0; at < commands.size();) {
        std::size_t to = at + 1, bytes = CommandWire(commands[at].size());
        for (; to < commands.size() && plain(commands[at]) && plain(commands[to]) && bytes + CommandWire(commands[to].size()) <= room; ++to) {
            bytes += CommandWire(commands[to].size());
        }
        if (pieces.empty() || used + bytes > room) {
            pieces.emplace_back();
            used = 0;
        }
        pieces.back().insert(pieces.back().end(), commands.begin() + static_cast<std::ptrdiff_t>(at), commands.begin() + static_cast<std::ptrdiff_t>(to));
        used += bytes;
        at = to;
    }
    return pieces;
}

// What a frame says: its own commands, or, while older ones of its player wait (a hold overwrote their frames, Carry, Later; or a frame had no
// room), those first, in the order they were made. A frame's commands stay together where they fit, and one frame says one frame's asks: a
// reader's lists hold no more (link PutDue), and a menu frame's acts are one batch (players acts.cpp). Others join them up to kCarryJoins. An in
// and an out are of the frame they were made for: they never wait. room: FrameRoom, less what the lockstep's own outs take in this frame.
inline std::vector<Command> NextFrame(std::vector<std::vector<Command>> &waiting, const std::vector<Command> &commands, std::size_t room) {
    constexpr std::size_t kCarryJoins = 8;
    if (waiting.empty() && CommandBytes(commands) - 1 <= room) {
        return commands;
    }
    std::vector<Command> now, own;
    for (const Command &command : commands) {
        (AsIn(command) || AsOut(command) ? now : own).push_back(command);
    }
    for (std::vector<Command> &piece : CutToRoom(own, room)) {
        waiting.push_back(std::move(piece));
    }
    const auto asks = [](const std::vector<Command> &list) {
        return std::ranges::any_of(list, [](const Command &command) { return IsOwnAsk(command.kind()); });
    };
    while (!waiting.empty() && CommandBytes(now) + CommandBytes(waiting.front()) - 2 <= room &&
           (now.empty() || (now.size() + waiting.front().size() <= kCarryJoins && !(asks(now) && asks(waiting.front()))))) {
        now.insert(now.end(), waiting.front().begin(), waiting.front().end());
        waiting.erase(waiting.begin());
    }
    return now;
}

} // namespace coop::session
