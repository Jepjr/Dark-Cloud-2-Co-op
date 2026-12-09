// sync-story/game_api.hpp: every game name the module uses (plan.md 8.1 R6: one listed surface). Jep, 2026-12-17.
// The town's door event: EditEvent (state, type, step, map_name, data), EDIT_EVENT_STATE_RUNNING, EDIT_EVENT_TYPE_DOOR,
// EDIT_DOOR_STEP_APPROACH, EDIT_EVENT_RESULT_CONTINUE and EDIT_EVENT_RESULT_END, FUNC_EVENT_CLOSE_DOOR (editevent.hpp; the object itself: editloop.hpp); GetMainScene,
// CScene's GetMainMapNo, GetCamera and active_camera, SearchMapNo; CCameraControl's CancelRotBack.
#pragma once

#include "cameracontrol.hpp"
#include "editevent.hpp"
#include "editloop.hpp"
#include "mainloop.hpp"
#include "mapselect.hpp"
