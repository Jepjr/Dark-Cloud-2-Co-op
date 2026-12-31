// zone.hpp: our own parts on Tracy's timeline, beside the game's zones (debug\test\measure\timeline.py). Jep, 2026-12-30.
// COOP_ZONE("link: a state put in") as a block's first line: its time from there to the block's end, with file and line. Never inside a
// loop over bodies or bytes. A zone ends on the thread it began on: none over a call that changes the game's cooperative thread.
// COOP_SAY(text): a word at this moment of the timeline (a std::string expression, made only while a profiler is connected).
// Tracy is the game's library, which most modules may not reach (dllshape): they call through the hooks here, and testhooks\frame_parts.cpp
// alone sets them to Tracy's. Without them, or with no profiler connected, a zone is a read and a call at most.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace coop::zone {

struct Place { // (as Tracy's ___tracy_source_location_data, which it is given as: frame_parts.cpp holds the two alike)
    const char   *name, *function, *file;
    std::uint32_t line, color;
};
struct Open { // a zone begun, as Tracy knows it
    std::uint64_t held[3] = {};
    bool          on = false;
};
struct Hooks {
    bool (*connected)() = nullptr;
    void (*begin)(const Place *place, Open *open) = nullptr;
    void (*end)(const Open &open) = nullptr;
    void (*say)(const char *text, std::size_t size) = nullptr;
};
// CONST: set as the game's units are initialised (testhooks\frame_parts.cpp), before main and any thread of ours; never after.
inline Hooks g_hooks;

inline bool Connected() {
    return g_hooks.connected != nullptr && g_hooks.connected();
}

class Scope {
public:
    explicit Scope(const Place *place) {
        if (g_hooks.begin != nullptr) {
            g_hooks.begin(place, &open_);
        }
    }
    ~Scope() {
        if (open_.on) {
            g_hooks.end(open_);
        }
    }
    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;

private:
    Open open_;
};

} // namespace coop::zone

#define COOP_ZONE(name)                                                                            \
    static constexpr coop::zone::Place coop_zone_place{name, __func__, __FILE__, __LINE__, 0};     \
    const coop::zone::Scope            coop_zone(&coop_zone_place)
#define COOP_SAY(text)                                             \
    do {                                                           \
        if (coop::zone::Connected()) {                             \
            const std::string coop_said = (text);                  \
            coop::zone::g_hooks.say(coop_said.data(), coop_said.size()); \
        }                                                          \
    } while (false)
