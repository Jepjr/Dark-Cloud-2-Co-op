// hello_row.cpp: the Hello rows' two copies (debug\test\tests\test_hello.py; s7-hello, design-principles C5). Jep, 2026-12-09.
// Test hook only: with DC2_HELLO_ROW unset nothing here runs.
//   DC2_HELLO_LATE=1      copy 2 asks only once copy 1 says it waits past its own ticks (hello-waits.txt) or its copy is gone: a joiner that boots after them. Both copies then end on events
//                         (HelloRowEnds): the host once its joiner answered or is gone, a late joiner once it answered or the host is gone.
//   DC2_HELLO_ROW=<mode>  copy 1 hosts: at the row's first tick (the twins act from it) it opens its session's link alone (player 1, no
//                         copy elsewhere: link::Open, which puts its Hello on its Endpoint, the product's one way) on the first
//                         free port of its range (transport PortsOfCopy(1), loopback), taken at its start and said in port.txt
//                         then (RowPortSay: before copy 2 asks). Copy 2, once that port is said, asks it from an Endpoint of
//                         its own (link::HelloAsk on PortsOfCopy(2)) and judges the answer against its own Hello
//                         (lobby::OwnHello), made different by the mode before the ask:
//     same                 none: its own Hello as it is
//     <axis>               release, build, region, language, data, mods, math, settings: that axis alone (the release a word
//                          longer, the build another commit, the disc's region swapped, the next language, a digest's first
//                          byte, one pack more, the math mode swapped, More monsters turned)
//                          settings: two joiners on copy 2 too. Once the host answered the first it changes its own More
//                          monsters as its page does (players ChangeSessionSetting: its command), in force; the second, with
//                          the true Hello, asks once go.txt is in copy 2's folder
//     game-mods            its Hello with one MoonFactory mod more, planted (the test PC's build has no MoonFactory: no real mod is run)
//     scripts              its Hello as it is, and copy 2 does run other scripts: from its start the game takes them from a folder
//                          of the copy's own (scripts\, the game's own SetScriptsRoot), the exe's scripts with one changed (kChanged)
//     pack-same, pack-value, pack-unread
//                          its Hello as it is, and each copy loads a datapack of its own, row-pack (HelloRowPack, lang_data_row.cpp): of the same
//                          values, of one value changed, or one copy 2 cannot open
//     open                 two joiners on copy 2: the first differs in region and is refused; once it is, a second one (its own
//                          Endpoint, the next port) asks with the true Hello: the host still hears and answers it
// The host's end (HelloRowEnds): copy 2 leaves hello-pid.txt at its start and hello-done.txt once its last verdict is in (or its row ends);
// copy 1 ends only after one of them says so, however late copy 2 began (a host that ended on its own 600 ticks was gone before a
// joiner that booted 3 s later asked: landing 00639332660299226115-80036). Past its ticks the host says nothing more while it waits,
// so a joiner that never answers ends the row at the runner's no-byte watch (HANG), never a silent end of the host.
// "row: hello host changed more_monsters=<v> tick=<t>" (settings: the change in force on the host's copy).
// Lines (DC2_ROW_LOG): each copy first "row: hello own copy=<c> region=<PAL|USA> packs=<n> math=<mode> language=<n> build=<b>"
// (its own Hello as the game filled it), copy 1 "row: hello host open port=<p>" (or "row: hello failed <why>"), every 100th
// tick and at the end "row: hello host tick=<t> answers=<n> unanswered=<n> linked=<0|1>"; copy 2 "row: hello asking joiner=<j>
// port=<p> mode=<m>",
// (pack-*) each copy "row: hello pack kind=<folder|zip> files=<n> planted=<0|1> mounted=<0|1>" before its own Hello,
// (scripts) "row: hello scripts files=<n> changed=<name|none>" at copy 2's start,
// each verdict "row: hello verdict joiner=<j> same=<0|1> axes=<a,b|-> asks=<n> text=<the plain words>", then "row: hello lobby
// verdicts=<n> refusals=<n> axes=<a,b|->" (what the lobby module holds: the reason codes).
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>

#include "coop/core/switches.hpp"
#include "coop/link/hello_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/session/hello.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/transport/socket.hpp"

namespace {

using coop::session::Axis;

constexpr int kOpenAsks = 2; // the open and settings modes' joiners on copy 2 (a differing one, then a matching one)

// LOCAL, lifetime: process. The row's own bookkeeping: its mode, its joiners and what it said.
struct HelloRow {
    bool                                   configured = false;
    std::string                            mode;          // DC2_HELLO_ROW
    bool                                   started = false;
    int                                    asking = 0;    // copy 2's joiner asking now (1..kOpenAsks), 0: none
    bool                                   asked = false; // copy 2's first ask made (once the host's port is said)
    std::unique_ptr<coop::link::HelloAsk>  asks[kOpenAsks];
    bool                                   go = false;    // copy 2's second joiner waits for go.txt (settings)
    int                                    more = -1;     // copy 1's More monsters as it asked to change it (settings), -1: not yet
    bool                                   changed = false; // ... and said in force
    coop::session::Hello                   mine;          // the asking joiner's own Hello
    long long                              ticks = 0;     // DC2_ROW_TICKS: the host's own count, which it no longer ends on alone
    bool                                   ran = false;   // the host's note that its ticks are done is written
    bool                                   late = false;  // DC2_HELLO_LATE=1: copy 2 asks only once the host's ticks are done
    int                                    waited = 0;    // lines said past it
    std::FILE                             *log = stderr;
    std::unique_ptr<coop::transport::Endpoint> endpoint; // copy 1's, open from its start; its link takes it at the row's tick 1
    std::string                            endpoint_why;  // ... or why it did not open
};
HelloRow g_hello_row;

void Say(const std::string &line) {
    std::fprintf(g_hello_row.log, "%s\n", line.c_str());
    std::fflush(g_hello_row.log);
}

// This copy's own Hello, waited for: the row's copy has no title before it, where a player's copy reads its scripts.
coop::session::Hello Own() {
    for (;;) {
        if (const std::optional<coop::session::Hello> own = coop::lobby::OwnHello()) {
            return *own;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void Configure() {
    if (g_hello_row.configured) {
        return;
    }
    g_hello_row.configured = true;
    const char *mode = std::getenv("DC2_HELLO_ROW");
    g_hello_row.mode = mode != nullptr ? mode : "";
    g_hello_row.late = std::getenv("DC2_HELLO_LATE") != nullptr && std::string(std::getenv("DC2_HELLO_LATE")) == "1";
    if (const char *ticks = std::getenv("DC2_ROW_TICKS"); ticks != nullptr) {
        g_hello_row.ticks = std::atoll(ticks);
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); !g_hello_row.mode.empty() && log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_hello_row.log = file;
        }
    }
    if (g_hello_row.mode == "scripts" && coop::testhooks::ThisCopy() == 2) {
        Say("row: hello scripts " + coop::testhooks::HelloRowOwnScripts());
    }
    if (!g_hello_row.mode.empty() && coop::testhooks::ThisCopy() == 1) {
        coop::transport::Options options;
        options.ports = coop::transport::PortsOfCopy(1);
        options.loopback_only = true;
        options.shape = coop::transport::LinkShapeFromSwitches();
        g_hello_row.endpoint = coop::transport::Endpoint::Open(options, &g_hello_row.endpoint_why);
        if (g_hello_row.endpoint) {
            coop::testhooks::RowPortSay(g_hello_row.endpoint->port());
        }
    }
}

std::string AxesText(const bool *axes) {
    std::string text;
    for (int a = 0; a < static_cast<int>(Axis::kCount); ++a) {
        if (axes[a]) {
            text += (text.empty() ? "" : ",") + std::string(coop::session::AxisName(static_cast<Axis>(a)));
        }
    }
    return text.empty() ? "-" : text;
}

// This copy's own Hello, made to differ on one axis (the mode's name), or as it is.
coop::session::Hello Differing(const std::string &axis) {
    using coop::session::MathMode;
    using coop::session::Region;
    coop::session::Hello hello = Own();
    if (axis == "release") {
        hello.release += "-row";
    } else if (axis == "build") {
        hello.build = hello.build == "0000000" ? "1111111" : "0000000";
    } else if (axis == "region") {
        hello.region = hello.region == Region::kPal ? Region::kUsa : Region::kPal;
    } else if (axis == "language") {
        hello.language = static_cast<std::uint8_t>((hello.language + 1) % 8);
    } else if (axis == "data") {
        hello.data[0] ^= 1u;
    } else if (axis == "mods") {
        ++hello.packs;
        hello.mods[0] ^= 1u;
    } else if (axis == "game-mods") {
        std::vector<coop::session::HelloMod> mods = hello.game_mods.mods;
        coop::session::HelloMod              more;
        more.id = "row.one-more";
        more.name = "One More";
        more.version = "1.0.0";
        mods.push_back(more);
        hello.game_mods = coop::session::GameModsOf(std::move(mods));
    } else if (axis == "math") {
        hello.math = hello.math == MathMode::kRuntimeFma3 ? MathMode::kRuntimePlain : MathMode::kRuntimeFma3;
    } else if (axis == "settings") {
        int &more = hello.settings[static_cast<int>(coop::session::StepSetting::kMoreMonsters)];
        more = more != 0 ? 0 : 1;
    }
    return hello;
}

void Host() {
    coop::link::Start start;
    const auto one = coop::PlayerNo::FromNumber(1);
    start.own = coop::wire::PlayerSet::Of(*one);
    start.session = start.own;
    std::string why = g_hello_row.endpoint_why;
    const int   port = g_hello_row.endpoint ? g_hello_row.endpoint->port() : 0;
    if (!g_hello_row.endpoint || !coop::link::Open(start, std::move(g_hello_row.endpoint), &why)) {
        Say("row: hello failed " + why);
        return;
    }
    Say("row: hello host open port=" + std::to_string(port));
}

bool CopyGone(int copy) {
    const std::optional<std::string> pid = coop::testhooks::RowNoteOf(copy, "hello-pid.txt");
    if (!pid) {
        return false; // that copy has not said it started
    }
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(std::atoi(pid->c_str())));
    if (process == nullptr) {
        return true; // no such process: that copy is gone
    }
    const bool gone = WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
    CloseHandle(process);
    return gone;
}

// False until the host's copy said its port (asked again the next frame).
bool Ask(int number) {
    const std::optional<int> port = coop::testhooks::RowPortOf(1);
    // (DC2_HELLO_LATE: a joiner that boots after the host's own ticks are done; held on the host's note, never on a time)
    if (!port || (g_hello_row.late && number == 1 && !coop::testhooks::RowNoteOf(1, "hello-waits.txt") && !CopyGone(1))) {
        return false;
    }
    const coop::transport::Address host{0x7F000001u, static_cast<std::uint16_t>(*port)};
    std::string why;
    g_hello_row.asks[number - 1] = coop::link::HelloAsk::Open(host, coop::transport::PortsOfCopy(2), true,
                                                              static_cast<std::uint32_t>(0x48454C00u + number), &why);
    if (!g_hello_row.asks[number - 1]) {
        Say("row: hello failed " + why);
        return true;
    }
    g_hello_row.asking = number;
    g_hello_row.mine = Differing(number > 1 ? "same" : g_hello_row.mode == "open" ? "region" : g_hello_row.mode);
    Say("row: hello asking joiner=" + std::to_string(number) + " port=" + std::to_string(g_hello_row.asks[number - 1]->port()) +
        " mode=" + g_hello_row.mode);
    return true;
}

void HostLine(long long row_tick) {
    const coop::link::Now now = coop::link::Status();
    char line[160];
    std::snprintf(line, sizeof line, "row: hello host tick=%lld answers=%lld unanswered=%lld linked=%d", row_tick, now.hello_answers,
                  now.hello_unanswered, now.linked ? 1 : 0);
    Say(line);
}

// The settings mode's host, once its first joiner was answered: More monsters turned by its player's own change, and said once in force.
void HostChanges(long long row_tick) {
    constexpr auto kMore = coop::SessionSetting::kMoreMonsters;
    if (g_hello_row.more < 0) {
        if (coop::link::Status().hello_answers > 0) {
            g_hello_row.more = coop::SessionSettingNow(kMore) != 0 ? 0 : 1;
            coop::ChangeSessionSetting(*coop::PlayerNo::FromNumber(1), kMore, g_hello_row.more);
        }
        return;
    }
    if (!g_hello_row.changed && coop::SessionSettingNow(kMore) == g_hello_row.more) {
        g_hello_row.changed = true;
        Say("row: hello host changed more_monsters=" + std::to_string(g_hello_row.more) + " tick=" + std::to_string(row_tick));
    }
}

} // namespace

void coop::testhooks::HelloRowFrame(long long row_tick) {
    Configure();
    const int copy = ThisCopy();
    if (g_hello_row.mode.empty() || row_tick < 1 || (copy != 1 && copy != 2)) {
        return;
    }
    if (!g_hello_row.started) {
        g_hello_row.started = true;
        if (g_hello_row.mode.starts_with("pack-")) {
            Say("row: hello pack " + HelloRowPack(g_hello_row.mode));
        }
        const session::Hello own = Own();
        {
            coop::testhooks::RowNote("hello-pid.txt", std::to_string(GetCurrentProcessId()));
        }
        Say("row: hello own copy=" + std::to_string(copy) + " region=" + session::RegionName(own.region) + " packs=" +
            std::to_string(own.packs) + " math=" + session::MathModeName(own.math) + " language=" + std::to_string(own.language) +
            " build=" + own.build);
        if (copy == 1) {
            Host();
        } else {
            g_hello_row.asked = Ask(1);
        }
        return;
    }
    if (copy == 2 && g_hello_row.asking == 0 && !g_hello_row.asked) {
        g_hello_row.asked = Ask(1);
        return;
    }
    if (copy == 1) {
        if (row_tick > g_hello_row.ticks && !g_hello_row.ran) {
            g_hello_row.ran = true;
            // (the host's own count is done and it did not end: it waits. A late joiner asks once it says so or its copy is gone, never
            // before: the host's end holds its link open 200 ms to answer, so a joiner asking at the host's last tick is answered)
            coop::testhooks::RowNote("hello-waits.txt", std::to_string(row_tick));
        }
        if (row_tick % 100 == 0 && (row_tick <= g_hello_row.ticks || g_hello_row.waited++ == 0)) {
            HostLine(row_tick);
            if (row_tick > g_hello_row.ticks) {
                Say("row: hello host waits for its joiner's answer tick=" + std::to_string(row_tick));
            }
        }
        if (g_hello_row.mode == "settings") {
            HostChanges(row_tick);
        }
        return;
    }
    if (g_hello_row.go && std::filesystem::exists("go.txt")) {
        g_hello_row.go = false;
        Ask(kOpenAsks);
        return;
    }
    const int number = g_hello_row.asking;
    if (number == 0 || !g_hello_row.asks[number - 1]) {
        return;
    }
    coop::link::HelloAsk &ask = *g_hello_row.asks[number - 1];
    const std::optional<session::Verdict> verdict = ask.Frame(g_hello_row.mine);
    if (!verdict) {
        return;
    }
    bool axes[static_cast<int>(Axis::kCount)]{};
    axes[static_cast<int>(Axis::kRelease)] = !verdict->readable;
    for (const session::Difference &difference : verdict->differences) {
        axes[static_cast<int>(difference.axis)] = true;
    }
    Say("row: hello verdict joiner=" + std::to_string(number) + " same=" + (verdict->same() ? "1" : "0") + " axes=" + AxesText(axes) +
        " asks=" + std::to_string(ask.asks()) + " text=" + session::VerdictText(*verdict));
    const lobby::HelloRefusal &shown = lobby::HelloRefusalShown();
    Say("row: hello lobby verdicts=" + std::to_string(shown.verdicts) + " refusals=" + std::to_string(shown.refusals) +
        " axes=" + AxesText(shown.axes));
    if (g_hello_row.mode == "open" && number < kOpenAsks) {
        Ask(number + 1); // the first joiner stays (its Endpoint open): the second is a joiner of its own, on the next port
    }
    g_hello_row.go = g_hello_row.mode == "settings" && number < kOpenAsks;
    if (number == (g_hello_row.mode == "open" || g_hello_row.mode == "settings" ? kOpenAsks : 1)) {
        coop::testhooks::RowNote("hello-done.txt", "answered");
    }
}

bool coop::testhooks::HelloRowEnds() {
    if (g_hello_row.mode.empty() || coop::SwitchOn(coop::TestSwitch::kHelloHostEndsAlone)) {
        return true; // (the twin: each copy ends on its own count, as before)
    }
    if (ThisCopy() == 2) { // (a late joiner stays until its answer is in or the host is gone: its own ticks ran out while it waited)
        return !g_hello_row.late || coop::testhooks::RowNoteOf(2, "hello-done.txt") || CopyGone(1);
    }
    return ThisCopy() != 1 || coop::testhooks::RowNoteOf(2, "hello-done.txt") || CopyGone(2);
}

void coop::testhooks::HelloRowEnd(long long row_tick) {
    if (!g_hello_row.mode.empty() && ThisCopy() == 1) {
        HostLine(row_tick);
    } else if (!g_hello_row.mode.empty() && ThisCopy() == 2) {
        coop::testhooks::RowNote("hello-done.txt", "ended"); // (its own ticks ran out with no answer: the host stops waiting)
    }
}
