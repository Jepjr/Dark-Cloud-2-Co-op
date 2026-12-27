// record_file.cpp: see record_file.hpp. Jep, 2026-12-26.
#include "mods/monster-badges/record_file.hpp"

#include <cstring>
#include <type_traits>

#include "mods/monster-badges/twins.hpp"

namespace badges {
namespace {

constexpr char          kMagic[8] = {'D', 'C', '2', 'B', 'A', 'D', 'G', 'E'};
constexpr std::uint32_t kVersion = 1;

// FNV-1a, over all that stands before it: a byte changed anywhere is seen.
std::uint64_t SumOf(std::span<const unsigned char> bytes) {
    std::uint64_t sum = 0xcbf29ce484222325u;
    for (const unsigned char byte : bytes) {
        sum = (sum ^ byte) * 0x100000001b3u;
    }
    return sum;
}

template <class T> void Put(std::vector<unsigned char> &bytes, const T &value) {
    static_assert(std::is_arithmetic_v<T>);
    const auto *at = reinterpret_cast<const unsigned char *>(&value);
    bytes.insert(bytes.end(), at, at + sizeof value);
}

// The one reader: past the end it fails, and stays failed.
class Reader {
public:
    explicit Reader(std::span<const unsigned char> bytes) : left_(bytes) {}
    template <class T> T Next() {
        T value{};
        ok_ = ok_ && left_.size() >= sizeof value;
        if (ok_) {
            std::memcpy(&value, left_.data(), sizeof value);
            left_ = left_.subspan(sizeof value);
        }
        return value;
    }
    bool Good() const {
        return ok_;
    }
    bool AtEnd() const {
        return ok_ && left_.empty();
    }

private:
    std::span<const unsigned char> left_;
    bool                           ok_ = true;
};

bool ReadRecord(Reader &reader, Record &record) {
    record.level = reader.Next<std::int16_t>();
    record.points = reader.Next<std::int32_t>();
    for (std::int16_t &each : record.bonus) {
        each = reader.Next<std::int16_t>();
    }
    record.form = reader.Next<std::int16_t>();
    record.life = reader.Next<float>();
    record.open.resize(reader.Next<std::uint8_t>());
    for (std::int16_t &id : record.open) {
        id = reader.Next<std::int16_t>();
    }
    return reader.Good();
}

} // namespace

std::vector<unsigned char> ToBytes(const Kept &kept) {
    std::vector<unsigned char> bytes(std::begin(kMagic), std::end(kMagic));
    Put(bytes, kVersion);
    Put(bytes, kept.mark.counter);
    Put(bytes, kept.mark.played);
    for (const std::optional<Record> &record : kept.records) { // (all ten places, in the box's order)
        Put(bytes, static_cast<std::uint8_t>(record.has_value()));
        if (!record) {
            continue;
        }
        Put(bytes, record->level);
        Put(bytes, record->points);
        for (const std::int16_t each : record->bonus) {
            Put(bytes, each);
        }
        Put(bytes, record->form);
        Put(bytes, record->life);
        Put(bytes, static_cast<std::uint8_t>(record->open.size()));
        for (const std::int16_t id : record->open) {
            Put(bytes, id);
        }
    }
    Put(bytes, SumOf(bytes));
    return bytes;
}

Reads FromBytes(std::span<const unsigned char> bytes, Kept &kept) {
    constexpr std::size_t kHead = sizeof kMagic + sizeof kVersion, kSum = sizeof(std::uint64_t);
    if (bytes.size() < kHead + kSum || bytes.size() > kFileMost || std::memcmp(bytes.data(), kMagic, sizeof kMagic) != 0) {
        return Reads::kStrange;
    }
    const auto before = bytes.first(bytes.size() - kSum);
    if (Reader(bytes.last(kSum)).Next<std::uint64_t>() != SumOf(before) && !TwinOn(Twin::kSumUnchecked)) {
        return Reads::kStrange; // (first: a version that is a broken byte is no newer file)
    }
    Reader     reader(before.subspan(sizeof kMagic));
    const auto version = reader.Next<std::uint32_t>();
    if (version != kVersion) {
        return version > kVersion ? Reads::kNewer : Reads::kStrange;
    }
    Kept read;
    read.mark.counter = reader.Next<std::uint64_t>();
    read.mark.played = reader.Next<std::int64_t>();
    for (int place = 0; place < kBadges; ++place) {
        const auto has = reader.Next<std::uint8_t>();
        if (has > 1) {
            return Reads::kStrange;
        }
        if (has == 1) {
            Record &record = read.records[static_cast<std::size_t>(place)].emplace();
            if (!ReadRecord(reader, record) || !(Sound(static_cast<Badge>(place), record) || TwinOn(Twin::kNumbersUnchecked))) {
                return Reads::kStrange;
            }
        }
    }
    if (!reader.AtEnd() || read.mark.played < 0) {
        return Reads::kStrange;
    }
    kept = std::move(read);
    return Reads::kWhole;
}

bool IsWhole(std::span<const unsigned char> bytes) {
    Kept kept;
    return FromBytes(bytes, kept) == Reads::kWhole;
}

Goes GoesWith(const Kept &kept, const Mark &save, const Box &box) {
    for (std::size_t place = 0; place < box.size() && !TwinOn(Twin::kLowerBadges); ++place) {
        const std::optional<Record> &record = kept.records[place];
        if (record && (!box[place].won || box[place].level < record->level)) {
            return Goes::kAnother; // (a badge is never lost and its level never falls)
        }
    }
    if (kept.mark == save) {
        return Goes::kThisSave;
    }
    return save.played >= kept.mark.played || TwinOn(Twin::kAnyMark) ? Goes::kPlayedOn : Goes::kAnother;
}

Loaded Load(const std::vector<unsigned char> *bytes, const Mark &save, const Box &box, float life) {
    Loaded loaded;
    Kept   kept;
    Goes   goes = Goes::kAnother;
    if (bytes == nullptr) {
        loaded.said = "no file of the badges beside the save: read from the game's own box";
    } else if (const Reads reads = FromBytes(*bytes, kept); reads != Reads::kWhole) {
        loaded.file = Loaded::File::kUnreadable;
        loaded.said = reads == Reads::kNewer ? "the badges' file is of a newer version of the mod: read from the game's own box"
                                             : "the badges' file is cut or strange: read from the game's own box";
    } else if (goes = GoesWith(kept, save, box); goes == Goes::kAnother) {
        loaded.file = Loaded::File::kAnother;
        loaded.said = "the badges' file is of another playthrough, or of later in this one: read from the game's own box";
    } else {
        loaded.file = Loaded::File::kUsed;
        loaded.said = goes == Goes::kThisSave ? "the badges' file is this save's" : "the badges' file is of an earlier save here: what was won since is read from the game's own box";
    }
    loaded.said += " (this save " + std::to_string(save.counter) + " at " + std::to_string(save.played) + ", the file " + std::to_string(kept.mark.counter) + " at " +
                   std::to_string(kept.mark.played) + ")";
    for (std::size_t place = 0; place < box.size(); ++place) {
        if (!box[place].won) {
            continue;
        }
        const auto                   badge = static_cast<Badge>(place);
        const std::optional<Record> &record = kept.records[place];
        loaded.records[place] = loaded.file == Loaded::File::kUsed && record ? FromBoth(badge, box[place], *record, life, goes == Goes::kThisSave)
                                                                             : FromBox(badge, box[place], life);
    }
    return loaded;
}

} // namespace badges
