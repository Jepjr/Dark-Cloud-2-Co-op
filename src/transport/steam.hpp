// steam.hpp: a copy's side of its Steam helper (design-principles C1, C2, C3). Jep, 2026-12-09. The game never loads
// steam_api64.dll: Steam runs in the helper process (dc2steam.exe beside the game, src\helper), started here when the player
// picks Steam and ended when this object goes, so Steam shows the game as playing only while Steam is in use. The two talk
// over two pipes in the frames of wire\steam_pipe.hpp:
//   - the helper's end of each pipe is the only handle it inherits (an explicit handle list), given as its standard input and
//     output: the game's socket and files never leak into it, and when the game ends, its pipe ends and the helper exits at once;
//   - one reader thread takes every frame through the checked reader; a Steam user's datagram goes to the sink (the
//     Endpoint's Handle, socket.hpp: the same checked parse, relay, probe answer and counts as the socket's), the rest is
//     kept for the asker; a frame that does not fit ends the helper with its reason;
//   - one writer thread sends what is queued, so a helper that stops reading never holds the game's thread; past kOutMax
//     queued a datagram is dropped and counted (a lossy link), a request never is.
// A Steam link is an Address with a SteamID (socket.hpp): Endpoint::UseSteam routes it here. Only the Endpoint sends a
// datagram (Send takes the wire::SenderKey). Everything here is this copy's own (LOCAL, lifetime: link).
// DC1's netplay_steam.cpp (reuse.md: take), in its shape; changed: pipes for its loopback datagrams, no keepalive or silence
// timer (the pipe's end says it), no in-process Steam, the peer an argument.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "coop/wire/datagram.hpp"
#include "coop/wire/steam_pipe.hpp"

namespace coop::transport {

struct SteamOptions {
    std::string helper; // the helper's path; "": dc2steam.exe beside this exe
    std::string api;    // steam_api64.dll's path for the helper; "": beside the helper
    std::string script; // a test's: the helper named is an interpreter, and this file its first argument ("": none)
};
// Whether the helper may be started at all: never the real one (no helper named) in a copy a test started, as such a copy asks
// nothing outside this PC (socket.hpp MayAskOutside): no test reaches a Steam account.
bool MayUseSteam(const SteamOptions &options);
// The two paths the options name, as the helper and the check use them ("" when this exe's own path is not to be had).
std::wstring SteamHelperPath(const SteamOptions &options);
std::wstring SteamApiPath(const SteamOptions &options);

class SteamHelper {
public:
    // The helper started, its threads running (its first word, State, comes a moment later); nothing, with the reason in
    // plain words in why, when it cannot start.
    static std::unique_ptr<SteamHelper> Start(const SteamOptions &options, std::string *why);
    ~SteamHelper(); // asked to quit; ended if it has not within kQuitMs; both threads joined
    SteamHelper(const SteamHelper &) = delete;
    SteamHelper &operator=(const SteamHelper &) = delete;

    // Running: its pipes open and every frame fit. Once not, ended() says why ("" while it runs).
    bool        running() const;
    std::string ended() const;
    // Its last words: whether it has said anything yet, its State, the friends hosting, Steam's state of one session.
    bool                answered() const;
    wire::pipe::State   state() const;
    wire::pipe::Friends friends() const;
    int                 SessionState(std::uint64_t id) const; // -1 unknown

    // The door (wire::pipe's kinds of the same names).
    void Listen(bool on, const std::string &tag);
    void ListFriends(bool on, const std::string &tag);
    void Pick(std::uint64_t lobby, const std::string &tag);
    void LobbySet(const std::string &key, const std::string &value);
    void CloseSession(std::uint64_t id);

    // This copy's own join code to the host whose lobby it is in, as DC1 sends it ("DCNAT <code>"), and the codes Steam friends
    // sent this copy since the last look, in the order they came (at most kCodesMost kept). Any other bytes go to the sink.
    void                     SendCode(std::uint64_t to, const std::string &code);
    std::vector<std::string> TakeCodes();

    // The Endpoint's: a datagram to a Steam user (false: not queued, the helper gone or kOutMax queued), and where the
    // datagrams that arrive go, called on the reader thread (an empty one drops them). Setting it waits for a call under way.
    bool Send(std::uint64_t to, const wire::Datagram &datagram, wire::SenderKey key);
    using Sink = std::function<void(std::uint64_t from, const unsigned char *data, std::size_t size)>;
    void SetSink(Sink sink);

    struct Counts {
        long long sent = 0;    // datagrams queued for Steam
        long long dropped = 0; // datagrams not queued: kOutMax waiting, or the helper gone
        long long arrived = 0; // datagrams from Steam users, given to the sink
        long long frames = 0;  // frames read from the helper, of any kind
    };
    Counts counts() const;

    static constexpr std::size_t kOutMax = 4u << 20;
    static constexpr int         kQuitMs = 3000;
    static constexpr std::size_t kCodesMost = 32;
    static constexpr std::size_t kCodeMost = 16; // (a code is 11 letters at most, its hyphen in)

private:
    SteamHelper() = default;
    void Queue(std::optional<std::vector<unsigned char>> frame);
    void End(const std::string &why);
    void ReadLoop();
    void WriteLoop();
    void Dispatch(const wire::pipe::Frame &frame);

    void         *process_ = nullptr;
    void         *to_helper_ = nullptr;   // the pipe the helper reads: written by the writer thread alone
    void         *from_helper_ = nullptr; // the pipe the helper writes: read by the reader thread alone
    unsigned long pid_ = 0;

    mutable std::mutex                     lock_; // everything below but the sink
    std::deque<std::vector<unsigned char>> out_;
    std::size_t                            out_bytes_ = 0;
    bool                                   closing_ = false;
    std::condition_variable                wake_;
    bool                                   answered_ = false;
    wire::pipe::State                      state_;
    wire::pipe::Friends                    friends_;
    std::map<std::uint64_t, int>           sessions_;
    std::vector<std::string>               codes_;
    std::string                            ended_;
    Counts                                 counts_;
    std::atomic<bool>                      running_{true};

    std::mutex sink_lock_; // held around every call of the sink
    Sink       sink_;

    std::thread reader_, writer_;
};

} // namespace coop::transport
