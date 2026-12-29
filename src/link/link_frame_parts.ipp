// link_frame_parts.ipp: a join's frames timed by their parts (part of link.cpp, included in place: no unit of its own; s8-drop-in).
// Jep, 2026-12-19. While a friend comes into the game under way (its seat in the room, its offer, its meeting, and kJoinFrames frames
// after), every frame of this copy's over kSlowFrameMs says what it was made of: the seam's own steps by name, and the rest, the game's
// step and draw. A frame runs from one seam's start to the next: the parts said are the last seam's, then the game's after it.
// While anyone builds in the town (s9-georama-parts-menu), the same, as "build frame", with the town frame's own parts after the seam
// (view.hpp GameFramePart: control, which holds the frame's end, its pictures and the clock's wait; step, menus, draw) and the rest (end:
// the town loop's end, the sound and the pads, to the next seam).

constexpr double kSlowFrameMs = 36.0; // (a frame at the game's pace is 33.3)
constexpr int    kJoinFrames = 300;

const char *const kFramePartNames[] = {"talk", "room", "sum", "bodies", "words", "feed", "offers", "input", "wait", "follow", "save", "after"};
static_assert(std::size(kFramePartNames) == static_cast<std::size_t>(FramePart::kCount));

// Whether a friend is on its way in: seated in this copy's room in play but not in its group, coming, meeting, or in with no body yet (one who
// came into a scene has its body loaded as the scene ends, however long after: FrameDrawn).
bool JoinUnderWay(const Link &l) {
    const lobby::RoomNow &room = lobby::Room();
    for (PlayerNo player : AllPlayers()) {
        const bool own = l.start.own.Has(player);
        const bool seated = room.begun && room.room.seats[static_cast<std::size_t>(player.row())].state != session::SeatState::kOpen;
        const bool outside = seated && l.lockstep && !own && !l.lockstep->members().Now().in.Has(player);
        const bool no_body = l.took[player.row()] && !own && roster::In(player) && BodyOf(player) == nullptr;
        if (l.newcomers.Of(player) != session::Coming::kNone || outside || no_body) {
            return true;
        }
    }
    return static_cast<bool>(l.meeting);
}

// A part of the seam just done: its time since the last mark.
void Part(Link &l, FramePart part) {
    const auto now = std::chrono::steady_clock::now();
    l.frame_parts.ms[static_cast<int>(part)] += std::chrono::duration<double, std::milli>(now - l.frame_parts.mark).count();
    l.frame_parts.mark = now;
    stands::Mark(kFramePartNames[static_cast<int>(part)]);
}

// The seam's start: the frame that ended said when it was slow in a join, and the next one's parts begun.
void PartsStart(Link &l) {
    FrameParts &f = l.frame_parts;
    const auto  now = std::chrono::steady_clock::now();
    const bool  joins = JoinUnderWay(l);
    f.join_frames = joins ? kJoinFrames : std::max(0, f.join_frames - 1);
    if (l.rejoin || joins || l.arrival) { // (for the line of a frame over 100 ms: core long_frame.hpp)
        stands::Was(l.rejoin ? During::kReturn : During::kJoin);
    }
    const bool builds = f.join_frames == 0 && AnyoneBuilds();
    if (f.timed && (f.join_frames > 0 || builds)) {
        const double whole = std::chrono::duration<double, std::milli>(now - f.began).count();
        const double seam = std::chrono::duration<double, std::milli>(f.mark - f.began).count();
        if (whole > kSlowFrameMs) {
            std::string parts;
            for (int i = 0; i < static_cast<int>(FramePart::kCount); ++i) {
                if (f.ms[i] >= 0.5) {
                    char one[40];
                    std::snprintf(one, sizeof one, " %s=%.1f", kFramePartNames[i], f.ms[i]);
                    parts += one;
                }
            }
            double game = whole - seam;
            if (builds) {
                const double *town = coop::GameFramePartsMs();
                for (int i = 0; i < static_cast<int>(coop::GameFramePart::kCount); ++i) {
                    char one[40];
                    std::snprintf(one, sizeof one, " %s=%.1f", coop::kGameFramePartNames[i], town[i]);
                    parts += one;
                    game -= town[i];
                }
            }
            char line[480];
            std::snprintf(line, sizeof line, "row: link %s frame ms=%.1f frame=%lld seam=%.1f%s %s=%.1f", builds ? "build" : "join", whole,
                          static_cast<long long>(l.lockstep ? l.lockstep->Next() - 1 : -1), seam, parts.c_str(), builds ? "end" : "game", game);
            coop::LogTold(g_told, line);
        }
    }
    f = FrameParts{now, now, {}, f.join_frames, true};
    coop::GameFramePartsBegin();
}
