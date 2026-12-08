// steam_check.hpp: whether this copy can play over Steam, looked at without starting Steam or loading its library (the game
// never does; the Steam helper does, steam.hpp). Jep, 2026-12-09. Three things: the helper beside the game, steam_api64.dll
// where the helper loads it (SteamApiPath), and Steam running: Steam's own record of its process (the ActiveProcess pid under
// HKEY_CURRENT_USER) naming a process that is alive (Steam leaves its last pid behind when it was ended). Valve's sample app
// (AppID 480) need not be installed: the helper sets the AppID itself. No state is kept here: the asker looks again when it
// wants a fresh answer (every two seconds while a screen shows it). Nothing here is read by the step.
// DC1's steam_check.* (reuse.md: take); changed: the helper looked for too, the places as arguments, no cached statics.
#pragma once

#include <string>

#include "coop/transport/steam.hpp"

namespace coop::transport {

inline constexpr const wchar_t *kSteamActiveProcess = L"Software\\Valve\\Steam\\ActiveProcess";

struct SteamCheck {
    bool         helper = false;  // dc2steam.exe where SteamHelper::Start looks
    bool         lib = false;     // steam_api64.dll where the helper loads it
    bool         running = false; // Steam running
    std::wstring lib_path;
    bool         ready() const {
        return helper && lib && running;
    }
    // One short line for the screen and the log: "Steam: ready", or the first thing missing and the one thing to do.
    std::string Line() const;
};

// The three, as they are now. `active_process`: the key under HKEY_CURRENT_USER whose "pid" names Steam's process.
SteamCheck LookAtSteam(const SteamOptions &options, const wchar_t *active_process = kSteamActiveProcess);

// Whether a process of that id is running now (0: no).
bool ProcessAlive(unsigned long pid);

} // namespace coop::transport
