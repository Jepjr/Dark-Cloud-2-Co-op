// stands.hpp: the marks a copy leaves as it goes, for the line of one that stands still: lobby\stand_watch.cpp keeps them and says it
// (DC1's stall watch, netplay_internal.hpp StallWatch and coop_crashlog.cpp CoopStallSample). Jep, 2026-12-23.
// A mark is one store, no clock and no lock, so a player's copy has them too. Marks are string literals: the watch reads them from its
// own thread at any time. Nothing comes back from here that a step could read. With no watch (a module's selftest): nothing is done.
#pragma once

#include "coop/core/long_frame.hpp"

namespace coop::stands {

struct Marks {
    const char *(*mark)(const char *past) = nullptr; // the game's thread passed this; answers the mark before it, for Doing alone
    void (*card)(const char *past) = nullptr;        // ... or the renderer's thread did, in a window (render_thread async)
    void (*frame)(const char *past) = nullptr;       // a frame ended
    void (*start)() = nullptr;                       // the main loop's frame starts, on the game's thread
    void (*load)(bool starts) = nullptr;             // a load ends no frame, and is no stop
    void (*held)(bool on) = nullptr;                 // a test holds this copy on purpose
    void (*was)(During during) = nullptr;            // what goes on in this frame, and where: for the line of a long one (long_frame.hpp)
    void (*at)(const FramePlace &place) = nullptr;
};
// CONST: set as the game's units are initialised (lobby\stand_watch.cpp), before main and any thread of ours; never after.
inline Marks g_marks;

inline const char *Mark(const char *past) {
    return g_marks.mark != nullptr ? g_marks.mark(past) : nullptr;
}
inline void CardMark(const char *past) {
    if (g_marks.card != nullptr) {
        g_marks.card(past);
    }
}
inline void Frame(const char *past) {
    if (g_marks.frame != nullptr) {
        g_marks.frame(past);
    }
}
inline void FrameStart() {
    if (g_marks.start != nullptr) {
        g_marks.start();
    }
}
inline void Load(bool starts) {
    if (g_marks.load != nullptr) {
        g_marks.load(starts);
    }
}
inline void Held(bool on) {
    if (g_marks.held != nullptr) {
        g_marks.held(on);
    }
}
inline void Was(During during) {
    if (g_marks.was != nullptr) {
        g_marks.was(during);
    }
}
inline void At(const FramePlace &place) {
    if (g_marks.at != nullptr) {
        g_marks.at(place);
    }
}

// This thread is about to do `what`; the mark before it stands again at the end.
class Doing {
public:
    explicit Doing(const char *what) : was_(Mark(what)) {}
    ~Doing() { Mark(was_); }
    Doing(const Doing &) = delete;
    Doing &operator=(const Doing &) = delete;

private:
    const char *was_;
};

} // namespace coop::stands
