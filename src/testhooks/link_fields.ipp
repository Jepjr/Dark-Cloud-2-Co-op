// link_fields.ipp: the link's lines (part of link_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
void coop::testhooks::LinkLines(long long tick, void (*say)(const std::string &)) {
    const coop::link::Now now = coop::link::Status();
    if (now.ran && (*now.ran != g_link_row.frame_said || now.total != g_link_row.total_said)) {
        g_link_row.frame_said = *now.ran;
        g_link_row.total_said = now.total;
        char line[120];
        std::snprintf(line, sizeof line, "row: link tick=%lld frame=%lld total=%016llx", tick, static_cast<long long>(*now.ran),
                      static_cast<unsigned long long>(now.total));
        say(line);
    }
    if (now.desync && !g_link_row.desync_said) {
        g_link_row.desync_said = true;
        char line[200];
        std::snprintf(line, sizeof line, "row: link desync frame=%lld part=%s mine=%016llx theirs=%016llx from=%d",
                      static_cast<long long>(now.desync->frame), now.desync->part.c_str(), static_cast<unsigned long long>(now.desync->mine),
                      static_cast<unsigned long long>(now.desync->theirs), now.desync->from.number());
        say(line);
    }
    // The frame's stand for the group (its wait on the link for the others' inputs), apart from the frame's own work.
    if (const long long waited = now.counts.wait_ms - g_link_row.wait_ms_seen; now.linked && waited >= 10) {
        say("row: link wait ms=" + std::to_string(waited) + " tick=" + std::to_string(tick));
    }
    g_link_row.wait_ms_seen = now.linked ? now.counts.wait_ms : g_link_row.wait_ms_seen;
    if (now.offers != g_link_row.offers_said) {
        g_link_row.offers_said = now.offers;
        say("row: link offer tick=" + std::to_string(tick) + " made=" + std::to_string(now.offers) + " from=" + std::to_string(now.offer_from));
    }
    if (now.anchors != g_link_row.anchors_said) {
        g_link_row.anchors_said = now.anchors;
        say("row: link anchor tick=" + std::to_string(tick) + " anchors=" + std::to_string(now.anchors) + " frame=" + std::to_string(now.next - 1));
    }
    if (now.arriving && now.linked && !g_link_row.arrived_said) {
        g_link_row.arrived_said = true;
        g_link_row.arriving_said = true;
        say("row: link arrived tick=" + std::to_string(tick) + " from=" + std::to_string(now.arrived_from) + " pads_from=" + std::to_string(now.arrived_pads));
    }
    if (g_link_row.arriving_said && !now.arriving) {
        g_link_row.arriving_said = false;
        g_link_row.arrived_said = false; // (a copy that comes back arrives again: s7-drop-hold)
        say("row: link arrival over tick=" + std::to_string(tick));
    }
}
