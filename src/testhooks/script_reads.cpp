// script_reads.cpp: a row's pad script read at the link's first delay (s7-input-delay; DC1 coop-loadcause ScriptReads ported:
// netplay_commands.ipp:424-436 ScriptReads, 472-490 ScriptInputFor, netplay_tick.ipp:627-629). Jep, 2026-12-14.
// Test hook only: with no saved moment's pads installed (moment.cpp LoadAnchor) nothing here runs; a player has no script.
// A copy gives its own input for frame next + its delay, and its delay follows its trips (session delay.hpp). With the setting's
// 2 frames for good (main before s7-input-delay) a row's scripted press at its tick t reached the step at frame t + 2 on every
// run; with a delay that follows the PC it reaches it at t + 1 on a quiet PC and t + 3 on a loaded one, and a row's result can
// follow the PC's load (DC1: x-p2-lock-cam's floor came from the Cross at its floor select, delay 3 built the floor its check
// passed on, 4 another: train 51 land 8 and 9). So the moment's pad script, kept here as it was installed, is installed again
// each time the copy's delay changes, later by the frames its delay is under the link's first (sooner by those it is over):
// the game's own read of it (port main.cpp PumpHost's InputScriptApply, then CGamePad::UpDate) gives frame F the script's
// frame F - the first delay at any delay, as DC1's ScriptInputFor. Never back (DC1 coop-v03pt2-g9): the script moves later a
// frame at most each frame, so the frame read after a shrink is the one read before it, never one before that.
// DC2 differs: DC1 read its script for each frame it gave, two on a growth; DC2's read is the game's one pad pass a frame, so
// the frame a growth passes over keeps the input before it, as a player's does (session Lockstep::Input): a press that starts
// on the script's frame for it reaches the step a frame later.
// The twin script-follows-reads (DC1's): the script stays where it was installed, each press at the copy's delay of its read.
// Lines (stderr, the copy's log): "row: script shift=<frames> delay=<d> first=<d> frame=<game frame>" each time it moves.
//
// A row's presses that wait for what its copy's log says (s9-jump-apart; the lobby row's "@event" parts, lobby_row.cpp
// ReadPresses, for a moment's row). Jep, 2026-12-17. Without DC2_ROW_PRESSES<copy> nothing here runs.
// DC2_ROW_PRESSES<copy>="@row <regex>\n<frame> <pad> <button>\n..." the copy's pad lines in parts: each part after its anchor, its frames
// counted from the frame after a line of DC2_ROW_LOG with those words, said since the part before it began. One part at a time, the next no
// sooner than the last line of the one before. They take the place of the moment's pad lines still to come: a row's plain pads come first.
// Lines (DC2_ROW_LOG): "row: presses part=<n> frame=<game frame>" as a part begins.
//
// A row's setups and cable pulls that wait the same way (s14-place-after-line; DC1 input_anchors "@event": a line of one copy's own log, frames
// counted from it). In a tick's place:
//   "@<copy>/<regex>/+<n>:<player>:<value>"  DC2_ROW_PLACE*, DC2_ROW_HIT, DC2_ROW_DOOR, DC2_ROW_OWN (its <what> for <value>): <n> of the setup's clock after a line of copy <copy>'s row log with those
//                                           words. Every copy acts in the same link frame: that copy alone sees its line, and tells the others the
//                                           frame in its run folder ("anchor-<list>-<k>"). <n> is kLeastAfter or more (none: kLeastAfter), past the
//                                           most the others can be ahead of what they were told (the lockstep's input delay).
//   "<c>:@/<regex>/+<n>:<ms>"                DC2_ROW_CABLE: <n> row ticks after a line of copy c's own log (its own cable, so nobody is told).
// A list's waits are waited in order, each looking past the line the one before matched. A regex has no '/'. A wait not over at the row's last
// tick: "row: placed never: ...". The twin anchor-at-start: a wait is over at <n> from the row's start, as a fixed tick.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/link/link.hpp"
#include "coop/session/lockstep.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"

namespace {

// LOCAL, lifetime: process. The moment's pad script as moment.cpp installed it, the link's first delay, and how many frames
// later than that the script now installed is.
struct ScriptReads {
    std::optional<InputScript> script;
    int                        first = -1; // the link's delay at its first frame linked (its setting: the start's)
    int                        shift = 0;
};
ScriptReads g_script_reads;

struct Part {
    std::regex  anchor;
    InputScript script;
    long long   last = 0;
};

// LOCAL, lifetime: process. The copy's parts, the next of them, when the one before ends, and how far the copy's log is read.
struct RowPresses {
    bool              read = false;
    std::vector<Part> parts;
    std::size_t       next = 0;
    long long         end = 0;
    std::string       log;
    std::streamoff    at = 0;
};
RowPresses g_row_presses;

void Refuse(const std::string &why) { // (a row's own mistake: said, never pressed in part)
    std::fprintf(stderr, "row: presses: %s\n", why.c_str());
    std::_Exit(2);
}

void Read(RowPresses &presses) {
    presses.read = true;
    const char *const text = std::getenv(("DC2_ROW_PRESSES" + std::to_string(coop::testhooks::ThisCopy())).c_str());
    const char *const log = std::getenv("DC2_ROW_LOG");
    if (text == nullptr || *text == '\0') {
        return;
    }
    if (log == nullptr || *log == '\0') {
        Refuse("no DC2_ROW_LOG to wait on");
    }
    presses.log = log;
    std::vector<std::string> pads;
    std::istringstream       lines{std::string(text)};
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind("@row ", 0) == 0) {
            presses.parts.push_back(Part{std::regex(line.substr(5)), {}, 0});
            pads.emplace_back();
        } else if (pads.empty()) {
            Refuse("a pad line before the first @row");
        } else {
            pads.back() += line + '\n';
        }
    }
    for (std::size_t i = 0; i < pads.size(); ++i) {
        Part       &part = presses.parts[i];
        std::string why;
        if (!InputScriptParse(pads[i], part.script, why)) {
            Refuse("part " + std::to_string(i + 1) + ": " + why);
        }
        for (const InputScriptStep &step : part.script.steps) {
            part.last = std::max<long long>(part.last, step.frame);
        }
    }
}

// The whole lines the copy's log has since the last one read, up to and with the one that has the anchor: true when there is one.
bool Said(const std::string &path, std::streamoff &at, const std::regex &anchor) {
    std::ifstream log(path, std::ios::binary);
    log.seekg(at);
    for (std::string line; std::getline(log, line) && !log.eof();) {
        at += static_cast<std::streamoff>(line.size()) + 1;
        if (line.rfind("row: placed never: ", 0) != 0 && std::regex_search(line, anchor)) { // (that line has a wait's own words)
            return true;
        }
    }
    return false;
}

constexpr long long kLeastAfter = coop::session::kMaxDelay + 2;

struct Wait {
    std::string list, pattern;
    std::regex  regex;
    int         copy = 0;   // whose log says the line
    int         index = 0;  // among its list's
    long long   after = 0;
    long long   due = -1;   // the clock it is over at; -1: its line not seen or told yet
    bool        fired = false;
};

// LOCAL, lifetime: process. The row's waits, where each list's log reading stands, and whether the never-over ones are said.
struct Waits {
    std::vector<Wait>                                        all;
    std::vector<std::pair<std::string, std::streamoff>>      read;
    bool                                                     said_never = false;
};
Waits g_waits;

std::filesystem::path WaitFile(const Wait &wait) {
    const char *const log = std::getenv("DC2_ROW_LOG");
    return std::filesystem::path(log).parent_path().parent_path() / std::to_string(wait.copy) / ("anchor-" + wait.list + "-" + std::to_string(wait.index));
}

void SayRow(const std::string &line) {
    std::fprintf(stderr, "%s\n", line.c_str());
    const char *const log = std::getenv("DC2_ROW_LOG");
    if (std::FILE *file = log != nullptr ? std::fopen(log, "a") : nullptr; file != nullptr) {
        std::fprintf(file, "%s\n", line.c_str());
        std::fclose(file);
    }
}

std::streamoff &ReadUpTo(const std::string &list) {
    for (auto &[name, at] : g_waits.read) {
        if (name == list) {
            return at;
        }
    }
    return g_waits.read.emplace_back(list, 0).second;
}

} // namespace

namespace coop::testhooks {

int RowWaitRead(const char *&text, const char *list, int own_copy) {
    const char *at = text + 1; // (past '@')
    Wait        wait;
    wait.list = list;
    for (; *at >= '0' && *at <= '9'; ++at) {
        wait.copy = wait.copy * 10 + (*at - '0');
    }
    const char *const open = *at == '/' ? at + 1 : nullptr;
    const char *const shut = open != nullptr ? std::strchr(open, '/') : nullptr;
    const bool        shared = own_copy == 0;
    if (shared && std::strncmp(list, "DC2_ROW_PLACE", 13) != 0 && std::strcmp(list, "DC2_ROW_HIT") != 0 && std::strcmp(list, "DC2_ROW_OWN") != 0 && std::strcmp(list, "DC2_ROW_DOOR") != 0) {
        Refuse(std::string(list) + ": this list cannot wait on a line (PLACE*, HIT, OWN, DOOR and CABLE can): " + text);
    }
    if (shut == nullptr || (shared && wait.copy == 0) || (!shared && wait.copy != 0 && wait.copy != own_copy) || std::getenv("DC2_ROW_LOG") == nullptr) {
        Refuse(std::string(list) + ": a wait is '@<copy>/<regex>/+<n>:' (a cable's '@/<regex>/+<n>:', its own copy's log): " + text);
    }
    wait.copy = shared ? wait.copy : own_copy;
    wait.pattern.assign(open, shut);
    wait.regex = std::regex(wait.pattern);
    at = shut + 1;
    wait.after = shared ? kLeastAfter : 0;
    if (*at == '+') {
        char *end = nullptr;
        wait.after = std::strtoll(at + 1, &end, 10);
        at = end;
    }
    if (*at != ':' || (shared && wait.after < kLeastAfter)) {
        Refuse(std::string(list) + ": '+<n>' then ':', n " + std::to_string(kLeastAfter) + " or more for a setup: " + text);
    }
    for (const Wait &before : g_waits.all) {
        wait.index += before.list == wait.list ? 1 : 0;
    }
    text = at + 1;
    g_waits.all.push_back(std::move(wait));
    if (g_waits.all.size() == 1) {
        std::atexit(RowWaitsNever); // (a copy that ends by itself before its last tick says them too)
    }
    return static_cast<int>(g_waits.all.size() - 1);
}

bool RowWaitDue(int id, long long now) {
    Wait &wait = g_waits.all[static_cast<std::size_t>(id)];
    if (wait.due < 0) {
        if (SwitchOn(TestSwitch::kAnchorAtStart)) {
            wait.due = wait.after;
        } else if (wait.copy == ThisCopy()) {
            for (const Wait &before : g_waits.all) {
                if (before.list == wait.list && before.index < wait.index && before.due < 0) {
                    return false;
                }
            }
            if (Said(std::getenv("DC2_ROW_LOG"), ReadUpTo(wait.list), wait.regex)) {
                wait.due = now + wait.after;
                const std::filesystem::path file = WaitFile(wait);
                std::filesystem::path       part = file;
                part += ".part";
                std::ofstream(part) << wait.due;
                std::error_code error; // (a cable's too: nobody reads it)
                std::filesystem::rename(part, file, error);
                if (error) {
                    Refuse("cannot tell the other copies: " + error.message());
                }
                SayRow("row: wait over " + wait.list + " #" + std::to_string(wait.index) + " due=" + std::to_string(wait.due));
            }
        } else if (std::ifstream told(WaitFile(wait)); told >> wait.due) {
            if (wait.due < now) { // (a copy cut off or catching up: it would act on another frame than the rest)
                Refuse(wait.list + " #" + std::to_string(wait.index) + " was told late: due=" + std::to_string(wait.due) + " now=" + std::to_string(now));
            }
        }
    }
    wait.fired = wait.fired || (wait.due >= 0 && now >= wait.due);
    return wait.fired;
}

void RowWaitsNever() {
    if (g_waits.said_never) {
        return;
    }
    g_waits.said_never = true;
    for (const Wait &wait : g_waits.all) {
        if (!wait.fired) {
            SayRow("row: placed never: " + wait.list + " #" + std::to_string(wait.index) + " waited for /" + wait.pattern + "/ of copy " +
                   std::to_string(wait.copy) + (wait.due < 0 ? " (the line never came)" : " (due=" + std::to_string(wait.due) + ", not reached)"));
        }
    }
}

void ScriptReadsKeep(const InputScript &script) {
    g_script_reads = ScriptReads{};
    g_script_reads.script = script;
}

void ScriptReadsFrame(int frame) {
    RowPressesFrame(frame); // (first: a part it puts in is kept here, and moved by the link's delay as any other)
    ScriptReads &reads = g_script_reads;
    if (!reads.script) {
        return;
    }
    const link::Now now = link::Status();
    if (!now.linked) {
        return;
    }
    if (reads.first < 0) {
        reads.first = now.delay;
    }
    // (the next frame's delay, its Take's: later by a frame at most each frame, so never a frame read again before one read)
    const int want = SwitchOn(TestSwitch::kScriptFollowsReads) ? 0 : std::min(reads.first - now.delay, reads.shift + 1);
    if (want == reads.shift) {
        return;
    }
    InputScript moved = *reads.script;
    for (InputScriptStep &step : moved.steps) {
        step.frame += want;
    }
    InputScriptInstall(std::move(moved));
    InputScriptApply(frame);
    reads.shift = want;
    std::fprintf(stderr, "row: script shift=%d delay=%d first=%d frame=%d\n", want, now.delay, reads.first, frame);
}

void RowPressesFrame(int frame) {
    RowPresses &presses = g_row_presses;
    if (!presses.read) {
        Read(presses);
    }
    if (presses.next >= presses.parts.size() || frame < presses.end || !Said(presses.log, presses.at, presses.parts[presses.next].anchor)) {
        return;
    }
    InputScript script = std::move(presses.parts[presses.next].script);
    for (InputScriptStep &step : script.steps) {
        step.frame += frame + 1;
    }
    presses.end = frame + 1 + presses.parts[presses.next].last;
    ++presses.next;
    ScriptReadsKeep(script); // (kept for the link's delays from here on, as the moment's own: script_reads.cpp)
    InputScriptInstall(std::move(script));
    InputScriptApply(frame);
    if (std::FILE *log = std::fopen(presses.log.c_str(), "a"); log != nullptr) {
        std::fprintf(log, "row: presses part=%zu frame=%d\n", presses.next, frame);
        std::fclose(log);
    }
}

} // namespace coop::testhooks
