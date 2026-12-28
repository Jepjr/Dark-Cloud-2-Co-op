// game_api.hpp: what present reaches of the game (plan.md 8.1 R6: the only file of present that includes a game header). Jep,
// 2026-12-20. split_view.cpp (a split screen view's copy of each shown picture, DC1's K016 readback): Kazarov's context g, its
// Image, Buffer, CreateBuffer, DestroyBuffer, Transition, ToRest, TransferSrc, SubmitUploadsAndWait, PreviousMainColor,
// RunOnRenderThread, RecordingCalls, Check, Vulkan; ClockSetUnbounded and ClockTickRate (platform\clock.hpp); for a copy the window
// started, InputInitForRun (its player's controller), AudioShutdown and AudioInit (its sound) and PortAutosave (a player's game). split_window.cpp (the window, which has no
// game): Kazarov's public gfx (textures, Draw2D, a display list drawn and presented, the read back), its window (WindowHandle,
// WindowPollEvents), its settings (Config, ConfigGet, ConfigChange, ConfigSerialize, ConfigParse; DisplayApply, DisplayPump, DisplayTakePumpSave, for a row DisplayUseWindow
// and DisplaySetOverrides), PathsSaveRoot (its save folder, for its panes') and InputShutdown. Both: SDL's window, events and controllers, as Kazarov's own files have them.
#pragma once

#include <gfx/context.hpp>
#include <gfx/gfx.hpp>
#include <SDL3/SDL.h>
#include "audio_init.hpp"
#include "platform/clock.hpp"
#include "platform/config.hpp"
#include "platform/display.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/input.hpp"
#include "platform/input_startup.hpp"
#include "platform/paths.hpp"
#include "platform/window.hpp"
