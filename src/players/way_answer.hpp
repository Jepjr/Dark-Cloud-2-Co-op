// way_answer.hpp: which answer of an event's question leads out of its place, by its script: the script is run ahead with that answer picked, its commands
// answered here (story_place.cpp AnswerOf), and it either asks for another place or a list of them, or it ends here. Jep, 2026-12-29.
// The numbers are the game's own of its script commands (event_func.hpp EVENT_EXT_*; held to them in story_place.cpp).
// Game-free: built into debug\build\selftest\way-answer-selftest.cpp, which runs the game's scripts by it.
#pragma once

#include <algorithm>
#include <iterator>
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

// The commands that touch nothing but their player's own: what they read, its words, its body, its camera, its screen's fade, an effect of its own. All that
// the ways out and the jump gates do up to an answer that leads out, or to their end (every script of the game read; the fast test holds each to it). Any
// other makes the event everyone's from that answer on: a scene, a lift that moves for all.
constexpr int kAlone[] = {
    3, 8, 11, 12, 14, 16, 25, 33, 52, 53, 72, 74, 80, 81, 94, 96, 100, 103, 104, 105, 106, 117,            // sticks, the event's start and end, its stack, what it reads of the save, fade, a body's place, motion and show
    192, 193, 195, 197, 198, 208, 212, 213, 214, 220, 226, 229,                                            // its words
    404, 451, 452, 455, 462, 463, 464, 465, 536, 540, 559, 564, 565, 588, 602, 603, 700, 716, 1012, 1075, // the camera's and the body's walk, what they read, its sound
    1076, 1086, 1100, 1101, 1102, 1103, 1104, 1107, 1206, 1222,                                            // its effect
};
constexpr int kCount = 15, kGateCount = 13; // (set_save_counter: the gate that is asked, noted before its question: event_slot.cpp SaveMarks)

struct AnswerAhead {
    int  line = 0;      // the answer, as the window counts its lines (ClsMes::select)
    int  at = -1;       // the line the script's cursor is on; -1: no question
    int  top = 0;       // the first answer's line
    bool given = false; // the question came, and has that answer
    bool out = false;   // it leads out
    bool more = false;  // before it leads anywhere it does what is not its player's alone (kAlone)

    // A command of the script's by its number, and its first two whole numbers. What it hears back; nothing: it is none of these.
    constexpr std::optional<int> Says(int command, int first, int second) {
        const std::optional<int> value = Hears(command, first, second);
        const bool               known = value || command == kCursor || command == kSetTop || command == kButton;
        more = more || !(known || out || (command == kCount && first == kGateCount) || std::ranges::find(kAlone, command) != std::end(kAlone));
        return value;
    }

private:
    constexpr std::optional<int> Hears(int command, int first, int second) {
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
