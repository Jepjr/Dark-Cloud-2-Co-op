// players_measure.ipp: the four-body measurement's frames (part of players_row.cpp, included in place: no unit of its own; the loads are
// players\bodies.cpp's Measure). Jep, 2026-12-21. DC2_BODY_ROOM_MEASURE unset: nothing here runs. debug\test\measure\players_four_monsters.py reads:
//   "row: measure in <n> tick=<t> form=<f>"       the player nobody is taken into the place with its monster form
//   "row: measure body <n> tick=<t> at <x> <y> <z> chr=<c> form=<f> frame=<motion's frame> motion=<its name's bytes>"   every 10th tick, each member
// A player nobody is reads the place's leader's pad: it walks as the leader walks.

bool Measuring() {
    return std::getenv("DC2_BODY_ROOM_MEASURE") != nullptr;
}

void MeasureBodyLine(coop::PlayerNo player, long long tick) {
    CActionChara *const body = coop::BodyOf(player);
    if (body == nullptr) {
        return;
    }
    float at[4]{};
    body->GetPosition(at);
    std::string motion;
    if (const char *name = body->GetNowMotionName(); name != nullptr) {
        for (; *name != 0; ++name) {
            char byte[4];
            std::snprintf(byte, sizeof byte, "%02x", static_cast<unsigned>(static_cast<unsigned char>(*name)));
            motion += byte;
        }
    }
    char line[240];
    std::snprintf(line, sizeof line, "row: measure body %d tick=%lld at %.1f %.1f %.1f chr=%d form=%d frame=%.1f motion=%s", player.number(), tick,
                  static_cast<double>(at[0]), static_cast<double>(at[1]), static_cast<double>(at[2]), coop::BodyChrOf(player),
                  coop::MeasuredForm(player).value_or(-1), static_cast<double>(static_cast<CCharacter2 *>(body)->GetNowFrame()), motion.c_str());
    Say(line);
}

// Each frame's end once a place is there, after the seated players joined it.
void MeasureFrame(long long tick) {
    if (!Measuring()) {
        return;
    }
    bool seated = true; // (the seated players are in first: the place's first member is the game body's)
    for (const coop::PlayerNo player : coop::AllPlayers()) {
        seated = seated && (!coop::roster::In(player) || coop::InPlace(player));
    }
    for (const coop::PlayerNo player : coop::AllPlayers()) {
        const std::optional<int> form = coop::MeasuredForm(player);
        if (form && seated && !coop::InPlace(player) && coop::JoinPlace(player)) {
            Say("row: measure in " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " form=" + std::to_string(*form));
        }
        if (const auto leader = coop::ResidentPlayer(); form && leader && coop::InPlace(player)) {
            coop::TickRow(player).pad = coop::TickRow(*leader).pad;
            coop::TickRow(player).pad_image = false;
        }
        if (tick >= 0 && tick % 10 == 0) {
            MeasureBodyLine(player, tick);
        }
    }
}
