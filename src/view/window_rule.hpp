// window_rule.hpp: what a choice on PC SETTINGS' Display page asks of the window, and where the windows of the copies on one PC
// go (DCO2-NEW-coop-s7-window-mode). Numbers alone: no game, no window (window-selftest.cpp). Jep, 2026-12-15.
// The port opens fullscreen when both sizes are 0, whatever Window mode says (Kazarov window.cpp Place; 0 x 0 is the Resolution
// row's "Desktop", and the port's default): so Windowed has a size of its own here, always.
#pragma once

#include <algorithm>
#include <iterator>

namespace coop {

// The three Display fields of config.json (video.fullscreen, video.width, video.height).
struct DisplayChoice {
    bool fullscreen = false;
    int  width = 0;
    int  height = 0;

    bool operator==(const DisplayChoice &) const = default;
    bool NoSize() const { return width <= 0 && height <= 0; }
};
struct WindowSpace { // a size, or the desktop's usable part
    int x = 0, y = 0, w = 0, h = 0;
};
struct WindowAt {
    int x = 0, y = 0;

    bool operator==(const WindowAt &) const = default;
};

// CONST. A window's first size, the largest that fits: DC1's 960 x 720 (netplay_local.cpp PrepareFolder), then the port's
// smaller ones; and the room its title bar and borders take.
inline constexpr WindowSpace kWindowSizes[] = {{0, 0, 960, 720}, {0, 0, 800, 600}, {0, 0, 640, 480}};
inline constexpr int         kWindowFrame = 48;

// A window's size on a desktop with this much room (0: not known, the first).
inline WindowSpace WindowedSize(int room_w, int room_h) {
    if (room_w <= 0 || room_h <= 0) {
        return kWindowSizes[0];
    }
    for (const WindowSpace &size : kWindowSizes) {
        if (size.w + kWindowFrame <= room_w && size.h + kWindowFrame <= room_h) {
            return size;
        }
    }
    return kWindowSizes[std::size(kWindowSizes) - 1];
}

// What a press on the Window mode row (mode_row) or the Resolution row comes to: before, the settings it was made on; chosen,
// the port's own step of them; window_full, whether the window is fullscreen now. Windowed with no size gets one; and the
// first press on a row that says Windowed over a fullscreen window gives the window, not the fullscreen it already is.
inline DisplayChoice DisplayChosen(const DisplayChoice &before, DisplayChoice chosen, bool mode_row, bool window_full, int room_w, int room_h) {
    if (mode_row && !before.fullscreen && before.NoSize() && window_full) {
        chosen.fullscreen = false;
    }
    if (!chosen.fullscreen && chosen.NoSize()) {
        const WindowSpace size = WindowedSize(room_w, room_h);
        chosen.width = size.w;
        chosen.height = size.h;
    }
    return chosen;
}

// Where window `number` (1 up) of `count` goes, each w by h with its frame: side by side in the middle of the room, in rows when
// the room is not wide enough for all; where not even two fit across, spread from the left edge to the right one.
inline WindowAt WindowSpot(const WindowSpace &room, int w, int h, int number, int count) {
    count = std::max(count, 1);
    const int at = std::clamp(number, 1, count) - 1;
    const int across = std::clamp(w > 0 ? room.w / w : 1, 1, count);
    if (across == 1 && count > 1) {
        return {room.x + std::max(room.w - w, 0) * at / (count - 1), room.y + std::max(room.h - h, 0) / 2};
    }
    const int rows = (count + across - 1) / across, row = at / across;
    const int x = room.x + std::max(room.w - across * w, 0) / 2 + at % across * w;
    const int spare = room.h - rows * h;
    return {x, spare >= 0 || rows == 1 ? room.y + std::max(spare, 0) / 2 + row * h : room.y + std::max(room.h - h, 0) * row / (rows - 1)};
}

} // namespace coop
