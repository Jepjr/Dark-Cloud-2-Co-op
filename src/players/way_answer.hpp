// way_answer.hpp: which answer of an event's question leads out of its place, by its script: the script is run ahead with that answer picked, its commands
// answered here (story_place.cpp AnswerLeadsOut), and it either asks for another place or a list of them, or it ends here. Jep, 2026-12-29.
// The numbers are the game's own of its script commands (event_func.hpp EVENT_EXT_*; held to them in story_place.cpp).
// Game-free: built into debug\build\selftest\way-answer-selftest.cpp, which runs the game's scripts by it.
#pragma once

#include <optional>

namespace coop::way {

constexpr int kPads = 1, kInterior = 6, kOutside = 7, kMapJump = 20, kFloorList = 61,
              kDungeon = 62, kEdit = 63, kDungeonMap = 68, kScript = 86, kInteriorAgain = 91, kCursor = 199,
              kWindowState = 217, kSetTop = 223, kGetTop = 224, kMenu = 509, kButton = 549;
constexpr int kFloorListMenu = 3, kWorldMenu = 13, kWorldMenuB = 19; // (menumain.hpp MENU_OPEN_*: a dungeon's floors, the world map)
constexpr int kFloorStart = 1000;                                    // (a dungeon's own script: its floor list)
constexpr int kConfirm = 1;                                          // (EVENT_BUTTON_CONFIRM)
constexpr int kShown = 2;                                            // (a window past its opening: message.luau wait_until_shown)
constexpr int kDown = 0x4000 | 0x2000, kUp = 0x1000 | 0x8000;        // (down and right, up and left: whichever way its window lists them)

struct AnswerAhead {
    int  line = 0;      // the answer, as the window counts its lines (ClsMes::select)
    int  at = -1;       // the line the script's cursor is on; -1: no question
    int  top = 0;       // the first answer's line
    bool given = false; // the question came, and has that answer
    bool out = false;   // it leads out

    // A command of the script's by its number, and its first two whole numbers. What it hears back; nothing: it is none of these.
    constexpr std::optional<int> Says(int command, int first, int second) {
        switch (command) {
            case kInterior:
            case kOutside:
            case kMapJump:
            case kFloorList:
            case kDungeon:
            case kEdit:
            case kDungeonMap:
            case kInteriorAgain:
                out = out || given;
                return std::nullopt;
            case kMenu:
                out = out || (given && (first == kFloorListMenu || first == kWorldMenu || first == kWorldMenuB));
                return std::nullopt;
            case kScript:
                out = out || (given && second == kFloorStart);
                return std::nullopt;
            case kCursor:
                at = second;
                return std::nullopt;
            case kSetTop:
                top = second;
                return std::nullopt;
            case kGetTop:
                return top;
            case kWindowState:
                return kShown;
            case kButton: {
                const bool pressed = first == kConfirm && (at < 0 || given || at == line); // (a message with no question: read on)
                given = given || (pressed && at >= 0);
                return pressed ? 1 : 0;
            }
            case kPads:
                return at < 0 || given ? -1 : at < line ? kDown : at > line ? kUp : 0;
            default:
                return std::nullopt;
        }
    }
};

} // namespace coop::way
