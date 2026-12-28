// game_api.hpp: the game routines and globals lobby uses (plan.md 8.1 R6: the only file of lobby that includes a game header).
// Jep, 2026-12-09. hello_fill.cpp (this copy's Hello): LanguageCode (mainloop.hpp), ConfigGet and Config's game.* settings
// with kSphedaHandicapMax (platform\config.hpp), datapacks::Root and Base (platform\datapacks.hpp), the packs' mounts (platform\vfs.hpp, hello_packs.ipp), nlohmann::json for data.json,
// luau_runtime::ModuleForScript (luau_runtime.hpp: asked once, so the game finds its scripts and CoopSeamScripts is told them), PathsDisplay.
// room.cpp (SessionLine, SessionLogFile): CT_LOG_INFO, LogFilePath (log\log.hpp). profiles.cpp (the host's profiles beside config.json): PathsSaveRoot,
// FilesRead, nlohmann::json. small_files.cpp (this copy's own small files): FilesWrite.
// log_sink.cpp (every log line of ours, core\log_line.hpp): CT_LOG_INFO, LogFlush (log\log.hpp).
// card_lost.cpp (a lost graphics device says why, s8-card-hang): Kazarov's renderer context g and its Fatal (gfx\context.hpp), Vulkan.
#pragma once

#include "log/log.hpp"
#include "luau_runtime.hpp"
#include "mainloop.hpp"
#include "platform/config.hpp"
#include "platform/datapacks.hpp"
#include "platform/files.hpp"
#include "platform/input.hpp" // local_seats.cpp: InputGetPad, the kInput buttons (each controller by itself)
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>
#include "platform/paths.hpp"
#include "platform/vfs.hpp"
#include "save_slots.hpp"

// MoonFactory's port, in a build made with it (build.ps1 -MoonFactory; hello_mods.ipp: the mods it runs, for this copy's Hello).
#if __has_include("moonmod/runtime.hpp")
#define COOP_MOONFACTORY 1
#include "moonmod/runtime.hpp"
#endif

#include <gfx/context.hpp>
#include <nlohmann/json.hpp>
