// steam_api.hpp: Steam itself, through steam_api64.dll's flat C API, in the Steam helper (dc2steam.exe) and nowhere else.
// Jep, 2026-12-09. The library is loaded at run time (LoadLibrary, GetProcAddress: no SDK header), from the path the game
// gave or beside the helper, and runs as Valve's free sample app, AppID 480: Steam friends see the player in that app while
// the helper runs, never after (the game ends the helper when Steam is no longer in use).
//   The door: a host listens with a friends-only lobby for kMaxPlayers marked with the build's tag and a rich presence a
//   friend's "Join game" uses; a joiner lists every friend hosting (their games in Steam, an invite accepted in Steam, and
//   the lobby search by the tag) and joins the lobby the player picked (an accepted invite is a pick of its own); in it, the
//   lobby's owner is the host to link to.
//   The codes: a join code to and from a SteamID through Valve's relays, so no one types one; play itself never goes there. A session from someone new is taken only from a friend while this copy hosts, or from the host it joined.
// Everything here is the helper's own (LOCAL, lifetime: process): one object in its main, no static state.
// DC1's netplay_steam_core.* (reuse.md: take); left out: Steam Input (Steam ignores its manifest for app 480), the lobby
// for two (one lobby of kMaxPlayers), the buffers and send rate of DC1's play over Steam.
// Not in DC1: a lobby Steam refused, or lost, asked for again (DC1's helper has the same gap).
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "coop/wire/steam_pipe.hpp"

namespace coop::helper {

class SteamApi {
public:
    using Clock = std::chrono::steady_clock;
    explicit SteamApi(std::wstring dll_path);
    ~SteamApi(); // Stop
    SteamApi(const SteamApi &) = delete;
    SteamApi &operator=(const SteamApi &) = delete;

    // Steam started (the library loaded on the first try); not up, tried again every kRetryStart by Tick, so a Steam
    // started or signed in after the helper is taken up; a Steam that says it closes is let go of, and tried again so. Stop leaves every lobby, clears the presence and shuts Steam down.
    void Tick(Clock::time_point now);
    void Stop(const char *why);

    // The door (wire::pipe's kinds of the same names).
    void Listen(bool on, const std::string &tag);
    void ListFriends(bool on, const std::string &tag);
    void Pick(std::uint64_t lobby, const std::string &tag);
    void LobbySet(const std::string &key, const std::string &value);

    // The codes' way. Send: 1 sent, -1 Steam's send buffer full (a lost datagram, as on a busy link), 0 any other failure.
    // Receive: the next datagram from anyone into out, its sender in from; false when none waits.
    int  Send(std::uint64_t to, const void *data, std::size_t size);
    bool Receive(std::vector<unsigned char> &out, std::uint64_t &from);
    // Steam's word on the session with a SteamID: its state (wire::pipe::Session) and one line (ping, arrivals, relay).
    wire::pipe::Session SessionOf(std::uint64_t to);

    const wire::pipe::State   &state() const {
        return state_;
    }
    const wire::pipe::Friends &friends() const {
        return friends_;
    }

    static constexpr auto kRetryStart = std::chrono::seconds(5);
    static constexpr auto kListAgain = std::chrono::seconds(3);
    static constexpr auto kListGiveUp = std::chrono::seconds(10);

    struct Api; // the bound calls (steam_api.cpp)

private:
    bool Start();
    void Pump();
    void Handle(int callback, const void *param, int size);
    void OpenLobby();
    void NoLobby(const std::string &why);
    void CloseLobby(const char *why);
    void JoinLobby(std::uint64_t lobby, const std::string &name);
    void AddHost(std::uint64_t lobby, std::uint64_t host, bool invited);
    void FinishList(const char *how);
    void Gather();
    std::string LobbyData(std::uint64_t lobby, const char *key);

    std::wstring dll_path_;
    void        *dll_ = nullptr;
    Api         *api_ = nullptr;
    bool         tried_ = false;
    bool         up_ = false;
    bool         closes_ = false; // Steam said it closes: stopped after the pump
    Clock::time_point now_{}; // the last Tick's
    Clock::time_point tried_at_{};
    std::int32_t pipe_ = 0;
    void        *user_ = nullptr, *match_ = nullptr, *friends_api_ = nullptr, *messages_ = nullptr;

    wire::pipe::State   state_;
    wire::pipe::Friends friends_;

    // Hosting: wanted (the game's word alone sets it; whether there is a lobby is state_'s), the call making a lobby (0: none out), when
    // last asked for, calls of lobbies no longer wanted.
    bool                               listen_ = false;
    Clock::time_point                  asked_at_{};
    bool                               hosted_ = false; // this Steam session hosted: its friends' sessions are still taken
    std::string                        tag_;
    std::uint64_t                      create_call_ = 0;
    std::uint64_t                      result_call_ = 0; // the call whose result Handle has now (0: a broadcast)
    std::set<std::uint64_t>            stale_calls_;
    std::map<std::string, std::string> lobby_keys_; // set again on every lobby opened

    // Joining: the lobby picked and the one being joined, its call.
    std::uint64_t pick_ = 0;
    std::uint64_t join_call_ = 0;
    std::uint64_t invite_lobby_ = 0, invite_from_ = 0;

    // The friends hosting: asked for, the list being gathered, when last gathered or asked.
    bool                                  listing_ = false;
    int                                   list_ = 0; // 0 not gathered, 1 the lobby search out, 2 gathered
    std::vector<wire::pipe::FriendHost>   scan_;
    Clock::time_point                     list_at_{};
    std::string                           list_said_;
};

} // namespace coop::helper
