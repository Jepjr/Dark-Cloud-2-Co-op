// link_cut.ipp: what a copy did since its group lost it, told from its first frame on (part of link.cpp, included in place: no unit of
// its own; s9-drop-kept, design-principles G1). Jep, 2026-12-17. DC1's answer: coop_worlds.cpp DropApart (coop-apartsync): a drop is a split
// in place, what each does from there goes to the other as apart play does, and the relink is a merge.
// Where we go further than DC1: its baseline is each copy's own drop tick (ApartBaseline, slotsync Begin), but two copies do not lose each
// other at one frame. What the cut copy's players did in frames their group took without them would be in no world. So while everyone is
// together every copy looks at the record after each step too and remembers the last frames' changes (Looks), and a cut copy tells them
// from the first frame its group may lack (session CutAt). In the frames that may be in both worlds, what says "so many more" (kills,
// key items that are counted, parts held) waits for the group's word which of them it has (TellAside), and is told only if it has not; a
// value the scripts set up and down is told as "where it is still what it was" (StillWord), since the group may have set it again since.
// Everything else is the same put in twice.

WordsHad::Numbers NumbersNow(bool large) {
    WordsHad::Numbers numbers{};
    for (PlayerNo player : AllPlayers()) {
        numbers[player.row()] = sync::Had().NumberOf(player, large ? WordsHad::LargeEpoch(sync::Had().epoch) : sync::Had().epoch);
    }
    return numbers;
}

// This copy's first frame cut off, up to where its own group begins (FollowApart): the last step's late looks are still of everyone together.
bool FirstCut(const Link &l) {
    return l.lockstep->CutOff() && PlayersOf(sync::Had().group) != l.start.own;
}
bool CutBefore(const Link &l) {
    return l.lockstep->CutOff() && !FirstCut(l);
}

// Whether somebody of the group is named gone, its copy perhaps alive (Lockstep::PartsAfter): on every copy alike.
bool SomebodyDropped() {
    return sync::Had().apart.Dropped() != 0;
}

// What a look found, kept for a cut to come (session kept_looks.hpp). Not on a copy cut off before this frame: it tells its own as it finds it.
void KeepLook(Link &l, sync::Changed changed, sync::ThingsSaid things, const WordsHad::Numbers &before) {
    if (CutBefore(l) || (changed.empty() && things.empty())) {
        return;
    }
    if (sync::Had().apart.Any() && !session::MoreThanTwo(l.start.session)) {
        l.lockstep->ToldThrough(l.words.kept_looks.step()); // (numbered as it is found, for who is apart: PartsAfter)
    }
    l.words.kept_looks.Keep(Link::Words::Look{std::move(changed), std::move(things), sync::Had().epoch, before, NumbersNow(true)}, SomebodyDropped());
}

// Everyone together: the look that nothing is said of, kept alone.
void LookTogether(Link &l, bool slow) {
    if (CutBefore(l) || (!FirstCut(l) && Elsewhere(l).empty() && !SomebodyDropped())) {
        l.words.beside.reset();
        return;
    }
    if (!l.words.beside) {
        l.words.beside = sync::ShadowStart(true);
        return;
    }
    const auto    from = std::chrono::steady_clock::now();
    sync::Changed changed;
    sync::Changes(*l.words.beside, changed, slow, StandsNow(l));
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - from).count();
    ++l.words.beside_looks;
    l.words.beside_us += us;
    l.words.beside_us_most = std::max(l.words.beside_us_most, us);
    KeepLook(l, std::move(changed), {}, NumbersNow());
}

// Of what the step `step` changed: whether it is told as it is found. On a cut copy nothing from before its group may lack a frame of its
// players, and nothing in its first frame cut off: that is kept, and told from there (TellSinceCut).
bool Told(const Link &l, session::Tick step) {
    return !l.lockstep->CutOff() || (!FirstCut(l) && step >= l.lockstep->CutAt().lacks_from);
}

// What says "so many more" of a step its old group may have taken as it did: put aside until that group says which of its frames it has
// not (session HeardLacks), since in both worlds it would count twice. `step`, for a key item: one later than its act, as it is
// counted when the next step begins, but for the last before the cut (LookWordsLast).
bool Aside(const Link &l, session::Tick step) {
    const session::Lockstep::CutFrames &at = l.lockstep->CutAt();
    return l.lockstep->CutOff() && step < std::max(at.own, at.lacks_to);
}
void WithoutDoubles(Link &l, session::Tick step, sync::Changed &changed) {
    for (WorldWord &word : changed.world) {
        word = Aside(l, step) ? StillWord(word) : word;
    }
    std::erase_if(changed.world, [&](const WorldWord &word) {
        const bool          key = word.what == WorldWhat::kKeyFound || word.what == WorldWhat::kKeyGone;
        const session::Tick act = key && step > l.lockstep->CutAt().own ? step - 1 : step;
        const bool          aside = sync::AddsUp(word) && Aside(l, act);
        if (aside) {
            l.words.aside.push_back(Link::Words::Maybe{act, word, {}});
        }
        return aside;
    });
}
void WithoutDoubles(Link &l, session::Tick step, sync::ThingsSaid &things) {
    std::erase_if(things, [&](const WorldThing &thing) {
        const bool aside = thing.say == ThingSay::kHeld && Aside(l, step);
        if (aside) {
            l.words.aside.push_back(Link::Words::Maybe{step, {}, thing});
        }
        return aside;
    });
}

// What was put aside, told by a copy that has company since: the old group's word reached this copy alone, so nothing of it goes in the table its group
// sums (each copy of that would have another number). Under an epoch no stream of the group is in, as a copy's last look as it leaves (LastWords);
// its company has it all with this copy's world. By reading: no selftest runs the link (s14-three-ends).
void TellAsideOfCompany(Link &l, const sync::Changed &changed, const sync::ThingsSaid &things) {
    const wire::PlayerSet group = GroupAt(l, l.lockstep->Next());
    const PlayerNo        own = *LowestOf(l.start.own);
    constexpr std::uint32_t kAsideOfCut = 1u << 30; // (never LastWords' epoch of the same frame)
    const std::uint32_t   epoch = sync::Had().Aside(l.start.own.bits() | kAsideOfCut, l.lockstep->Next());
    std::uint32_t         number = 0;
    FindWords(l, own, changed.world, epoch, number, group);
    number += static_cast<std::uint32_t>((changed.world.size() + kWorldWordsMost - 1) / kWorldWordsMost);
    for (const WorldThing &thing : things) {
        ++l.words.said;
        l.words.kept.Found(session::WorldCommand{own, epoch, ++number, 0, {}, thing}, group);
    }
}

// Once it is known which frames the old group has not: what was put aside of this copy's world alone is told, the rest is in both. Not known by
// the return's end, it is lost with this copy's world, and said so (MovedWords): a return refused before that leaves it here for the word.
void TellAside(Link &l) {
    const session::Lockstep::CutFrames &at = l.lockstep->CutAt();
    if (l.words.aside.empty() || at.lacks_from != at.lacks_to) {
        return;
    }
    const session::Tick alone = std::max(at.own, at.lacks_to);
    sync::Changed       changed;
    sync::ThingsSaid    things;
    for (const Link::Words::Maybe &one : std::exchange(l.words.aside, {})) {
        if (one.step < alone) {
            coop::LogLine("link: cut off: a change of frame %lld that adds up is not told: its group has it too\n", static_cast<long long>(one.step));
        } else if (one.thing) {
            things.push_back(*one.thing);
        } else {
            changed.world.push_back(one.word);
        }
    }
    if (!Alone(l)) {
        TellAsideOfCompany(l, changed, things);
        return;
    }
    NumberWords(l, changed, l.start.own);
    NumberThings(l, things);
}

// The first frame in a group of its own: what this copy's players did in the frames their old group may lack is told as that group's are
// not, under this group's own numbers. Found with the old group while a third was apart, it bore that group's numbers, which the rest of
// it gave to other words since: taken back first.
void TellSinceCut(Link &l) {
    const session::Lockstep::CutFrames at = l.lockstep->CutAt();
    const long long                    said = l.words.said;
    for (const Link::Words::Maybe &one : std::exchange(l.words.aside, {})) { // (cut again, from its company, before the first group's word came: Lockstep::Cut)
        coop::LogLine("link: cut off again: a change of frame %lld that adds up is not told: the group it was cut from first never said whether it has that frame\n",
                      static_cast<long long>(one.step));
    }
    TellKeptFrom(l, at.lacks_from, l.start.own);
    // (its players' own values of other mods whole, not the changes alone: past the gone rule that group puts them back at their start)
    sync::Changed mods;
    for (PlayerNo player : AllPlayers()) {
        if (l.start.own.Has(player)) {
            sync::OwnModWords(player, mods);
        }
    }
    NumberWords(l, mods, l.start.own);
    char line[220];
    std::snprintf(line, sizeof line, "row: world words since cut own=%lld lacks=%lld..%lld said=%lld looks=%lld us=%.1f most=%.1f",
                  static_cast<long long>(at.own), static_cast<long long>(at.lacks_from), static_cast<long long>(at.lacks_to),
                  l.words.said - said, l.words.beside_looks,
                  l.words.beside_us / static_cast<double>(std::max(1LL, l.words.beside_looks)), l.words.beside_us_most);
    coop::LogTold(g_told, line);
    l.words.beside.reset();
}

// Three or more: a player cut off parts in place, its copy lacking this group's frames from `from` on. It is told what went in here since by the names all
// those words have, whoever else was told them (DC1 coop_items_tell.cpp g_known: who has it changes, never its id). And how the counts of that frame's epoch
// stood then, as that copy named finds of its own in it: said by every copy of this group that was here, before any word of it.
void TellCut(Link &l, PlayerNo player, session::Tick from) {
    l.words.kept.LackedBy(player, from);
    const std::optional<session::KeptWords::Counts> stood = l.words.kept.StoodAt(sync::Had(), from);
    if (stood && !Replays(l, l.lockstep->Next() - 1)) {
        for (const session::WorldCommand &one : session::KeptWords::Said(*stood, l.start.session)) {
            unsigned char bytes[session::kCtlWordMost];
            wire::Writer  out(bytes);
            session::WriteCommand(out, session::Make(one));
            l.ctl->Say(wire::PlayerSet::Of(player), wire::Kind::kWorldWords, out);
        }
    }
    coop::LogTold(g_told, "row: world words lacked player=" + std::to_string(player.number()) + " from=" + std::to_string(from) + " epoch=" + std::to_string(stood ? stood->epoch : 0));
}

// What the kept looks found from `from` on, told under `group`'s numbers: a cut copy's (TellSinceCut), and on the side it was cut from, what that
// group did from the first of its frames the cut copy lacks, as it parts that copy's players in place (FollowApart; DC1 coop_worlds.cpp DropApart:
// what each does from the drop goes to the other). That side knows the frame from the cut copy's own word (Lockstep::SayCut): nothing waits aside.
// `group` alone has them: on the side cut from, the group without the parted (kept as had by them too, they were never told: job 73988).
void TellKeptFrom(Link &l, session::Tick from, wire::PlayerSet group) {
    const long long   said = l.words.said;
    const std::size_t looks = l.words.kept_looks.size();
    const auto        walk = std::chrono::steady_clock::now();
    // (A copy that arrived after `from` has none from before its start: it numbers otherwise. Or another player's parting took them, or an out
    // rode later than any hold's: gone alike on every copy.)
    if (const session::Tick gone = l.words.kept_looks.Gone(); gone >= from) {
        coop::LogLine("link: a parting tells from frame %lld, and this copy has no look of the frames through %lld: %zu kept\n", static_cast<long long>(from),
                      static_cast<long long>(gone), looks);
    }
    if (!session::MoreThanTwo(l.start.session)) {
        l.lockstep->ToldThrough(l.words.kept_looks.step());
    }
    bool        first = true;
    std::size_t bytes = 0; // (of the looks told, for the row's line)
    for (auto &[frame, look] : l.words.kept_looks.Take(from)) {
        bytes += sizeof look + look.changed.world.capacity() * sizeof(WorldWord) + look.things.capacity() * sizeof(WorldThing);
        for (PlayerNo player : AllPlayers()) {
            const std::uint32_t last = look.before[player.row()];
            if (first && look.epoch != 0) {
                l.words.kept.TakeBack(look.epoch, player, last);
                l.words.kept.TakeBack(WordsHad::LargeEpoch(look.epoch), player, look.large_before[player.row()]);
            }
        }
        first = false;
        for (std::vector<WorldWord> &own : look.changed.own) { // (where it stands is said anew: LookFrom)
            std::erase_if(own, [](const WorldWord &word) { return word.what == WorldWhat::kWhere; });
        }
        WithoutDoubles(l, frame, look.changed);
        WithoutDoubles(l, frame, look.things);
        NumberWords(l, look.changed, group);
        NumberThings(l, look.things, group);
    }
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - walk).count();
    coop::LogTold(g_told, "row: world words kept from=" + std::to_string(from) + " said=" + std::to_string(l.words.said - said) + " looks=" + std::to_string(looks) + " us=" + std::to_string(us) + " bytes=" + std::to_string(bytes));
}
