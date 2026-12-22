// mod_saved.cpp: see mod_saved.hpp. Jep, 2026-12-23.
#include "coop/players/mod_saved.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <system_error>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/file_reader.hpp"
#include "coop/players/players.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/state/mod_values.hpp"

namespace coop::saved {
namespace {

// Names not registered here that are kept, and names there may be in all, of the world's or a profile's.
constexpr std::size_t NotHereMost(mods::Whose whose) {
    return whose == mods::Whose::kWorld ? kWorldNotHereMost : kNotHereMost;
}
constexpr std::size_t ValuesMost(mods::Whose whose) {
    return static_cast<std::size_t>(mods::kMostValues) + NotHereMost(whose);
}
constexpr std::size_t kProfilesMost = 2048; // (as many as bags, and as many with values alone)
// One bound for the file, for what an arriver takes and for what the mods register (state mod_values.hpp kMostKept): with every value there
// can be, registered or not, as large as one may be, the world's and those of kKeptProfiles players are held.
constexpr std::size_t kValueBytes = 1 + mods::kNameMost + 2 + mods::kMostBytes;
static_assert(mods::kKeptProfiles * (sizeof(Profile) + 1 + ValuesMost(mods::Whose::kPlayer) * kValueBytes) + 1 + ValuesMost(mods::Whose::kWorld) * kValueBytes + sizeof(Profile) + 4 <=
                  mods::kMostKept,
              "what the mods may register is held for the world and kKeptProfiles players");

constexpr char kMagic[8] = {'D', 'C', '2', 'M', 'O', 'D', 'S', '1'}; // (then the save's counter and play time, then Write's bytes)

template <class Act> void EachValue(mods::Whose whose, Act act) {
    for (int i = 0; i < mods::Count(); ++i) {
        if (const mods::Registered &mod = mods::At(i); mod.whose == whose && mod.lasts == mods::Lasts::kSave && !mod.left) {
            act(mod);
        }
    }
}

const Value *Find(const Values &values, std::string_view name) {
    const auto found = std::ranges::find(values, name, &Value::name);
    return found != values.end() ? &*found : nullptr;
}

// The kept bytes, or the start value where there are none of its size.
const unsigned char *Fitting(const mods::Registered &mod, std::span<const unsigned char> kept) {
    if (kept.size() == mod.bytes) {
        return kept.data();
    }
    if (!kept.empty()) {
        LogLine("mods: %s: kept with the save with %zu bytes, %zu here: it starts at its start value\n", mod.name, kept.size(), mod.bytes);
    }
    return mod.start;
}
const unsigned char *FromList(const mods::Registered &mod, const Values &values) {
    const Value *value = Find(values, mod.name);
    return Fitting(mod, value != nullptr ? std::span<const unsigned char>(value->bytes) : std::span<const unsigned char>());
}

bool IsName(std::string_view name) {
    return !name.empty() && name.size() <= mods::kNameMost && std::ranges::all_of(name, [](char c) { return c > ' ' && c <= '~'; });
}

} // namespace

Values World() {
    Values values;
    EachValue(mods::Whose::kWorld, [&](const mods::Registered &mod) { values.push_back({mod.name, {mod.at, mod.at + mod.bytes}}); });
    return values;
}

Values PutWorld(const Values &values) {
    Values rest = values;
    EachValue(mods::Whose::kWorld, [&](const mods::Registered &mod) {
        std::memcpy(mod.at, FromList(mod, values), mod.bytes);
        std::erase_if(rest, [&](const Value &value) { return value.name == mod.name; });
    });
    return rest;
}

Values Record() {
    Values values;
    EachValue(mods::Whose::kPlayer, [&](const mods::Registered &mod) { values.push_back({mod.name, {mod.at, mod.at + mod.bytes}}); });
    return values;
}

void PutRecord(const Values &values) {
    EachValue(mods::Whose::kPlayer, [&](const mods::Registered &mod) { std::memcpy(mod.at, FromList(mod, values), mod.bytes); });
}

Values Seat(PlayerNo player) {
    Values values;
    EachValue(mods::Whose::kPlayer, [&](const mods::Registered &mod) { values.push_back({mod.name, swap::SavedMod(player, mod)}); });
    return values;
}

void PutSeat(PlayerNo player, const Values &values) {
    EachValue(mods::Whose::kPlayer, [&](const mods::Registered &mod) { swap::PutSavedMod(player, mod, FromList(mod, values)); });
}

Values NotHere(const Values &values) {
    Values rest = values;
    EachValue(mods::Whose::kPlayer, [&](const mods::Registered &mod) { std::erase_if(rest, [&](const Value &value) { return value.name == mod.name; }); });
    return rest;
}

Values Both(Values first, const Values &second) {
    for (const Value &value : second) {
        if (Find(first, value.name) == nullptr) {
            first.push_back(value);
        }
    }
    return first;
}

namespace {

// A list's bytes: the count of its values, each value's name (its length first), size and bytes. Of the names not registered for whose they
// are, the first NotHereMost; let_go counts the others.
void PutValues(std::vector<unsigned char> &to, const Values &values, mods::Whose whose, std::size_t &let_go) {
    std::vector<const Value *> kept;
    std::size_t                not_here = 0;
    for (const Value &value : values) {
        bool here = false;
        EachValue(whose, [&](const mods::Registered &mod) { here = here || value.name == mod.name; });
        if (!here && ++not_here > NotHereMost(whose)) {
            ++let_go;
            continue;
        }
        kept.push_back(&value);
    }
    Put(to, static_cast<std::uint8_t>(kept.size()));
    for (const Value *value : kept) {
        Put(to, static_cast<std::uint8_t>(value->name.size()));
        to.insert(to.end(), value->name.begin(), value->name.end());
        Put(to, static_cast<std::uint16_t>(value->bytes.size()));
        to.insert(to.end(), value->bytes.begin(), value->bytes.end());
    }
}

bool TakeValues(FileReader &reader, Values &values, mods::Whose whose) {
    std::uint8_t count = 0;
    if (!reader.Value(count) || count > ValuesMost(whose)) {
        return false;
    }
    values.resize(count);
    for (Value &value : values) {
        std::uint8_t                   length = 0;
        std::uint16_t                  size = 0;
        std::span<const unsigned char> name, held;
        if (!reader.Value(length) || !reader.Piece(name, length) || !reader.Value(size) || size == 0 || size > mods::kMostBytes || !reader.Piece(held, size)) {
            return false;
        }
        value.name.assign(name.begin(), name.end());
        if (!IsName(value.name)) {
            return false;
        }
        value.bytes.assign(held.begin(), held.end());
    }
    return true;
}

std::filesystem::path PathOf(const std::filesystem::path &save) {
    std::filesystem::path path = save;
    path += ".coop-mods";
    return path;
}
constexpr std::size_t kHead = sizeof kMagic + sizeof(std::uint64_t) + sizeof(std::int64_t);

std::optional<ModsKept> InFile(const std::vector<unsigned char> &bytes, Stamp &stamp) {
    FileReader reader(bytes);
    char       magic[sizeof kMagic]{};
    if (!reader.Value(magic) || std::memcmp(magic, kMagic, sizeof kMagic) != 0 || !reader.Value(stamp.counter) || !reader.Value(stamp.played) || stamp.played < 0) {
        return std::nullopt;
    }
    return Read(reader.Rest());
}
bool IsFile(const std::vector<unsigned char> &bytes) {
    Stamp stamp;
    return InFile(bytes, stamp).has_value();
}
// "12:34:56"
std::string Time(std::int64_t played) {
    const std::int64_t seconds = played / 50;
    char               text[48];
    std::snprintf(text, sizeof text, "%lld:%02lld:%02lld", static_cast<long long>(seconds / 3600), static_cast<long long>(seconds / 60 % 60), static_cast<long long>(seconds % 60));
    return text;
}

} // namespace

// Whose the save's own bag was, the world's list, the count of profiles, then each: its name and its list.
void Write(std::vector<unsigned char> &to, const ModsKept &held) {
    if (SwitchOn(TestSwitch::kModSaveLost)) { // (the twin: no value is kept)
        return;
    }
    std::vector<unsigned char> bytes, world;
    std::uint32_t              profiles = 0;
    std::size_t                let_go = 0;
    PutValues(world, held.world, mods::Whose::kWorld, let_go);
    for (const OfProfile &of : held.each) {
        std::vector<unsigned char> own;
        Put(own, of.profile);
        PutValues(own, of.values, mods::Whose::kPlayer, let_go);
        if (own.size() == sizeof of.profile + 1) { // (none)
            continue;
        }
        if (profiles == kProfilesMost || sizeof held.record + world.size() + sizeof profiles + bytes.size() + own.size() > mods::kMostKept) {
            let_go += of.values.size();
            continue;
        }
        bytes.insert(bytes.end(), own.begin(), own.end());
        ++profiles;
    }
    if (let_go > 0) {
        LogLine("mods: %zu values kept with the save are past what is held: let go\n", let_go);
    }
    if (profiles > 0 || world.size() > 1) {
        Put(to, held.record);
        to.insert(to.end(), world.begin(), world.end());
        Put(to, profiles);
        to.insert(to.end(), bytes.begin(), bytes.end());
    }
}

std::optional<ModsKept> Read(std::span<const unsigned char> bytes) {
    FileReader    reader(bytes);
    ModsKept          held;
    std::uint32_t profiles = 0;
    if (bytes.size() > mods::kMostKept || !reader.Value(held.record) || !TakeValues(reader, held.world, mods::Whose::kWorld) || !reader.Value(profiles) || profiles > kProfilesMost) {
        return std::nullopt;
    }
    held.each.resize(profiles);
    std::set<Profile> named;
    for (OfProfile &of : held.each) {
        if (!reader.Value(of.profile) || !named.insert(of.profile).second || !TakeValues(reader, of.values, mods::Whose::kPlayer) || of.values.empty()) {
            return std::nullopt;
        }
    }
    return reader.AtEnd() ? std::optional(std::move(held)) : std::nullopt;
}

void WriteBeside(const std::filesystem::path &save, const ModsKept &held, Stamp stamp, kept::Patience &patience) {
    const std::filesystem::path path = PathOf(save);
    std::vector<unsigned char>  bytes;
    Put(bytes, kMagic);
    Put(bytes, stamp.counter);
    Put(bytes, stamp.played);
    Write(bytes, held);
    if (bytes.size() == kHead) { // (nothing to keep. What a load finds is written back, so a file there is another playthrough's, or was not read)
        std::error_code error;
        if (std::filesystem::exists(path, error)) {
            kept::Another(path);
            kept::Write(path, kHead + mods::kMostKept, IsFile, {}, patience);
        }
        return;
    }
    const bool saved = kept::Write(path, kHead + mods::kMostKept, IsFile, bytes, patience);
    LogLine("mods: what is kept with the save %s beside it, %zu bytes, counter %llu\n", saved ? "saved" : "NOT saved", bytes.size(), static_cast<unsigned long long>(stamp.counter));
}

ModsKept ReadBeside(const std::filesystem::path &save, Stamp stamp, kept::Patience &patience) {
    const std::filesystem::path path = PathOf(save);
    std::vector<unsigned char>  bytes;
    Stamp                       file;
    const kept::Found           found = kept::Read(path, kHead + mods::kMostKept, bytes, patience);
    if (found == kept::Found::kNone && !(World().empty() && Record().empty())) {
        LogLine("mods: no file of theirs beside the save: every value is at its start\n");
    }
    if (found != kept::Found::kRead) {
        return {};
    }
    std::optional<ModsKept> held = InFile(bytes, file);
    if (!held) {
        kept::NotRead(path);
        return {};
    }
    const auto counter = static_cast<unsigned long long>(stamp.counter), of = static_cast<unsigned long long>(file.counter);
    held->this_save = file.counter == stamp.counter && file.played == stamp.played;
    if (held->this_save) {
        LogLine("mods: what is kept with the save read: %zu of the world's, %zu players', counter %llu\n", held->world.size(), held->each.size(), counter);
        return std::move(*held);
    }
    kept::Another(path); // (used or not, it is kept beside before a save goes there)
    const std::string played = Time(stamp.played), then = Time(file.played);
    if (stamp.played < file.played) {
        LogLine("mods: what is kept beside the save is not this playthrough's, or of later in it (it was written at play time %s, counter %llu; this save is at %s, counter %llu): not used, "
                "every value is at its start; the next save keeps that file as %s.other\n",
                then.c_str(), of, played.c_str(), counter, path.filename().string().c_str());
        return {};
    }
    LogLine("mods: what is kept beside the save was written with another save there (play time %s, counter %llu; this one's %s, %llu): every value is as it was at that one\n", then.c_str(), of,
            played.c_str(), counter);
    return std::move(*held);
}

} // namespace coop::saved
