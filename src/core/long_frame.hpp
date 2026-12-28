// long_frame.hpp: a frame that took over 100 ms, said in one line of the copy's own log: how long, where, and what was going on. Jep, 2026-12-28.
// A player who reports a hitch sends that log; before, the watch (lobby\stand_watch.cpp) spoke from 1,000 ms on. DC1's long tick
// (coop_perf.cpp kLongTicks, "longtick:") says its parts too: here one word, so no mark needs a clock.
//   long frame: <ms> ms in <place>, during <word>[; <n> more since the last line, the longest <ms> ms]
// The caller brings the clock, read once a frame; the text is made for a long frame alone. One thread's.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace coop {

// What was going on, the one that tells most last: a frame with two of them says the later.
enum class During : unsigned char { kNothingKnown, kSave, kJoin, kReturn, kLoad };

struct FramePlace {
    enum class Kind : unsigned char { kNone, kTown, kFloor };
    Kind kind = Kind::kNone;
    int  number = 0; // the town's map, or the dungeon
    int  floor = 0;
};

class LongFrame {
public:
    static constexpr std::int64_t kLongNs = 100'000'000;
    static constexpr std::int64_t kMinuteNs = 60'000'000'000;
    static constexpr int          kMost = 4;      // lines a minute,
    static constexpr int          kMostLoads = 2; // of them for loads, which players expect: a hitch after them still has its line

    void At(const FramePlace &place) { place_ = place; }
    void Was(During during) { during_ = std::max(during_, during); }
    void Drop() { dropped_ = true; } // held on purpose: nothing is said of this frame

    // The frame ends and the next begins. Its line, where one is due.
    std::optional<std::string> End(std::int64_t now_ns) {
        const std::int64_t took = began_ ? now_ns - *began_ : 0;
        const During       during = during_;
        const bool         dropped = dropped_;
        began_ = now_ns;
        during_ = During::kNothingKnown;
        dropped_ = false;
        if (took <= kLongNs || dropped) {
            return std::nullopt;
        }
        if (!minute_ || now_ns - *minute_ >= kMinuteNs) {
            minute_ = now_ns;
            said_ = loads_ = 0;
        }
        const bool load = during == During::kLoad;
        if (said_ >= kMost || (load && loads_ >= kMostLoads)) {
            unsaid_ += load ? 0 : 1;
            unsaid_worst_ = load ? unsaid_worst_ : std::max(unsaid_worst_, took);
            return std::nullopt;
        }
        ++said_;
        loads_ += load ? 1 : 0;
        return Line(took, during);
    }

private:
    static long long Ms(std::int64_t ns) { return static_cast<long long>(ns / 1'000'000); }

    std::string Line(std::int64_t took, During during) {
        static constexpr const char *kWords[] = {"nothing known", "a save", "a join", "a return", "a load"};
        char                         where[64] = "no place";
        if (place_.kind == FramePlace::Kind::kTown) {
            std::snprintf(where, sizeof where, "town %d", place_.number);
        } else if (place_.kind == FramePlace::Kind::kFloor) {
            std::snprintf(where, sizeof where, "dungeon %d floor %d", place_.number, place_.floor);
        }
        char line[200];
        std::snprintf(line, sizeof line, "long frame: %lld ms in %s, during %s", Ms(took), where, kWords[static_cast<int>(during)]);
        std::string text = line;
        if (unsaid_ > 0) {
            std::snprintf(line, sizeof line, "; %d more since the last line, the longest %lld ms", unsaid_, Ms(unsaid_worst_));
            text += line;
            unsaid_ = 0;
            unsaid_worst_ = 0;
        }
        return text;
    }

    std::optional<std::int64_t> began_;  // this frame,
    std::optional<std::int64_t> minute_; // and the minute whose lines are counted
    FramePlace                  place_;
    During                      during_ = During::kNothingKnown;
    bool                        dropped_ = false;
    int                         said_ = 0, loads_ = 0;
    int                         unsaid_ = 0; // loads aside
    std::int64_t                unsaid_worst_ = 0;
};

} // namespace coop
