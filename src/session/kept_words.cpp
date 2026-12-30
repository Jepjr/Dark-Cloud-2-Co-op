// kept_words.cpp: the world's words this copy keeps until each player has them in (kept_words.hpp; DC1 coop_items_tell.cpp).
// Jep, 2026-12-16.
#include "coop/session/kept_words.hpp"

#include <algorithm>
#include <limits>

#include "coop/core/log_line.hpp"
#include "coop/session/kept_looks.hpp"

namespace coop::session {
namespace {

bool SameStream(const WorldCommand &a, const WorldCommand &b) {
    return a.player == b.player && a.epoch == b.epoch;
}
bool More(const WorldCommand &words) { // (the rest of its look follows)
    return words.more;
}

} // namespace

void WriteWordsMark(wire::Writer &w, const WordsMark &mark) {
    w.put(static_cast<std::uint8_t>(mark.player.number()));
    w.put(mark.epoch);
    w.put(mark.number);
}

std::optional<std::vector<WordsMark>> ReadWordsMarks(wire::Reader &r) {
    std::vector<WordsMark> marks;
    do {
        const auto                    number = r.take<std::uint8_t>("words had: player");
        const std::optional<PlayerNo> player = PlayerNo::FromNumber(number);
        r.fits(player.has_value(), "words had: player", number);
        const auto epoch = r.within(r.take<std::uint32_t>("words had: epoch"), 1, std::numeric_limits<std::uint32_t>::max(), "words had: epoch");
        const auto last = r.within(r.take<std::uint32_t>("words had: number"), 1, std::numeric_limits<std::uint32_t>::max(), "words had: number");
        if (!r.ok() || !player) {
            return std::nullopt;
        }
        marks.push_back(WordsMark{*player, epoch, last});
    } while (r.left() > 0);
    return marks;
}

wire::PlayerSet ApartOf(const WordsHad &had, wire::PlayerSet own, wire::PlayerSet quit) {
    return wire::PlayerSet::FromBits(had.apart.Parted()).value_or(wire::PlayerSet()).Without(own).Without(quit);
}

bool ComesByMeeting(const WordsHad &had, PlayerNo player, bool in, Tick from, std::optional<Tick> at) {
    return (had.apart.Away() >> player.row() & 1u) != 0 || (in && (had.apart.Coming() >> player.row() & 1u) != 0 && (!at || *at <= from));
}

namespace {
bool Large(const WorldCommand &words) {
    return words.thing && LargeThing(words.thing->say);
}
} // namespace

bool KeptWords::Add(const WorldCommand &words, wire::PlayerSet has, Tick in_at) {
    auto before = kept_.end(); // (its stream lies in order, so from the end it is found, or known not to be there, at the first not after it)
    for (auto at = kept_.end(); at != kept_.begin();) {
        --at;
        if (!SameStream(at->words, words)) {
            continue;
        }
        if (at->words.number == words.number) {
            at->has = at->has.With(has);
            at->in_at = std::max(at->in_at, in_at);
            return false;
        }
        if (at->words.number < words.number) {
            break;
        }
        before = at;
    }
    const bool next = before != kept_.end() && before->words.number == words.number + 1;
    Kept       one{words, has};
    one.in_at = in_at;
    one.whole = !More(words) || (next && before->whole);
    auto          at = kept_.insert(before, one);
    std::uint32_t number = words.number;
    while (one.whole && at != kept_.begin()) { // (the last of a look here: those before it that waited for it)
        --at;
        if (!SameStream(at->words, words)) {
            continue;
        }
        if (at->whole || at->words.number + 1 != number) {
            break;
        }
        at->whole = true;
        number = at->words.number;
    }
    most_ = std::max(most_, kept_.size());
    return true;
}

void KeptWords::Found(const WorldCommand &words, wire::PlayerSet has) {
    Add(words, has, at_);
}

bool KeptWords::Heard(const WorldCommand &words) {
    if (kept_.size() >= kMostHeard) {
        if (!std::exchange(heard_said_, true)) {
            coop::LogLine("session: %zu of the world's words kept, no frame taken meanwhile: no more heard till some go", kept_.size());
        }
        return false;
    }
    return Add(words, {});
}

void KeptWords::Given(const WorldCommand &words) {
    Add(words, {}, at_);
}

void KeptWords::Epoch(std::uint32_t epoch, Tick from) {
    if (!more_ || (!epochs_.empty() && epochs_.back().second == epoch)) {
        return;
    }
    epochs_.emplace_back(from, epoch);
    while (epochs_.size() > 64) { // (a cut asks for one of the last hold's length, or of a drop's: a few)
        epochs_.pop_front();
    }
}

void KeptWords::LackedBy(PlayerNo player, Tick from) {
    for (Kept &kept : kept_) {
        if (kept.in_at >= from) {
            kept.has = kept.has.Without(wire::PlayerSet::Of(player));
            kept.told[player.row()] = 0;
        }
    }
}

std::optional<KeptWords::Counts> KeptWords::StoodAt(const WordsHad &had, Tick from) const {
    std::optional<Counts> stood;
    for (const auto &[since, epoch] : epochs_) {
        if (since < from) { // (one that began on that very frame is one that copy never was in)
            stood = Counts{epoch, {}, {}};
        }
    }
    if (!stood) {
        return std::nullopt;
    }
    for (PlayerNo player : AllPlayers()) {
        for (const bool large : {false, true}) {
            const std::uint32_t of = large ? WordsHad::LargeEpoch(stood->epoch) : stood->epoch;
            std::uint32_t       number = had.NumberOf(player, of);
            for (const Kept &kept : kept_) {
                if (kept.words.player == player && kept.words.epoch == of && kept.in_at >= from) {
                    number = std::min(number, kept.words.number - 1);
                }
            }
            (large ? stood->large : stood->number)[player.row()] = number;
        }
    }
    return stood;
}

std::vector<WorldCommand> KeptWords::Said(const Counts &counts, wire::PlayerSet session) {
    std::vector<WorldCommand> said;
    for (PlayerNo player : AllPlayers()) {
        if (!session.Has(player)) {
            continue;
        }
        WorldThing thing{ThingSay::kStood, 0, 1, counts.epoch, {}}; // (rev: more follow)
        for (int i = 0; i < 4; ++i) {
            thing.bytes[static_cast<std::size_t>(i)] = static_cast<unsigned char>(counts.number[player.row()] >> i * 8);
            thing.bytes[static_cast<std::size_t>(4 + i)] = static_cast<unsigned char>(counts.large[player.row()] >> i * 8);
        }
        said.push_back(WorldCommand{player, 1, 1, 0, {}, thing});
    }
    if (!said.empty()) {
        said.back().thing->rev = 0;
    }
    return said;
}

bool KeptWords::PutStood(const WorldCommand &words, WordsHad &had) {
    if (!words.thing || words.thing->say != ThingSay::kStood) {
        return false;
    }
    const auto at = [&](std::size_t from) {
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            value |= static_cast<std::uint32_t>(words.thing->bytes[from + i]) << i * 8;
        }
        return value;
    };
    if (words.thing->id <= std::numeric_limits<std::uint32_t>::max()) {
        had.Stood(words.player, static_cast<std::uint32_t>(words.thing->id), at(0), at(4), words.thing->rev == 0);
    }
    return true;
}

std::vector<WorldCommand> KeptWords::Arrives(const WorldCommand &words, WordsHad &had) {
    if (had.Closed(words.epoch) || had.Has(words.player, words.epoch, words.number)) {
        return {};
    }
    if (words.number != had.HereOf(words.player, words.epoch) + 1) {
        return {};
    }
    if (had.count == WordsHad::kMost && !std::exchange(streams_said_, true)) {
        coop::LogLine("session: the world's words came in %d streams, the most remembered: the oldest go", WordsHad::kMost);
    }
    Given(words);
    if (More(words)) {
        had.Holds(words.player, words.epoch, words.number);
        return {};
    }
    std::vector<WorldCommand> look;
    for (const Kept &kept : kept_) {
        if (SameStream(kept.words, words) && kept.words.number <= words.number && !had.Has(words.player, words.epoch, kept.words.number)) {
            look.push_back(kept.words);
        }
    }
    return look;
}

void KeptWords::TakeBack(std::uint32_t epoch, PlayerNo player, std::uint32_t last) {
    std::erase_if(kept_, [&](const Kept &kept) { return kept.words.player == player && kept.words.epoch == epoch && kept.words.number > last; });
}

void KeptWords::HasThem(wire::PlayerSet players, const WordsMark &mark) {
    for (Kept &kept : kept_) {
        if (kept.words.player == mark.player && kept.words.epoch == mark.epoch && kept.words.number <= mark.number) {
            kept.has = kept.has.With(players);
        }
    }
}

std::vector<WorldCommand> KeptWords::ToTell(PlayerNo to, Tick now, bool again) {
    std::vector<WorldCommand> tell;
    auto                      ahead = std::ranges::count_if(kept_, [&](const Kept &kept) { return Large(kept.words) && kept.told[to.row()] != 0 && !kept.has.Has(to); });
    for (Kept &kept : kept_) {
        Tick &told = kept.told[to.row()];
        if (!kept.has.Has(to) && (told == 0 || (again && now + 1 - told >= kTellAgain))) {
            if (told == 0 && Large(kept.words) && ahead++ >= kLargeAhead) {
                continue; // (as the first of them are said to be in)
            }
            told = now + 1;
            tell.push_back(kept.words);
        }
    }
    return tell;
}

std::vector<WorldCommand> KeptWords::ToGive(PlayerNo giver, std::optional<PlayerNo> leader, wire::PlayerSet group, const WordsHad &had, Tick now, int most,
                                            bool things, int large) {
    std::vector<WorldCommand> give;
    int                       plain_given = 0, large_given = 0;
    std::vector<WordsMark>    next; // each stream's number to come, what is on its way counted
    for (Kept &kept : kept_) {
        const WorldCommand &words = kept.words;
        if (had.Closed(words.epoch) || words.number <= had.HereOf(words.player, words.epoch)) {
            continue;
        }
        const bool big = Large(words);
        auto       stream = std::find_if(next.begin(), next.end(), [&](const WordsMark &one) { return one.player == words.player && one.epoch == words.epoch; });
        if (stream == next.end()) {
            stream = next.insert(next.end(), WordsMark{words.player, words.epoch, had.HereOf(words.player, words.epoch) + 1});
        }
        const bool turn = words.number == stream->number && kept.whole;
        kept.lacked = kept.lacked < 0 && (turn || !big) ? now : kept.lacked; // (a large thing's part lacks from its turn: hundreds come before it)
        if (!turn) {
            continue; // (one before it, or the last of its look, is not here yet: it waits for that one)
        }
        if (kept.given >= 0 && now - kept.given < kGiveAgain) {
            ++stream->number;
            continue;
        }
        const std::optional<PlayerNo> first = group.Has(words.player) ? std::optional<PlayerNo>(words.player) : leader;
        const Tick                    wait = first == giver ? 0 : kNextGives * (1 + giver.row());
        int       &given = big ? large_given : plain_given;
        if (now - kept.lacked < wait || given >= (big ? large : most) || (words.thing && !big && !things)) {
            continue; // (its stream stands here: those after it wait too)
        }
        ++stream->number;
        ++given;
        kept.given = now;
        give.push_back(words);
    }
    return give;
}

bool KeptWords::Lacks(const WordsHad &had, PlayerNo player, bool large) const {
    return std::ranges::any_of(kept_, [&](const Kept &kept) {
        return kept.words.player == player && kept.whole && (large || !Large(kept.words)) && !had.Has(kept.words.player, kept.words.epoch, kept.words.number);
    });
}

bool KeptWords::LacksWhere(const WordsHad &had, PlayerNo player) const {
    return std::ranges::any_of(kept_, [&](const Kept &kept) {
        const WorldCommand &words = kept.words;
        return words.player == player && kept.whole && !words.thing && !had.Closed(words.epoch) && !had.Has(words.player, words.epoch, words.number) &&
               std::any_of(words.words.begin(), words.words.begin() + words.count, [](const WorldWord &word) { return SaysWhere(word.what); });
    });
}

std::size_t KeptWords::LetGo(const WordsHad &had, wire::PlayerSet apart) {
    dropped_ = more_ ? wire::PlayerSet::FromBits(had.apart.Dropped()).value_or(wire::PlayerSet()) : wire::PlayerSet();
    const bool dropped = !dropped_.empty(); // (its copy may live and part after all, however late: KeptLooks::Keep)
    std::erase_if(kept_, [&](const Kept &kept) {
        const bool a_cut_may_ask = more_ && kept.in_at >= 0 && (dropped || kept.in_at >= at_ - kLooksKept);
        return !a_cut_may_ask && had.In(kept.words.player, kept.words.epoch, kept.words.number) && apart.Without(kept.has).empty();
    });
    std::size_t over = 0;
    for (const bool large : {false, true}) { // (the oldest of each past its most)
        const auto of = [&](const Kept &kept) { // (one held till its look's last is here is on every copy, till then)
            return Large(kept.words) == large && (had.Has(kept.words.player, kept.words.epoch, kept.words.number) ||
                                                  kept.words.number > had.HereOf(kept.words.player, kept.words.epoch));
        };
        for (auto many = static_cast<std::size_t>(std::ranges::count_if(kept_, of)); many > (large ? kMostLarge : kMost); --many, ++over) {
            const auto goes = std::ranges::find_if(kept_, of);
            gone_ = std::max(gone_, goes->in_at);
            kept_.erase(goes);
        }
    }
    return over;
}

void KeptWords::Moved() {
    for (Kept &kept : kept_) {
        std::fill(std::begin(kept.told), std::end(kept.told), Tick{0});
        kept.lacked = kept.given = kept.in_at = -1;
    }
    epochs_.clear(); // (that group's frames are other ones)
    gone_ = -1;
}

std::vector<unsigned char> KeptWords::Bytes() const {
    std::vector<unsigned char> bytes(kept_.size() * (1 + 2 + kMaxCommandBytes));
    wire::Writer               w(bytes.data(), bytes.size());
    for (const Kept &kept : kept_) {
        w.put(kept.has.Without(dropped_).bits());
        WriteCommand(w, Make(kept.words));
    }
    bytes.resize(w.size());
    return bytes;
}

bool KeptWords::Take(const unsigned char *bytes, std::size_t size, wire::PlayerSet session) {
    wire::Reader                                          r("kept words", bytes, size);
    std::vector<std::pair<WorldCommand, wire::PlayerSet>> read;
    while (r.ok() && r.left() > 0) {
        const auto                           bits = r.take<wire::PlayerSet::Bits>("kept words: has");
        const std::optional<wire::PlayerSet> has = wire::PlayerSet::FromBits(bits);
        r.fits(has.has_value(), "kept words: has", bits);
        const std::optional<Command>      command = ReadCommand(r);
        const std::optional<WorldCommand> words = command ? AsWorld(*command) : std::nullopt;
        if (!r.ok() || !has || !words || !r.fits(session.Has(words->player), "kept words: whose", words->player.number())) {
            return false;
        }
        read.emplace_back(*words, *has);
    }
    for (const auto &[words, has] : read) {
        Add(words, has, 0); // (in before any frame of this copy's: kept as long as a cut to come may ask, LetGo)
    }
    return r.ok();
}

} // namespace coop::session
