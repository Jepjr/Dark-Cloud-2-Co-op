// steam_api.cpp: Steam through steam_api64.dll's flat C API, in the Steam helper alone (steam_api.hpp). Jep, 2026-12-09.
// The export names, callback ids and x64 struct layouts below are Steamworks' (the coop-anything networking playbook,
// "networking-steam-spacewar"); Steam's structs are read here and nowhere else (netlint: this file is Steam's memory's home,
// with the one Steam send and the one Steam receive).
#include "coop/helper/steam_api.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "coop/core/max_players.hpp"

namespace coop::helper {
namespace {

using u64 = std::uint64_t;

constexpr int kLobbyCreated = 513, kLobbyEnter = 504, kLobbyMatchList = 510, kCallCompleted = 703, kSessionRequest = 1251, kLobbyJoinRequested = 333;
constexpr int kSendUnreliableNoNagle = 1, kSendAutoRestart = 32;
constexpr int kLimitExceeded = 25;      // EResult
constexpr int kFriendsOnly = 1;         // ELobbyType
constexpr int kImmediateFriends = 4;    // EFriendFlags
constexpr unsigned kSpacewar = 480;
// Steam's buffers (its defaults: a 512 KB send buffer, a receive queue of 1 MB or 1,000 messages a session, some 25 ms of a
// join's state set) and its send rate (its default 256 KB/s paced a join's 8 MB for two minutes in DC1): a ceiling, not a pace.
constexpr int kSendBufferSize = 9, kRecvBufferSize = 47, kRecvBufferMessages = 48, kSendRateMin = 10, kSendRateMax = 11;
constexpr int kSteamBuffer = 32 * 1024 * 1024, kSteamBufferMessages = 32768, kSteamSendRate = 40 * 1024 * 1024;

#pragma pack(push, 8)
struct CallbackMsg {
    std::int32_t  user;
    std::int32_t  callback;
    std::uint8_t *param;
    std::int32_t  param_size;
};
struct CallCompleted {
    u64           call;
    std::int32_t  callback;
    std::uint32_t param_size;
};
struct LobbyCreated {
    std::int32_t result;
    u64          lobby;
};
struct LobbyEnter {
    u64           lobby;
    std::uint32_t perms;
    bool          locked;
    std::uint32_t response;
};
struct FriendGame {
    u64           game;
    std::uint32_t ip;
    std::uint16_t port;
    std::uint16_t query_port;
    u64           lobby;
};
#pragma pack(pop)

// SteamNetworkingIdentity, opaque (136 bytes, room for 160), read and written only through its two calls.
struct Identity {
    unsigned char bytes[160];
};
constexpr std::size_t kIdentityBytes = 136;

template <typename T> bool Bind(void *dll, T &slot, const char *name) {
    slot = reinterpret_cast<T>(reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(dll), name)));
    return slot != nullptr;
}

} // namespace

struct SteamApi::Api {
    int (*InitFlat)(char *error);
    std::int32_t (*GetPipe)();
    void (*DispatchInit)();
    void (*DispatchRun)(std::int32_t);
    bool (*NextCallback)(std::int32_t, CallbackMsg *);
    void (*FreeCallback)(std::int32_t);
    bool (*CallResult)(std::int32_t, u64, void *, int, int, bool *);
    void *(*User)();
    u64 (*UserId)(void *);
    void *(*Matchmaking)();
    u64 (*CreateLobby)(void *, int, int);
    u64 (*JoinLobby)(void *, u64);
    bool (*SetLobbyData)(void *, u64, const char *, const char *);
    const char *(*GetLobbyData)(void *, u64, const char *);
    u64 (*LobbyOwner)(void *, u64);
    void (*LeaveLobby)(void *, u64);
    void *(*Friends)();
    int (*FriendCount)(void *, int);
    u64 (*FriendAt)(void *, int, int);
    bool (*FriendGamePlayed)(void *, u64, FriendGame *);
    const char *(*FriendName)(void *, u64);
    bool (*HasFriend)(void *, u64, int);
    const char *(*OwnName)(void *);
    bool (*SetPresence)(void *, const char *, const char *);
    void (*ClearPresence)(void *);
    void (*StringFilter)(void *, const char *, const char *, int);
    void (*DistanceFilter)(void *, int);
    u64 (*RequestLobbies)(void *);
    u64 (*LobbyAt)(void *, int);
    void *(*Messages)();
    int (*SendTo)(void *, const Identity *, const void *, std::uint32_t, int, int);
    int (*ReceiveOn)(void *, int, void **, int);
    bool (*Accept)(void *, const Identity *);
    void (*SetId)(Identity *, u64);
    u64 (*GetId)(Identity *);
    void (*Release)(void *);
    void (*Shutdown)();
    // (optional: a library without them still starts)
    void *(*Utils)();
    bool (*SetGlobalInt)(void *, int, std::int32_t);
    int (*SessionInfo)(void *, const Identity *, void *, void *);
    bool (*CloseSession)(void *, const Identity *);
    bool (*RequestLobbyData)(void *, u64);
};

SteamApi::SteamApi(std::wstring dll_path) : dll_path_(std::move(dll_path)), api_(new Api{}) {
    state_.status = "Steam: not started";
    friends_.stands = -1;
}

SteamApi::~SteamApi() {
    Stop("the helper exits");
    delete api_;
}

bool SteamApi::Start() {
    tried_ = true;
    tried_at_ = std::chrono::steady_clock::now();
    const auto said = [&](const std::string &status, const std::string &log) {
        if (status != state_.status) {
            std::fprintf(stderr, "steam: %s\n", log.c_str());
        }
        state_.status = status;
        return false;
    };
    if (dll_ == nullptr) {
        if (GetFileAttributesW(dll_path_.c_str()) == INVALID_FILE_ATTRIBUTES) {
            char path[1024] = "";
            WideCharToMultiByte(CP_UTF8, 0, dll_path_.c_str(), -1, path, sizeof path, nullptr, nullptr);
            return said("Steam: not set up (steam_api64.dll is not beside the game)", std::string("no steam_api64.dll at ") + path);
        }
        dll_ = LoadLibraryW(dll_path_.c_str());
        if (dll_ == nullptr) {
            const std::string why = "steam_api64.dll could not be loaded (error " + std::to_string(GetLastError()) + ")";
            return said("Steam: " + why, why);
        }
    }
    Api &a = *api_;
    const bool ok = Bind(dll_, a.InitFlat, "SteamAPI_InitFlat") && Bind(dll_, a.GetPipe, "SteamAPI_GetHSteamPipe") &&
                    Bind(dll_, a.DispatchInit, "SteamAPI_ManualDispatch_Init") && Bind(dll_, a.DispatchRun, "SteamAPI_ManualDispatch_RunFrame") &&
                    Bind(dll_, a.NextCallback, "SteamAPI_ManualDispatch_GetNextCallback") &&
                    Bind(dll_, a.FreeCallback, "SteamAPI_ManualDispatch_FreeLastCallback") &&
                    Bind(dll_, a.CallResult, "SteamAPI_ManualDispatch_GetAPICallResult") && Bind(dll_, a.User, "SteamAPI_SteamUser_v023") &&
                    Bind(dll_, a.UserId, "SteamAPI_ISteamUser_GetSteamID") && Bind(dll_, a.Matchmaking, "SteamAPI_SteamMatchmaking_v009") &&
                    Bind(dll_, a.CreateLobby, "SteamAPI_ISteamMatchmaking_CreateLobby") && Bind(dll_, a.JoinLobby, "SteamAPI_ISteamMatchmaking_JoinLobby") &&
                    Bind(dll_, a.SetLobbyData, "SteamAPI_ISteamMatchmaking_SetLobbyData") &&
                    Bind(dll_, a.GetLobbyData, "SteamAPI_ISteamMatchmaking_GetLobbyData") &&
                    Bind(dll_, a.LobbyOwner, "SteamAPI_ISteamMatchmaking_GetLobbyOwner") && Bind(dll_, a.LeaveLobby, "SteamAPI_ISteamMatchmaking_LeaveLobby") &&
                    Bind(dll_, a.Friends, "SteamAPI_SteamFriends_v018") && Bind(dll_, a.FriendCount, "SteamAPI_ISteamFriends_GetFriendCount") &&
                    Bind(dll_, a.FriendAt, "SteamAPI_ISteamFriends_GetFriendByIndex") &&
                    Bind(dll_, a.FriendGamePlayed, "SteamAPI_ISteamFriends_GetFriendGamePlayed") &&
                    Bind(dll_, a.FriendName, "SteamAPI_ISteamFriends_GetFriendPersonaName") && Bind(dll_, a.HasFriend, "SteamAPI_ISteamFriends_HasFriend") &&
                    Bind(dll_, a.OwnName, "SteamAPI_ISteamFriends_GetPersonaName") && Bind(dll_, a.SetPresence, "SteamAPI_ISteamFriends_SetRichPresence") &&
                    Bind(dll_, a.ClearPresence, "SteamAPI_ISteamFriends_ClearRichPresence") &&
                    Bind(dll_, a.StringFilter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter") &&
                    Bind(dll_, a.DistanceFilter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListDistanceFilter") &&
                    Bind(dll_, a.RequestLobbies, "SteamAPI_ISteamMatchmaking_RequestLobbyList") &&
                    Bind(dll_, a.LobbyAt, "SteamAPI_ISteamMatchmaking_GetLobbyByIndex") &&
                    Bind(dll_, a.Messages, "SteamAPI_SteamNetworkingMessages_SteamAPI_v002") &&
                    Bind(dll_, a.SendTo, "SteamAPI_ISteamNetworkingMessages_SendMessageToUser") &&
                    Bind(dll_, a.ReceiveOn, "SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel") &&
                    Bind(dll_, a.Accept, "SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser") &&
                    Bind(dll_, a.SetId, "SteamAPI_SteamNetworkingIdentity_SetSteamID64") &&
                    Bind(dll_, a.GetId, "SteamAPI_SteamNetworkingIdentity_GetSteamID64") &&
                    Bind(dll_, a.Release, "SteamAPI_SteamNetworkingMessage_t_Release") && Bind(dll_, a.Shutdown, "SteamAPI_Shutdown");
    Bind(dll_, a.Utils, "SteamAPI_SteamNetworkingUtils_SteamAPI_v004");
    Bind(dll_, a.SetGlobalInt, "SteamAPI_ISteamNetworkingUtils_SetGlobalConfigValueInt32");
    Bind(dll_, a.SessionInfo, "SteamAPI_ISteamNetworkingMessages_GetSessionConnectionInfo");
    Bind(dll_, a.CloseSession, "SteamAPI_ISteamNetworkingMessages_CloseSessionWithUser");
    Bind(dll_, a.RequestLobbyData, "SteamAPI_ISteamMatchmaking_RequestLobbyData");
    if (!ok) {
        return said("Steam: steam_api64.dll is too old (no flat API)", "steam_api64.dll is too old (no flat API)");
    }
    // Valve's sample app's AppID, for this process (Steam reads it from here as from steam_appid.txt).
    SetEnvironmentVariableA("SteamAppId", "480");
    SetEnvironmentVariableA("SteamGameId", "480");
    char      error[1024] = "";
    const int init = a.InitFlat(error);
    if (init != 0) {
        return said(init == 2 ? "Steam: not running (open Steam and sign in)" : std::string("Steam would not start: ") + error,
                    "init " + std::to_string(init) + ": " + error);
    }
    a.DispatchInit();
    pipe_ = a.GetPipe();
    user_ = a.User();
    match_ = a.Matchmaking();
    friends_api_ = a.Friends();
    messages_ = a.Messages();
    state_.self = user_ != nullptr ? a.UserId(user_) : 0;
    up_ = match_ != nullptr && friends_api_ != nullptr && messages_ != nullptr && state_.self != 0;
    state_.up = up_;
    state_.status = up_ ? "Steam: ready" : "Steam: started without its interfaces";
    if (up_) {
        SetBuffers();
    }
    std::fprintf(stderr, "steam: %s (AppID %u, SteamID %llu)\n", state_.status.c_str(), kSpacewar, static_cast<unsigned long long>(state_.self));
    if (up_ && listen_) {
        OpenLobby();
    }
    if (up_ && pick_ != 0) {
        JoinLobby(pick_, "a friend");
    }
    return up_;
}

void SteamApi::SetBuffers() {
    void *utils = api_->Utils != nullptr ? api_->Utils() : nullptr;
    if (utils == nullptr || api_->SetGlobalInt == nullptr) {
        std::fprintf(stderr, "steam: buffers and send rate left at Steam's own (no SteamNetworkingUtils in this steam_api64.dll)\n");
        return;
    }
    const bool send = api_->SetGlobalInt(utils, kSendBufferSize, kSteamBuffer);
    const bool recv = api_->SetGlobalInt(utils, kRecvBufferSize, kSteamBuffer) && api_->SetGlobalInt(utils, kRecvBufferMessages, kSteamBufferMessages);
    const bool rate = api_->SetGlobalInt(utils, kSendRateMin, kSteamSendRate) && api_->SetGlobalInt(utils, kSendRateMax, kSteamSendRate);
    std::fprintf(stderr, "steam: buffers %d KB send%s, %d KB / %d messages receive%s; send rate up to %d KB/s%s\n", kSteamBuffer / 1024,
                 send ? "" : " NOT taken", kSteamBuffer / 1024, kSteamBufferMessages, recv ? "" : " NOT taken", kSteamSendRate / 1024, rate ? "" : " NOT taken");
}

void SteamApi::Stop(const char *why) {
    if (!up_) {
        tried_ = false;
        return;
    }
    // Out of every lobby, the presence cleared, Steam shut down: the friends see the sample app no more at once.
    for (u64 lobby : {state_.lobby, state_.join_lobby}) {
        if (lobby != 0) {
            api_->LeaveLobby(match_, lobby);
        }
    }
    api_->ClearPresence(friends_api_);
    api_->Shutdown();
    up_ = tried_ = false;
    user_ = match_ = friends_api_ = messages_ = nullptr;
    state_ = wire::pipe::State{};
    state_.status = "Steam: not started";
    friends_ = wire::pipe::Friends{};
    friends_.stands = -1;
    create_call_ = join_call_ = 0;
    stale_calls_.clear();
    hosted_ = false;
    list_ = 0;
    scan_.clear();
    std::fprintf(stderr, "steam: stopped (%s): lobbies left, presence cleared, Steam shut down\n", why);
}

void SteamApi::Tick() {
    if (!tried_ || (!up_ && std::chrono::steady_clock::now() - tried_at_ >= kRetryStart)) {
        Start();
    }
    if (!up_) {
        friends_.stands = -1;
        return;
    }
    Pump();
    if (state_.join == 2) { // (the host's code: its lobby's key, there on entering or set once the host knows its address)
        state_.join_code = wire::pipe::CutText(LobbyData(state_.join_lobby, "nat"));
    }
    if (listing_) {
        Gather();
    }
    if (invite_lobby_ != 0 && !tag_.empty()) {
        // An invite accepted in Steam is the player's pick: that lobby, whoever sent it.
        const char *who = api_->FriendName(friends_api_, invite_from_);
        pick_ = invite_lobby_;
        JoinLobby(invite_lobby_, who != nullptr && *who != '\0' ? who : "a friend");
        std::fprintf(stderr, "steam: joining the invite to lobby %llu\n", static_cast<unsigned long long>(invite_lobby_));
        invite_lobby_ = 0;
    }
}

void SteamApi::Pump() {
    api_->DispatchRun(pipe_);
    CallbackMsg msg{};
    while (api_->NextCallback(pipe_, &msg)) {
        if (msg.callback == kCallCompleted && msg.param_size >= static_cast<int>(sizeof(CallCompleted))) {
            CallCompleted done;
            std::memcpy(&done, msg.param, sizeof done);
            unsigned char result[512];
            bool          failed = false;
            if (done.param_size <= sizeof result && api_->CallResult(pipe_, done.call, result, static_cast<int>(done.param_size), done.callback, &failed) &&
                !failed) {
                result_call_ = done.call;
                Handle(done.callback, result, static_cast<int>(done.param_size));
                result_call_ = 0;
            }
        } else {
            Handle(msg.callback, msg.param, msg.param_size);
        }
        api_->FreeCallback(pipe_);
    }
}

std::string SteamApi::LobbyData(std::uint64_t lobby, const char *key) {
    const char *value = api_->GetLobbyData(match_, lobby, key);
    return value != nullptr ? value : "";
}

void SteamApi::OpenLobby() {
    hosted_ = true;
    create_call_ = api_->CreateLobby(match_, kFriendsOnly, kMaxPlayers);
    state_.listen = 1;
    state_.status = "Steam: opening a lobby...";
    std::fprintf(stderr, "steam: hosting: opening a friends-only lobby for %d (a friend who hides their game activity joins by this host's invite)\n",
                 kMaxPlayers);
}

void SteamApi::CloseLobby(const char *why) {
    if (state_.lobby != 0) {
        api_->LeaveLobby(match_, state_.lobby);
    } else if (create_call_ != 0) {
        stale_calls_.insert(create_call_);
    }
    api_->ClearPresence(friends_api_);
    std::fprintf(stderr, "steam: lobby %llu closed (%s)%s\n", static_cast<unsigned long long>(state_.lobby), why,
                 state_.lobby == 0 ? ": Steam was still opening it, left once made" : "");
    state_.lobby = 0;
    state_.listen = 0;
    create_call_ = 0;
    state_.status = "Steam: ready";
}

void SteamApi::Listen(bool on, const std::string &tag) {
    if (on == listen_ && tag == tag_) {
        return;
    }
    if (listen_ && up_) {
        CloseLobby(on ? "listening again with another tag" : "listening ended");
    }
    listen_ = on;
    tag_ = tag;
    if (listen_ && up_) {
        OpenLobby();
    }
}

void SteamApi::LobbySet(const std::string &key, const std::string &value) {
    lobby_keys_[key] = value;
    if (up_ && state_.lobby != 0) {
        api_->SetLobbyData(match_, state_.lobby, key.c_str(), value.c_str());
    }
}

void SteamApi::JoinLobby(std::uint64_t lobby, const std::string &name) {
    if (state_.join_lobby != 0 && state_.join_lobby != lobby) {
        api_->LeaveLobby(match_, state_.join_lobby);
    }
    state_.join = 1;
    state_.join_lobby = lobby;
    state_.join_host = 0;
    state_.join_name = name;
    state_.join_code.clear();
    state_.refused.clear();
    join_call_ = api_->JoinLobby(match_, lobby);
    state_.status = "Steam: joining " + name + "'s game...";
}

void SteamApi::Pick(std::uint64_t lobby, const std::string &tag) {
    pick_ = lobby;
    tag_ = tag;
    std::fprintf(stderr, "steam: friend's lobby picked: %llu\n", static_cast<unsigned long long>(lobby));
    if (!up_) {
        return; // (joined once Steam is up)
    }
    if (lobby == 0) {
        if (state_.join_lobby != 0) {
            api_->LeaveLobby(match_, state_.join_lobby);
        }
        state_.join = 0;
        state_.join_lobby = state_.join_host = 0;
        state_.join_name.clear();
        state_.join_code.clear();
        state_.refused.clear();
        state_.status = "Steam: ready";
        return;
    }
    std::string name = "a friend";
    for (const wire::pipe::FriendHost &h : friends_.hosts) {
        if (h.lobby == lobby) {
            name = h.name;
        }
    }
    JoinLobby(lobby, name);
}

void SteamApi::ListFriends(bool on, const std::string &tag) {
    listing_ = on;
    if (on) {
        tag_ = tag;
        if (list_ == 2) {
            list_at_ = std::chrono::steady_clock::now() - kListAgain; // (looked at again now)
        }
    }
}

// A friend's lobby into the list being gathered (once a lobby; an invite's mark kept), its data as far as Steam has it.
void SteamApi::AddHost(std::uint64_t lobby, std::uint64_t host, bool invited) {
    if (lobby == 0 || host == state_.self) {
        return;
    }
    auto it = std::find_if(scan_.begin(), scan_.end(), [lobby](const wire::pipe::FriendHost &h) { return h.lobby == lobby; });
    if (it == scan_.end()) {
        wire::pipe::FriendHost h;
        const char            *name = host != 0 ? api_->FriendName(friends_api_, host) : nullptr;
        h.lobby = lobby;
        h.host = host;
        h.name = name != nullptr && *name != '\0' ? name : LobbyData(lobby, "ownername");
        if (h.name.empty()) {
            h.name = "a friend";
        }
        scan_.push_back(h);
        it = scan_.end() - 1;
        if (api_->RequestLobbyData != nullptr) {
            api_->RequestLobbyData(match_, lobby); // (its data by the next look)
        }
    }
    if (invited) {
        it->flags |= wire::pipe::kInvited;
    }
}

void SteamApi::FinishList(const char *how) {
    for (wire::pipe::FriendHost &h : scan_) {
        const std::string tag = LobbyData(h.lobby, "dc2coop");
        if (!tag.empty() && tag != tag_) {
            h.flags |= wire::pipe::kBuildDiffers;
        }
        h.seats = wire::pipe::CutText(LobbyData(h.lobby, "seats"));
        h.name = wire::pipe::CutText(h.name);
    }
    if (scan_.size() > wire::pipe::kMaxFriends) {
        scan_.resize(wire::pipe::kMaxFriends);
    }
    friends_.hosts = scan_;
    friends_.stands = 1;
    list_ = 2;
    list_at_ = std::chrono::steady_clock::now();
    std::string said;
    for (const wire::pipe::FriendHost &h : friends_.hosts) {
        said += (said.empty() ? "" : ", ") + h.name + ((h.flags & wire::pipe::kInvited) != 0 ? " (invited)" : "") +
                ((h.flags & wire::pipe::kBuildDiffers) != 0 ? " (another build)" : "");
    }
    said = std::to_string(friends_.hosts.size()) + (said.empty() ? "" : " (" + said + ")");
    if (said != list_said_) {
        list_said_ = said;
        std::fprintf(stderr, "steam: friends hosting: %s [%s]\n", said.c_str(), how);
    }
}

// The friends hosting: their games in Steam (the sample app with a lobby), an accepted invite, and the lobby search by the
// tag (a friend hiding their game activity shows no game); again every kListAgain while asked for.
void SteamApi::Gather() {
    const auto now = std::chrono::steady_clock::now();
    if (list_ == 0) {
        friends_.stands = 0;
    }
    if (list_ == 1 && now - list_at_ > kListGiveUp) {
        FinishList("the lobby search went unanswered: the friends' games alone");
    }
    if (list_ != 0 && !(list_ == 2 && now - list_at_ >= kListAgain)) {
        return;
    }
    scan_.clear();
    AddHost(invite_lobby_, invite_from_, true);
    const int count = api_->FriendCount(friends_api_, kImmediateFriends);
    for (int i = 0; i < count; ++i) {
        const u64  id = api_->FriendAt(friends_api_, i, kImmediateFriends);
        FriendGame game{};
        if (api_->FriendGamePlayed(friends_api_, id, &game) && (game.game & 0xFFFFFF) == kSpacewar) {
            AddHost(game.lobby, id, false);
        }
    }
    list_at_ = now;
    api_->StringFilter(match_, "dc2coop", tag_.c_str(), 0); // (equal)
    api_->DistanceFilter(match_, 3);                         // (worldwide)
    api_->RequestLobbies(match_);
    list_ = 1;
}

void SteamApi::Handle(int callback, const void *param, int size) {
    if (callback == kLobbyCreated && size >= static_cast<int>(sizeof(LobbyCreated))) {
        // (Steam says it twice, as the call's result and as a broadcast: only the result of the call that asked is taken.)
        LobbyCreated made;
        std::memcpy(&made, param, sizeof made);
        if (result_call_ != 0 && stale_calls_.erase(result_call_) != 0) {
            if (made.result == 1) {
                api_->LeaveLobby(match_, made.lobby);
                std::fprintf(stderr, "steam: lobby %llu made after it was no longer wanted: left\n", static_cast<unsigned long long>(made.lobby));
            }
        } else if (!listen_ || state_.lobby != 0 || result_call_ == 0 || result_call_ != create_call_) {
            // (the broadcast, or a second word of the lobby open)
        } else if (made.result == 1) {
            state_.lobby = made.lobby;
            state_.listen = 2;
            api_->SetLobbyData(match_, made.lobby, "dc2coop", tag_.c_str());
            api_->SetLobbyData(match_, made.lobby, "owner", std::to_string(state_.self).c_str());
            const char *own = api_->OwnName(friends_api_);
            api_->SetLobbyData(match_, made.lobby, "ownername", own != nullptr ? own : "");
            api_->SetLobbyData(match_, made.lobby, "members", std::to_string(kMaxPlayers).c_str());
            for (const auto &[key, value] : lobby_keys_) {
                api_->SetLobbyData(match_, made.lobby, key.c_str(), value.c_str());
            }
            const std::string connect = "+connect_lobby " + std::to_string(made.lobby);
            api_->SetPresence(friends_api_, "connect", connect.c_str());
            api_->SetPresence(friends_api_, "status", "Hosting Dark Cloud 2 Co-op");
            state_.status = "Steam: listening (friends can join)";
            std::fprintf(stderr, "steam: lobby %llu open as %llu for %d (%zu keys set again)\n", static_cast<unsigned long long>(made.lobby),
                         static_cast<unsigned long long>(state_.self), kMaxPlayers, lobby_keys_.size());
        } else {
            listen_ = false;
            state_.listen = 0;
            state_.status = "Steam: would not open a lobby (result " + std::to_string(made.result) + ")";
            std::fprintf(stderr, "%s\n", state_.status.c_str());
        }
    } else if (callback == kLobbyEnter && size >= static_cast<int>(sizeof(LobbyEnter)) && state_.join == 1) {
        LobbyEnter entered;
        std::memcpy(&entered, param, sizeof entered);
        if (entered.lobby != state_.join_lobby) {
            return;
        }
        const std::string tag = entered.response == 1 ? LobbyData(state_.join_lobby, "dc2coop") : std::string();
        if (entered.response == 1 && tag == tag_) {
            state_.join = 2;
            state_.join_host = api_->LobbyOwner(match_, state_.join_lobby);
            state_.status = "Steam: in " + state_.join_name + "'s lobby";
            std::fprintf(stderr, "steam: in lobby %llu (host %llu)\n", static_cast<unsigned long long>(state_.join_lobby),
                         static_cast<unsigned long long>(state_.join_host));
            return;
        }
        state_.join = 3;
        state_.refused = entered.response != 1 ? state_.join_name + "'s game is no longer open on Steam"
                         : !tag.empty()        ? state_.join_name + " runs another build of Dark Cloud 2 Co-op"
                                               : state_.join_name + "'s lobby is not Dark Cloud 2 Co-op";
        state_.status = "Steam: " + state_.refused;
        std::fprintf(stderr, "steam: lobby %llu refused this copy: %s (response %u, tag \"%s\"; no retry until the next pick)\n",
                     static_cast<unsigned long long>(state_.join_lobby), state_.refused.c_str(), entered.response, tag.c_str());
        if (entered.response == 1) {
            api_->LeaveLobby(match_, state_.join_lobby);
        }
    } else if (callback == kLobbyMatchList && size >= 4 && list_ == 1) {
        std::uint32_t count = 0;
        std::memcpy(&count, param, sizeof count);
        int found = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            const u64 lobby = api_->LobbyAt(match_, static_cast<int>(i));
            const u64 host = std::strtoull(LobbyData(lobby, "owner").c_str(), nullptr, 10);
            if (host != 0 && host != state_.self && api_->HasFriend(friends_api_, host, kImmediateFriends)) {
                AddHost(lobby, host, false);
                ++found;
            }
        }
        FinishList(("the search found " + std::to_string(count) + ", " + std::to_string(found) + " a friend's").c_str());
    } else if (callback == kLobbyJoinRequested && size >= 16) {
        u64 ids[2];
        std::memcpy(ids, param, sizeof ids);
        invite_lobby_ = ids[0];
        invite_from_ = ids[1];
        std::fprintf(stderr, "steam: invited to lobby %llu by %llu\n", static_cast<unsigned long long>(ids[0]), static_cast<unsigned long long>(ids[1]));
    } else if (callback == kSessionRequest && size >= static_cast<int>(kIdentityBytes)) {
        // A message from someone new waits until its session is taken: a friend's while this copy hosts (the Hello then
        // decides), the host's this copy joined; no one else's.
        Identity who{};
        std::memcpy(who.bytes, param, kIdentityBytes);
        const u64  id = api_->GetId(&who);
        const bool take = ((listen_ || hosted_) && api_->HasFriend(friends_api_, id, kImmediateFriends)) || (state_.join == 2 && id == state_.join_host);
        if (take) {
            api_->Accept(messages_, &who);
        }
        std::fprintf(stderr, "steam: session with %llu %s\n", static_cast<unsigned long long>(id),
                     take ? "taken" : "refused (not a friend while hosting, nor the host joined)");
    }
}

// The one Steam send of the layer (netlint: here alone).
int SteamApi::Send(std::uint64_t to, const void *data, std::size_t size) {
    if (!up_) {
        return 0;
    }
    Identity who{};
    api_->SetId(&who, to);
    const int result = api_->SendTo(messages_, &who, data, static_cast<std::uint32_t>(size), kSendUnreliableNoNagle | kSendAutoRestart, 0);
    return result == 1 ? 1 : result == kLimitExceeded ? -1 : 0;
}

// The one Steam receive of the layer (netlint: here alone). SteamNetworkingMessage_t on x64: the data's address at 0, its
// size at 8, the sender's identity at 16.
bool SteamApi::Receive(std::vector<unsigned char> &out, std::uint64_t &from) {
    if (!up_) {
        return false;
    }
    void *message = nullptr;
    if (api_->ReceiveOn(messages_, 0, &message, 1) <= 0 || message == nullptr) {
        return false;
    }
    const auto  *bytes = static_cast<const unsigned char *>(message);
    const void  *payload = nullptr;
    std::int32_t length = 0;
    Identity     who{};
    std::memcpy(&payload, bytes, sizeof payload);
    std::memcpy(&length, bytes + 8, sizeof length);
    std::memcpy(who.bytes, bytes + 16, kIdentityBytes);
    from = api_->GetId(&who);
    out.clear();
    if (length > 0 && static_cast<std::size_t>(length) <= wire::pipe::kMaxBody - 8 && payload != nullptr) {
        const auto *first = static_cast<const unsigned char *>(payload);
        out.assign(first, first + length);
    }
    api_->Release(message);
    return true;
}

void SteamApi::CloseSession(std::uint64_t to) {
    if (!up_ || api_->CloseSession == nullptr) {
        return;
    }
    Identity who{};
    api_->SetId(&who, to);
    const bool closed = api_->CloseSession(messages_, &who);
    std::fprintf(stderr, "steam: session with %llu %s\n", static_cast<unsigned long long>(to), closed ? "closed (its player left)" : "not closed (none open)");
}

// SteamNetConnectionRealTimeStatus_t: the state at 0, the ping at 4, the share of packets that arrived here at 8 and there
// at 12 (0 to 1), bytes a second out at 20 and in at 28. SteamNetConnectionInfo_t: the relay's POP at 172, the flags at 440
// (16: relayed).
wire::pipe::Session SteamApi::SessionOf(std::uint64_t to) {
    wire::pipe::Session s;
    s.id = to;
    if (!up_ || api_->SessionInfo == nullptr) {
        return s;
    }
    Identity who{};
    alignas(8) unsigned char info[2048] = {};
    alignas(8) unsigned char status[512] = {};
    api_->SetId(&who, to);
    const int state = api_->SessionInfo(messages_, &who, info, status);
    s.state = static_cast<std::int8_t>(std::clamp(state, -1, 5));
    if (state < 1 || state > 3) {
        return s;
    }
    int           ping = 0, flags = 0;
    float         here = 0, there = 0, out_bps = 0, in_bps = 0;
    std::uint32_t pop = 0;
    std::memcpy(&ping, status + 4, 4);
    std::memcpy(&here, status + 8, 4);
    std::memcpy(&there, status + 12, 4);
    std::memcpy(&out_bps, status + 20, 4);
    std::memcpy(&in_bps, status + 28, 4);
    std::memcpy(&pop, info + 172, 4);
    std::memcpy(&flags, info + 440, 4);
    char relay[5] = {};
    int  letters = 0;
    for (int i = 0; i < 4; ++i) { // (a three-letter POP has a zero top byte: skipped, not taken for its end)
        const char c = static_cast<char>((pop >> (8 * (3 - i))) & 0xFF);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            relay[letters++] = c;
        }
    }
    char line[256];
    std::snprintf(line, sizeof line, "ping %d ms, packets arrived %.0f%% here and %.0f%% there, out %.0f KB/s, in %.0f KB/s, %s%s%s", ping, here * 100.0f,
                  there * 100.0f, out_bps / 1024.0f, in_bps / 1024.0f, (flags & 16) != 0 ? "relayed" : "direct", relay[0] != '\0' ? " by " : "", relay);
    s.line = line;
    return s;
}

} // namespace coop::helper
