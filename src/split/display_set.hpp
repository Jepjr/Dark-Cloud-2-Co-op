// display_set.hpp: the one set of display settings of a split screen's window (s11-one-display; DC1's DCO-317, coop_split_view.ipp
// CopyDisplaySettings, SettingsChanged, SettingsPump). Jep, 2026-12-27. One window has one screen: what any pane's player changes on PC
// SETTINGS' Display page is every pane's and the window's, the last change holding, whoever made it. The set is config.json's own words
// ("video"), so nothing here knows the game: each side gives its config as the port writes it (ConfigSerialize) and takes the set into it.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace coop::split {

class Ring;

// CONST. Every key the port writes under config.json's "video", each the window's or each game's own, and why taking it never changes
// the step: every one is this PC's own in linked play already, where two players' differ. A key of the port's that is not here stops
// the build's selftest (display-selftest.cpp reads the port's config.cpp at the pin).
struct DisplayKey {
    const char *name;
    bool        shared;
    const char *why;
};
inline constexpr DisplayKey kDisplayKeys[] = {
    {"vsync", true, "how the window presents a picture already drawn"},
    {"max_fps", true, "how many pictures are drawn between two steps, never how many steps"},
    {"interpolation", true, "whether the pictures between two steps are blended from them"},
    {"width", true, "the window's size: a pane's game draws in its pane's"},
    {"height", true, "the same"},
    {"fullscreen", true, "the window's"},
    {"aspect", true, "where the finished frame is laid in the picture: the bars beside it"},
    {"ui_scale", true, "how large the HUD and menus are drawn"},
    {"text_font", true, "which letters are drawn and how far apart: a page of text ends where it did"},
    {"show_fps", true, "a counter drawn over the picture"},
    {"fps_detail", true, "that counter's words"},
    {"render_thread", false, "each process's own, read once at its start: a pane's game has none"},
};

// The set in a config's text, as a text; "" when that is no config.
std::string DisplayText(std::string_view config);
// That config's text with the set in it, all else as it was; unchanged when either is no config.
std::string WithDisplay(std::string_view config, std::string_view display);

// One side's part in it, a look at a time (a pane's game each frame, the window each frame): what changed here is said, what another
// side said since comes back to be taken. What is taken is not said again.
class DisplayShare {
public:
    // mine: this side's set now. writer: its view, or kViews for the window. first: the session starts with this one's.
    std::optional<std::string> Look(Ring &ring, int writer, bool first, const std::string &mine);

private:
    std::string   held_; // this side's set as said or taken last
    std::uint32_t seen_ = 0;
};

} // namespace coop::split
