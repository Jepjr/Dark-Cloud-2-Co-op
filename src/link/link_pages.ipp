// link_pages.ipp: a return's state, sent as the pages the taker lacks (s8-page-diff; part of link.cpp, included in
// place: no unit of its own). Jep, 2026-12-18. DC1's coop-pagediff (netplay_catchup.cpp PageDiffLink, SnapJobRun, PageStep;
// netplay_stateset.cpp): the giver's page list first, the taker's need against a state of its own taken where it stands, then those
// pages alone; the set built from them is put as a whole one is. Everything but the taker's own take is done on threads of their own.

double MsSince(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

// The leader's: whether this arriver is reached over a far link, so its asks are paced (AskPace::Far): to an address not of this PC or a home network (DC1
// PageDiffLink: a carrier's or Tailscale's, 100.64.0.0/10, is far too).
bool FarLink(const Link &l, PlayerNo arriver) {
    const std::optional<PeerIx>             by = l.endpoint->RouteOf(arriver);
    const std::optional<transport::Address> at = by ? l.endpoint->LinkAddress(*by) : std::nullopt;
    const bool carrier = at && (at->ip >> 22) == ((100u << 2) | 1u);
    return l.test_rate_kbit > 0 || (at && (!at->home() || carrier));
}

// Whether each of the others is reached over a far link, once and as it changes: a player's log says what its waits were waits for, and a far measurement
// goes by it (debug/test/measure/far_line.py: without it no number).
void SayReached(Link &l) {
    std::string reached;
    for (PlayerNo player : AllPlayers()) {
        if (l.start.session.Has(player) && !l.start.own.Has(player)) {
            reached += " player " + std::to_string(player.number()) + (FarLink(l, player) ? " far" : " near");
        }
    }
    if (reached != l.reached) {
        coop::LogLine("link: reached:%s\n", reached.empty() ? " nobody" : reached.c_str());
        l.reached = reached;
    }
}

// Whether its state goes by pages: over every link (coop-near-pages: DC1's near ones send the whole set; on a Deck that was 0.5 s more of the black), but
// where a set was refused there (a whole one follows: DC1 coop-reds2).
bool PagesOver(const Link &l, PlayerNo arriver) {
    return l.refused_there[arriver.row()].tries.Times() == 0;
}

// The pages needed of a set, packed: its own thread's work.
bool PackPages(StateJob &work) {
    std::vector<unsigned char> pages;
    if (!state::SnapshotPageDiff(work.base ? *work.base : work.in, work.need, pages, &work.needed)) {
        return false;
    }
    state::SnapshotPack(pages, work.out);
    return true;
}

// The leader's, each frame: a need heard whole, its pages packed; a set whose offer is over let go.
void PagesDue(Link &l) {
    for (PlayerNo arriver : AllPlayers()) {
        if (Link::Given &given = l.given[arriver.row()]; given.set && !given.paged && !l.packing && l.offers) { // (the state given ahead: its set is kept)
            if (std::optional<std::vector<unsigned char>> need = l.offers->Need(arriver, given.number)) {
                given.paged = true;
                l.packing = std::make_unique<StateJob>();
                l.packing->player = arriver;
                l.packing->number = given.number;
                l.packing->step = StateJob::Step::kPages;
                l.packing->base = given.set;
                l.packing->ahead = true;
                l.packing->need = std::move(*need);
                l.packing->Run(PackPages);
            }
        }
        Link::Listed &listed = l.listed[arriver.row()];
        if (listed.number == 0) {
            continue;
        }
        const std::optional<session::OfferHead> offered = l.offers ? l.offers->Offered(arriver) : std::nullopt;
        if (!offered || offered->number != listed.number) {
            listed = {};
            continue;
        }
        if (l.packing) {
            continue; // (another's: the next frame)
        }
        std::optional<std::vector<unsigned char>> need = l.offers->Need(arriver, listed.number);
        if (!need) {
            continue;
        }
        l.packing = std::make_unique<StateJob>();
        l.packing->player = arriver;
        l.packing->number = listed.number;
        l.packing->step = StateJob::Step::kPages;
        l.packing->in = std::move(listed.set);
        l.packing->need = std::move(*need);
        listed = {};
        l.packing->Run(PackPages);
    }
}

// The leader's: a job done that packed pages (true), or a list, whose set is kept for them.
bool PagesPacked(Link &l, StateJob &job) {
    if (job.step == StateJob::Step::kList) {
        coop::LogLine("link: offer %u goes by pages: the list of %zu, %zu bytes\n", job.number, job.pages, job.list.size());
        if (!job.ahead) { // (that one is kept already: Link::Given)
            l.listed[job.player->row()] = {job.number, std::move(job.in)};
        }
    }
    if (job.step != StateJob::Step::kPages) {
        return false;
    }
    if (!job.ok) { // (a need of another count of pages than its list has: that copy's fault; it asks on, and its offer is asked anew)
        coop::LogLine("link: offer %u: what player %d said it needs is not of its list: the offer let go\n", job.number, job.player->number());
        if (l.offers && job.ahead) {
            l.offers->AheadOver(*job.player);
        } else if (l.offers && l.offers->Offered(*job.player) && l.offers->Offered(*job.player)->number == job.number) {
            l.offers->Done(*job.player);
        }
        return true;
    }
    coop::LogLine("link: offer %u's pages packed: %zu pages, %zu bytes in %.1f ms on a thread of its own\n", job.number, job.needed, job.out.size(), job.ms);
    if (l.offers) {
        l.offers->PagesBytes(*job.player, job.number, std::move(job.out));
    }
    return true;
}

// What came beside the packed set (or list), and the set itself unpacked into `out`.
bool UnpackOffer(StateJob &work, std::vector<unsigned char> &out) {
    wire::Reader         r("state offer", work.in.data(), work.in.size());
    const auto           size = static_cast<std::int64_t>(work.in.size());
    const auto           beside = static_cast<std::size_t>(r.within(r.take<std::uint32_t>("state beside"), 1, size, "state beside"));
    const unsigned char *from = r.bytes(beside, "state beside");
    if (!r.ok() || from == nullptr) {
        return false;
    }
    work.beside.assign(from, from + beside);
    work.in.erase(work.in.begin(), work.in.begin() + static_cast<std::ptrdiff_t>(4 + beside));
    return state::SnapshotUnpack(work.in, out);
}

// A return's state unpacked, and read for all that is asked of it later: its own thread's work.
bool UnpackState(StateJob &work) {
    if (!UnpackOffer(work, work.out)) {
        return false;
    }
    if (work.base) { // (told from the state given ahead)
        const std::vector<unsigned char> since = std::move(work.out);
        std::string                      why;
        if (!state::SnapshotAfter(since, *work.base, work.out, why)) {
            coop::LogLine("link: coming back: offer %u: %s\n", work.number, why.c_str());
            return false;
        }
    }
    work.read = state::SetReadOf(work.out);
    return true;
}

// The taker's, its offer by pages and the list whole: true once the giver's set is built (or cannot be: the job says so, and
// StateReturn refuses it). Its own state is taken between two frames, made ready beside the game first, as a giver's is.
bool PagesTaken(Link &l, session::Arrival &arrival, std::unique_ptr<StateJob> &unpacking, std::uint32_t number) {
    if (unpacking && unpacking->number != number) {
        unpacking.reset(); // (an offer's before this one)
    }
    if (!unpacking) {
        if (state::MenuOpening() || !state::TakeStateReady(l.ready)) {
            return false;
        }
        auto        job = std::make_unique<StateJob>();
        const auto  began = std::chrono::steady_clock::now();
        std::string why;
        if (state::TakeState(job->own, std::exchange(l.ready, nullptr), &why) != state::Take::kMade) {
            job->own.clear(); // (every page needed)
            coop::LogLine("link: coming back: no state of this copy's own to go by: %s\n", why.c_str());
        }
        coop::LogLine("link: coming back: this copy's own state taken to go by: %zu bytes, %.1f ms\n", job->own.size(), MsSince(began));
        job->number = number;
        job->step = StateJob::Step::kNeed;
        job->in = arrival.anchor();
        job->Run([](StateJob &work) {
            return UnpackOffer(work, work.list) && state::SnapshotPageNeed(work.list, work.own, work.need, &work.pages, &work.needed) && !work.need.empty();
        });
        unpacking = std::move(job);
        return false;
    }
    StateJob &job = *unpacking;
    if (!job.done.load()) {
        return false;
    }
    if (job.step == StateJob::Step::kPages || !job.ok) {
        return true;
    }
    if (!arrival.Whole()) {
        if (!arrival.NeedSaid()) {
            coop::LogLine("link: coming back: offer %u: this copy needs %zu of the list's %zu pages (%.1f ms on a thread of its own)\n", number, job.needed,
                          job.pages, job.ms);
            if (g_told) {
                g_told("row: link rejoin pages offer=" + std::to_string(number) + " needs=" + std::to_string(job.needed) + " of=" + std::to_string(job.pages) +
                       " list=" + std::to_string(arrival.anchor().size()));
            }
            arrival.Need(job.need);
        }
        return false;
    }
    auto built = std::make_unique<StateJob>();
    built->number = number;
    built->step = StateJob::Step::kPages;
    built->in = arrival.pages();
    built->beside = std::move(job.beside);
    built->own = std::move(job.own);
    built->need = std::move(job.need);
    built->list = std::move(job.list);
    built->Run([](StateJob &work) {
        std::vector<unsigned char> pages;
        std::string                why = "the pages do not unpack";
        const bool                 ok = state::SnapshotUnpack(work.in, pages) && state::SnapshotPageRebuild(work.list, work.own, work.need, pages, work.out, why);
        if (!ok) {
            coop::LogLine("link: coming back: offer %u: %s\n", work.number, why.c_str());
        } else {
            work.read = state::SetReadOf(work.out);
        }
        return ok;
    });
    unpacking = std::move(built);
    return false;
}
