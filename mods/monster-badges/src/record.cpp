// record.cpp: see record.hpp. Jep, 2026-12-26.
#include "mods/monster-badges/record.hpp"

#include <algorithm>
#include <cmath>

#include "mods/monster-badges/twins.hpp"

namespace badges {
namespace {

void AddPoints(Record &record, int points) {
    record.points = std::min(record.points + points, kPointsMost);
}

int RankOf(int id) {
    const Form *form = FindForm(id);
    return form != nullptr ? form->rank : 0;
}

// Whether the way to `last` goes through `id`, or ends there.
bool OnWayTo(int last, int id) {
    for (const Form *form = FindForm(last); form != nullptr; form = FindForm(form->from)) {
        if (form->id == id) {
            return true;
        }
    }
    return false;
}

std::int16_t LevelOf(Badge badge, const InBox &box) {
    const int level = std::clamp<int>(box.level, 0, kLastLevel);
    return static_cast<std::int16_t>(TwinOn(Twin::kStartNotRaised) ? level : std::max<int>(level, StartOf(badge).level));
}

// The forms of the box's path up to where it stands, each only after the one before it: a row that is not this badge's gives its first form.
void OpenPath(Badge badge, const InBox &box, Record &record) {
    const int reached = std::clamp<int>(box.class_level, 0, kRanks - 1);
    for (int step = 1; step <= reached; ++step) {
        const std::int16_t id = box.path[static_cast<std::size_t>(step)];
        const Form        *form = FindForm(id);
        if (form == nullptr || form->badge != badge || !record.Has(form->from)) {
            return;
        }
        if (!record.Has(id)) {
            record.open.push_back(id);
        }
    }
}

} // namespace

bool Record::Has(int id) const {
    return std::ranges::find(open, id) != open.end();
}

bool Sound(Badge badge, const Record &record) {
    if (record.level < StartOf(badge).level || record.level > kLastLevel || record.points < 0 || record.points > kPointsMost ||
        !std::isfinite(record.life) || record.life < 0 || record.life > kLifeMost) {
        return false;
    }
    for (int i = 0; i < kStats; ++i) {
        const auto at = static_cast<std::size_t>(i);
        const int  built_in = StartOf(badge).built_in[at];
        if (record.bonus[at] < built_in || record.bonus[at] > std::max(built_in, HighestCap(badge, static_cast<Stat>(i)))) {
            return false;
        }
    }
    if (record.open.empty() || record.open.front() != StartOf(badge).form) {
        return false;
    }
    for (auto at = record.open.begin(); at != record.open.end(); ++at) {
        const Form *form = FindForm(*at);
        if (form == nullptr || form->badge != badge || std::find(record.open.begin(), at, *at) != at ||
            (at != record.open.begin() && std::find(record.open.begin(), at, form->from) == at)) {
            return false;
        }
    }
    return record.Has(record.form);
}

ForBox ToBox(const Record &record) {
    std::int16_t last = record.open.front();
    for (const std::int16_t id : record.open) {
        const int rank = RankOf(id), most = RankOf(last);
        if (rank > most || (rank == most && OnWayTo(id, record.form) && !OnWayTo(last, record.form))) {
            last = id;
        }
    }
    return {record.level, static_cast<std::int16_t>(RankOf(last) - 1), last, OnWayTo(last, record.form) ? record.form : last};
}

Record FromBox(Badge badge, const InBox &box, float life) {
    const Start &start = StartOf(badge);
    Record       record;
    record.level = LevelOf(badge, box);
    record.bonus = start.built_in;
    record.open = {start.form};
    record.life = life;
    AddPoints(record, std::max(0, record.level - start.level) * kPointsALevel);
    OpenPath(badge, box, record);
    record.form = record.Has(box.form) ? box.form : ToBox(record).last;
    return record;
}

Record FromBoth(Badge badge, const InBox &box, const Record &kept, float life, bool same_save) {
    Record    record = kept;
    const int level = LevelOf(badge, box);
    if (level > kept.level && !TwinOn(Twin::kLevelOfFile)) {
        LevelReached(record, level);
    }
    record.life = std::min(kept.life, life);
    if (same_save) {
        return record;
    }
    // Played since without the mod: what the plain game opened is open, and a form chosen there is the one it stands in. The box may show
    // another than the record only because its path has no place for that one: then nobody chose.
    if (!TwinOn(Twin::kPathNotRead)) {
        OpenPath(badge, box, record);
    }
    if (box.form != ToBox(kept).form && record.Has(box.form)) {
        record.form = box.form;
    }
    return record;
}

Stats Gain(const Record &record, const Stats &sphere) {
    Stats       gain{};
    const Form *form = FindForm(record.form);
    for (int i = 0; form != nullptr && i < kStats; ++i) {
        const auto at = static_cast<std::size_t>(i);
        const int  room = TwinOn(Twin::kSpendPastCap) ? sphere[at] : CapOf(*form, static_cast<Stat>(i)) - record.bonus[at];
        gain[at] = static_cast<std::int16_t>(std::max(0, std::min<int>(sphere[at], room))); // (a bonus from a higher form stays: less counts here)
    }
    return gain;
}

Said Spend(Record &record, const Stats &sphere, int cost) {
    const Stats gain = Gain(record, sphere);
    if (std::ranges::all_of(gain, [](int each) { return each == 0; })) {
        return Said::kNothingToGain;
    }
    if (cost < 0 || cost > record.points) {
        return Said::kPointsShort;
    }
    record.points -= cost;
    for (std::size_t at = 0; at < gain.size(); ++at) {
        record.bonus[at] = static_cast<std::int16_t>(record.bonus[at] + gain[at]);
    }
    return Said::kDone;
}

Said CanOpen(const Record &record, int id) {
    const Form *form = FindForm(id);
    if (record.Has(id)) {
        return Said::kOpenAlready;
    }
    if (form == nullptr || !record.Has(form->from) || (form->from != record.form && !TwinOn(Twin::kOpenAnywhere))) {
        return Said::kNotFromHere;
    }
    for (std::size_t at = 0; at < form->needs.size(); ++at) {
        if (record.bonus[at] < form->needs[at]) {
            return Said::kNeedsMore;
        }
    }
    return Said::kDone;
}

Said Open(Record &record, int id) {
    const Said said = CanOpen(record, id);
    if (said == Said::kDone) {
        record.open.push_back(static_cast<std::int16_t>(id));
    }
    return said;
}

Said Take(Record &record, int id) {
    if (!record.Has(id)) {
        return Said::kNotOpen;
    }
    record.form = static_cast<std::int16_t>(id);
    return Said::kDone;
}

void LevelReached(Record &record, int level) {
    level = std::min(level, kLastLevel);
    if (level > record.level) {
        AddPoints(record, (level - record.level) * kPointsALevel);
        record.level = static_cast<std::int16_t>(level);
    }
}

void GaugePastLast(Record &record) {
    if (record.level == kLastLevel) {
        AddPoints(record, kPointsALevel);
    }
}

} // namespace badges
