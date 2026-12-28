// steam_pipe.hpp: what a copy and its Steam helper (dc2steam.exe, src\helper) say to each other over their two pipes
// (design-principles C1, C3). Jep, 2026-12-09. The helper alone loads Steam; the copy reaches Steam only through these frames.
// A frame is kind (1 byte), length (4 bytes: the body's), body. Both sides read frames with PipeStream and every body through
// wire::Reader, so the first misfit refuses the frame and the stream: a broken pipe protocol ends the helper with its reason
// (a stream has no next frame to resync on). Every value on the pipe lies as an x86-64 copy wrote it (reader.hpp).
//   copy to helper: kSend (a datagram to a Steam user), kListen, kListFriends, kPick, kLobbySet, kCloseSession, kQuit
//   helper to copy: kArrived (a datagram from a Steam user), kState, kFriends, kSession, kLog
// A text is a 2-byte length and its bytes, at most kMaxText. Each kind added here adds its fuzz case (net-selftest.cpp counts
// them against PipeKind::kCount).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace coop::wire::pipe {

enum class PipeKind : std::uint8_t {
    kSend = 1,     // to (8), bytes (the rest, 1 to kMaxDatagram): a datagram for a Steam user
    kListen,       // on (1), tag: this copy hosts (a friends-only lobby for kMaxPlayers) or stops
    kListFriends,  // on (1), tag: the friends hosting, looked for again every few seconds while on
    kPick,         // lobby (8), tag: the friend's lobby the player picked, joined now (0: none)
    kLobbySet,     // key, value: a key of the lobby this copy hosts, set on every lobby it opens
    kCloseSession, // id (8): the session with a Steam user closed (its player left)
    kQuit,         // why: the helper stops Steam and exits
    kArrived,      // from (8), bytes (the rest): a datagram from a Steam user
    kState,        // the helper's State, whenever it changes
    kFriends,      // the friends hosting (Friends), whenever the list changes
    kSession,      // id (8), state (1), line: Steam's word on one session, whenever it changes
    kLog,          // line: a line of the helper's log (its own, and the Steam library's)
    kCount
};

inline constexpr std::size_t kFrameHeader = 5;
inline constexpr std::size_t kMaxBody = 64u << 10;
inline constexpr std::size_t kMaxText = 8192;
inline constexpr std::size_t kMaxFriends = 250;

// A whole frame as it came: its kind is one of PipeKind's, its body at most kMaxBody.
struct Frame {
    PipeKind                   kind = PipeKind::kSend;
    std::vector<unsigned char> body;
};

// The frames of one pipe, from its bytes as they arrive in pieces. Once a header does not fit, broken() and nothing more.
class PipeStream {
public:
    void                 Add(const void *data, std::size_t size);
    std::optional<Frame> Next();
    bool                 broken() const {
        return broken_;
    }

private:
    std::vector<unsigned char> bytes_;
    std::size_t                at_ = 0;
    bool                       broken_ = false;
};

struct Send {
    std::uint64_t              to = 0;
    std::vector<unsigned char> bytes;
};
struct Toggle { // kListen and kListFriends
    bool        on = false;
    std::string tag;
};
struct Pick {
    std::uint64_t lobby = 0;
    std::string   tag;
};
struct LobbySet {
    std::string key, value;
};
struct Arrived {
    std::uint64_t              from = 0;
    std::vector<unsigned char> bytes;
};
struct State {
    bool          up = false;    // Steam up in the helper
    std::uint64_t self = 0;      // this user's SteamID (0 while not up)
    std::string   status;        // in plain words, for the screen
    std::uint8_t  listen = 0;    // 0 not listening, 1 the lobby opening, 2 open
    std::uint64_t lobby = 0;     // the lobby open while listen is 2
    std::uint8_t  join = 0;      // 0 none, 1 joining the lobby picked, 2 in it, 3 it refused this copy
    std::uint64_t join_lobby = 0;
    std::uint64_t join_host = 0; // the friend hosting it, once in it
    std::string   join_name;     // that friend's Steam name
    std::string   join_code;     // the lobby's "nat" key once in it: its host's join code ("" none yet)
    std::string   refused;       // why it refused this copy (join 3)
    friend bool   operator==(const State &, const State &) = default;
};
inline constexpr std::uint8_t kInvited = 1, kBuildDiffers = 2, kFriendFlags = kInvited | kBuildDiffers;
struct FriendHost {
    std::uint64_t lobby = 0;
    std::uint64_t host = 0;
    std::uint8_t  flags = 0;  // kInvited: the lobby of an invite accepted in Steam; kBuildDiffers: its tag is another build's
    std::string   name;       // the friend's Steam name
    std::string   seats;      // the lobby's "seats" key as its host set it
    friend bool   operator==(const FriendHost &, const FriendHost &) = default;
};
struct Friends {
    std::int8_t             stands = 0; // 1 a list stands (empty or not), 0 the first look still out, -1 Steam is out
    std::vector<FriendHost> hosts;
    friend bool             operator==(const Friends &, const Friends &) = default;
};
struct Session {
    std::uint64_t id = 0;
    std::int8_t   state = -1; // Steam's: 0 none, 1 connecting, 2 finding a route, 3 connected, 4 closed by the far end, 5 a fault here; -1 unknown
    std::string   line;       // ping, the share of packets that arrived, relayed or direct
};

// A frame's bytes, whole, or nothing when a value does not fit its kind (a text over kMaxText, a datagram of no bytes or over
// kMaxDatagram, more than kMaxFriends hosts): a frame is sent whole or not at all.
std::optional<std::vector<unsigned char>> BuildSend(const Send &m);
std::optional<std::vector<unsigned char>> BuildToggle(PipeKind kind, const Toggle &m);
std::optional<std::vector<unsigned char>> BuildPick(const Pick &m);
std::optional<std::vector<unsigned char>> BuildLobbySet(const LobbySet &m);
std::optional<std::vector<unsigned char>> BuildId(PipeKind kind, std::uint64_t id); // kCloseSession
std::optional<std::vector<unsigned char>> BuildText(PipeKind kind, const std::string &text); // kQuit, kLog
std::optional<std::vector<unsigned char>> BuildArrived(const Arrived &m);
std::optional<std::vector<unsigned char>> BuildState(const State &m);
std::optional<std::vector<unsigned char>> BuildFriends(const Friends &m);
std::optional<std::vector<unsigned char>> BuildSession(const Session &m);

// A frame's body read through the checked reader: nothing unless the frame is of that kind and every field fits.
std::optional<Send>          ReadSend(const Frame &f);
std::optional<Toggle>        ReadToggle(const Frame &f);
std::optional<Pick>          ReadPick(const Frame &f);
std::optional<LobbySet>      ReadLobbySet(const Frame &f);
std::optional<std::uint64_t> ReadId(const Frame &f);
std::optional<std::string>   ReadText(const Frame &f);
std::optional<Arrived>       ReadArrived(const Frame &f);
std::optional<State>         ReadState(const Frame &f);
std::optional<Friends>       ReadFriends(const Frame &f);
std::optional<Session>       ReadSession(const Frame &f);

// A line for the log cut to kMaxText (a log line is the one text cut rather than refused).
std::string CutText(const std::string &text);

} // namespace coop::wire::pipe
