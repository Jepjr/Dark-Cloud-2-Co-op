// link_anchor.ipp: an arriver's anchor, unpacked on a thread of its own as it comes whole (s8-pack-anchor). DC1's answer: what a
// join sends goes packed (DCO-257, DCO-673) and is unpacked off the game's frame (netplay_pieces.cpp SnapUnpackStart). Jep, 2026-12-18.

// Whether the arrival's anchor is whole and unpacked: its unpack started here as it comes whole (TakeOffer's wait pumps meanwhile).
bool AnchorUnpacked(Link &l) {
    if (!l.anchor_unpacking && l.arrival->Whole()) {
        l.anchor_unpacking = std::make_unique<StateJob>();
        l.anchor_unpacking->in = l.arrival->anchor();
        l.anchor_unpacking->Run([](StateJob &work) { return state::AnchorUnpack(work.in, work.out); });
    }
    return l.anchor_unpacking && l.anchor_unpacking->done.load();
}

// The unpacked anchor read through the checked reader (nothing: not this build's packing, or refused there), its job let go.
std::optional<state::Anchor> AnchorOfArrival(Link &l) {
    const std::unique_ptr<StateJob> job = std::move(l.anchor_unpacking);
    if (!job || !job->ok) {
        coop::LogLine("link: arriving: the anchor's %zu bytes do not unpack\n", job ? job->in.size() : std::size_t{0});
        return std::nullopt;
    }
    coop::LogLine("link: arriving: the anchor unpacked: %zu bytes from %zu on the wire, in %.1f ms on a thread of its own\n", job->out.size(),
                  job->in.size(), job->ms);
    return state::AnchorFromBytes(job->out);
}

// The session's records as at its start, for an arriver's anchor's rows (TakeRows takes in the players its anchor has in, and
// only those): but for what this PC set at the session's start, kept: the pad each own player sits at and each player's own options
// (which copy plays a player is the session's answer: CopyOf). Every arrival's (TakeOffer): a booted copy's records are so already; a return's
// had its old group's (s7-drop-hold), and so had a copy that comes back to its session mid-game (s7-join-edges, Start::arrives:
// before, its first session's rows stood, a player its anchor has out still in, its body in the anchor's area).
void RecordsAnew() {
    PlayerOwnRow kept[kMaxPlayers];
    for (PlayerNo player : AllPlayers()) {
        kept[player.row()].seat = OwnRow(player).seat;
        kept[player.row()].options = OwnRow(player).options;
    }
    StartPlayersSession();
    for (PlayerNo player : AllPlayers()) {
        OwnRow(player).seat = kept[player.row()].seat;
        OwnRow(player).options = kept[player.row()].options;
    }
}

// The link's own world parts, then other mods' (state mod_door.hpp: none with no mod): one order on every copy, and no mod registers from
// here. false: the mods' values make more parts than the one datagram that says a frame's can hold (session kPartsMost).
bool AddLinkParts(std::string *why) {
    state::AddWorldPart("rate", RatePart);
    state::AddWorldPart("statics", OwnStaticsPart);
    between::SetWordsWait([](PlayerNo player) { return g_link.lockstep && g_link.words.kept.Lacks(sync::Had(), player); });
    swap::ModDoorShut();
    mods::AddWorldParts();
    const std::size_t parts = state::PartNames().size();
    if (parts > session::kPartsMost) {
        *why = "the mods' values make " + std::to_string(parts) + " parts of a frame's sum, over " + std::to_string(session::kPartsMost) +
               ": fewer values a player, each a larger struct";
    }
    return parts <= session::kPartsMost;
}
