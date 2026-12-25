// frame_parts.cpp: where a frame's time goes, part by part, work and wait apart (debug\test\measure\menu_hitches.py; s9-menu-hitches;
// DC1's CoopLoadMark, coop_loadprof.hpp). Jep, 2026-12-19. Test hook only: with DC2_ROW_PARTS_SAY unset a mark returns at once.
//   DC2_ROW_PARTS_SAY=1    from the row's tick 0, at each frame's end: "row: frame tick=<t> at_us=<clock> us=<since the last one's end>
//                          work_us=<of it on a core> pace_us=<of it in the frame clock's wait> faults=<n>", and before it, for a frame
//                          with a named part or over kLongUs, each part that ended in it: "row: part tick=<t> us=<since the last part's
//                          end, or the frame's start> work_us=<n> faults=<n> <name>[: <file>]"
//                          A copy with no session says where a frame over kGapMs stood, as a linked one does with DC2_ROW_GAP_SAY: "row: gap
//                          ms=<n> tick=<t> work_ms=<n> kernel_ms=<n> all_ms=<n> faults=<n>" and gap_waits.hpp StoodLine
//                          and for a frame that drew a picture: "row: picture tick=<t> us=<since the last picture was shown> late_us=<shown so
//                          long after it was due>". A picture is shown at the later of two times: drawn, and due (its frame's ticks after the
//                          frame began). So the last picture's own wait is not in it, as it is in "row: frame"
//   DC2_ROW_PARTS_PACED=1  from the row's tick 0 a copy with no session runs on the real-time clock, as DC2_ROW_PACED does a linked one
//   DC2_ROW_PARTS_ITEM="<tick>:<item>:<place>"  a copy with no session finds the item there (DC2_ROW_FIND gives to a seated player)
// The lines are written between two frames' times: none of their writing is in either.
#include "coop/core/stands.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/gap_waits.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/testhooks/sleep_probe.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr long long kLongUs = 25000;
constexpr long long kGapMs = 36;

struct Part {
    std::string   name;
    bool          named = false; // (not one of the two every menu frame has)
    long long     us = 0;
    long long     work_us = 0;
    unsigned long faults = 0;
};

// LOCAL, lifetime: process. The row's own bookkeeping; nothing of the step reads it.
struct FrameParts {
    bool                      configured = false;
    bool                      on = false;
    bool                      paced = false;
    bool                      alone = false;   // no link row: the clock's wait is timed from here
    bool                      started = false; // the row's tick 0 has been
    std::FILE                *log = nullptr;
    int                       item_tick = -1;
    int                       item = 0;
    int                       place = 0;
    long long                 frame_us = 0; // the last frame's end
    long long                 last_us = 0;  // ... or the last part's, the later
    coop::testhooks::WorkDone frame_work;
    coop::testhooks::WorkDone last_work;
    coop::testhooks::Stood    stood; // where the thread had stood by the last frame's end
    std::thread::id           thread; // the game's: a mark from another one (a model read ahead) is none of the frame's
    std::vector<Part>         parts;
    long long                 tick_us = 0;      // the clock's tick `tick` began at that time, as last seen in a tick not yet over
    long long                 tick = -1;
    long long                 shown_us = 0;     // the last picture
    long long                 picture_us = -1;  // this frame's: since the one before it; -1: none
    long long                 picture_late = 0;
};
FrameParts g_frame_parts;

long long NowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

long long WorkUs(const coop::testhooks::WorkDone &was, const coop::testhooks::WorkDone &now, long long us) {
    return now.clock > was.clock ? static_cast<long long>(static_cast<double>(now.cycles - was.cycles) / static_cast<double>(now.clock - was.clock) * static_cast<double>(us)) : 0;
}

void Configure() {
    if (g_frame_parts.configured) {
        return;
    }
    g_frame_parts.configured = true;
    const char *log = std::getenv("DC2_ROW_LOG");
    if (std::getenv("DC2_ROW_PARTS_SAY") == nullptr || log == nullptr || *log == '\0') {
        return;
    }
    g_frame_parts.log = std::fopen(log, "a");
    g_frame_parts.on = g_frame_parts.log != nullptr;
    g_frame_parts.paced = std::getenv("DC2_ROW_PARTS_PACED") != nullptr;
    g_frame_parts.alone = std::getenv("DC2_LINK_ROW") == nullptr;
    if (const char *item = std::getenv("DC2_ROW_PARTS_ITEM"); item != nullptr) {
        char *end = nullptr;
        g_frame_parts.item_tick = static_cast<int>(std::strtol(item, &end, 10));
        g_frame_parts.item = *end == ':' ? static_cast<int>(std::strtol(end + 1, &end, 10)) : 0;
        g_frame_parts.place = *end == ':' ? static_cast<int>(std::strtol(end + 1, &end, 10)) : 0;
    }
}

// The game's own GetItem, then the place it took changed with the asked one, so that a pad finds it where a linked player's is.
void FindAlone(long long row_tick) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || g_frame_parts.item <= 0 || g_frame_parts.place < 0 || g_frame_parts.place >= MENU_BAG_PLACE_MAX) {
        return;
    }
    user->GetItem(g_frame_parts.item, 1);
    int at = -1;
    for (int i = 0; i < MENU_BAG_PLACE_MAX && at < 0; ++i) {
        at = user->used_data[i].item_no == g_frame_parts.item ? i : -1;
    }
    if (at >= 0 && at != g_frame_parts.place) {
        unsigned char kept[sizeof(CGameDataUsed)];
        void *const   here = &user->used_data[at];
        void *const   there = &user->used_data[g_frame_parts.place];
        std::memcpy(kept, here, sizeof kept);
        std::memcpy(here, there, sizeof kept);
        std::memcpy(there, kept, sizeof kept);
    }
    std::fprintf(g_frame_parts.log, "row: found alone item=%d place=%d moved to %d tick=%lld\n", g_frame_parts.item, at, g_frame_parts.place, row_tick);
}

} // namespace

// The game's menu and the port's models (menumain.cpp, menusys.cpp, menuchr.cpp, model_assets.cpp): that part of its frame has ended. A name that starts with a dash is one every menu frame has.
void CoopSeamFramePart(const char *name, const char *file) {
    if (std::strcmp(name, "-frame: drawn and shown") == 0) { // (mgEndFrame's end: every loop of the game's that draws comes by it)
        coop::stands::Frame(name);
    } else {
        coop::stands::Mark(name);
    }
    if (!g_frame_parts.on || !g_frame_parts.started || std::this_thread::get_id() != g_frame_parts.thread) {
        return;
    }
    const long long                 now = NowUs();
    const coop::testhooks::WorkDone work = coop::testhooks::WorkNow();
    const long long                 us = now - g_frame_parts.last_us;
    g_frame_parts.parts.push_back({file != nullptr ? std::string(name) + ": " + file : std::string(name), *name != '-', us,
                                   WorkUs(g_frame_parts.last_work, work, us), work.faults - g_frame_parts.last_work.faults});
    g_frame_parts.last_us = now;
    g_frame_parts.last_work = work;
}

void CoopSeamModelPart(int part) {
    static constexpr const char *kParts[] = {"document: its gameplay file parsed",
                                             "document: read",
                                             "document: parsed",
                                             "textures: up to its set decoded",
                                             "textures: their pictures decoded",
                                             "textures: entered",
                                             "build: up to a description",
                                             "build: a model's description copied",
                                             "build: the scaled nodes found",
                                             "build: a frame",
                                             "build: a mesh's description copied",
                                             "build: a mesh's points and faces",
                                             "build: a mesh's weights",
                                             "build: a mesh's bounds and drawn faces",
                                             "build: the frames' tree",
                                             "build: the motion",
                                             "document: a gameplay file read and parsed in the frame",
                                             "textures: a picture's size read from its file in the frame",
                                             "textures: pictures read and decoded in the frame"};
    if (part >= 0 && part < static_cast<int>(std::size(kParts))) {
        CoopSeamFramePart(kParts[part]);
    }
}

// The clock counts its ticks only while it is waited on, so after a long frame it stands at that frame's first: due is counted from a tick seen as it ran.
void CoopSeamPictureReady(int start, int frames) {
    FrameParts &parts = g_frame_parts;
    if (!parts.on || !parts.started || ClockUnbounded()) {
        return;
    }
    const long long now = NowUs();
    const double    of_tick = ClockTickFraction();
    const double    tick_us = 1e6 / ClockTickRate();
    if (of_tick < 0.999) {
        parts.tick = ClockTickCount();
        parts.tick_us = now - static_cast<long long>(of_tick * tick_us);
    }
    if (parts.tick < 0) {
        return;
    }
    const long long due = parts.tick_us + static_cast<long long>(static_cast<double>(start + frames - parts.tick) * tick_us);
    const long long shown = now > due ? now : due;
    parts.picture_us = parts.shown_us != 0 ? shown - parts.shown_us : -1;
    parts.picture_late = shown - due;
    parts.shown_us = shown;
}

void coop::testhooks::FramePartsFrame(long long row_tick) {
    Configure();
    FrameParts &parts = g_frame_parts;
    if (!parts.on || row_tick < 0) {
        return;
    }
    const long long now = NowUs();
    const WorkDone  work = WorkNow();
    const Stood     stood = StoodNow();
    if (parts.alone) {
        StoodFrame(); // (a linked copy's own line does: link_setup.ipp LoadLines)
    }
    if (!parts.started) {
        parts.thread = std::this_thread::get_id();
        parts.started = true;
        if (parts.alone) {
            StoodStart();
        }
        if (parts.paced) {
            ClockSetUnbounded(false);
        }
    } else {
        const long long us = now - parts.frame_us;
        bool            say = us > kLongUs;
        for (const Part &part : parts.parts) {
            say = say || part.named;
        }
        if (say) {
            for (const Part &part : parts.parts) {
                std::fprintf(parts.log, "row: part tick=%lld us=%lld work_us=%lld faults=%lu %s\n", row_tick, part.us, part.work_us, part.faults, part.name.c_str());
            }
        }
        std::fprintf(parts.log, "row: frame tick=%lld at_us=%lld us=%lld work_us=%lld pace_us=%lld faults=%lu\n", row_tick, now, us,
                     WorkUs(parts.frame_work, work, us), stood.pace - parts.stood.pace, work.faults - parts.frame_work.faults);
        if (parts.picture_us >= 0) {
            std::fprintf(parts.log, "row: picture tick=%lld us=%lld late_us=%lld\n", row_tick, parts.picture_us, parts.picture_late);
        }
        if (parts.alone && us > kGapMs * 1000) {
            std::fprintf(parts.log, "row: gap ms=%lld tick=%lld work_ms=%lld kernel_ms=%lld all_ms=%lld faults=%lu%s\n", us / 1000, row_tick,
                         WorkUs(parts.frame_work, work, us) / 1000, work.kernel_ms - parts.frame_work.kernel_ms, work.process_ms - parts.frame_work.process_ms,
                         work.faults - parts.frame_work.faults, StoodLine(parts.stood, stood, us / 1000, 0).c_str());
        }
    }
    if (row_tick == parts.item_tick && parts.alone) {
        FindAlone(row_tick);
    }
    std::fflush(parts.log);
    parts.parts.clear();
    parts.picture_us = -1;
    parts.stood = stood;
    parts.frame_work = parts.last_work = WorkNow();
    parts.frame_us = parts.last_us = NowUs();
}
