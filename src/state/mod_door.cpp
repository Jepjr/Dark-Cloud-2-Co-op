// mod_door.cpp: see mod_door.hpp. Jep, 2026-12-21.
#include "coop/state/mod_door.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/image.hpp"
#include "coop/state/mod_values.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/snapshot.hpp"

namespace coop::mods {
namespace {

struct ActLine {
    char          name[kNameMost + 1];
    std::uint32_t id;
    std::size_t   bytes;
    ActBytes      run;
    void         *context;
};

// CONST: what the mods registered before the first place, the same on every copy with the same mods, and nothing after (Shut).
// Made before any static's initializer runs: a mod may call from its own.
struct Door {
    Registered    values[kMostHere]{};
    unsigned char start[kMostValues][kMostBytes]{};
    std::vector<unsigned char> found_start{}; // the start bytes of those the build found, one after another
    int           count = 0;
    ActLine       acts[kMostActs]{};
    int           act_count = 0;
    char          asked[kNameMost + 1]{}; // the name last asked, for Say
    bool          shut = false;
    std::uint64_t digest = 0; // (as it was shut)
};
constinit Door g_door;

// LOCAL, lifetime: session. The memory lent to a mod that has none in this program (AddRoom). Not in the state set as a whole, which
// would take 64 KB of zeros with every state while no mod is there: each piece lent is a registered value, so a region, a part and a reset of
// its own like any other (AddRegions), and the rest is never written.
struct Rooms {
    alignas(16) unsigned char of[kMostValues][kMostBytes];
};
constinit Rooms g_rooms{};

// LOCAL, lifetime: session. What each player's own parts on this copy did and no frame's input carries yet.
struct Said {
    SaidActs of[kMaxPlayers];
    bool     from_step = false; // (a Do from the step refused, and said once)
};
constinit Said g_said;

// CONST: who knows the game's own variables (snapshot.cpp's list by the link map, said by that unit's start, so that this one needs none
// of it); nullptr: nobody.
constinit bool (*g_game_holds)(const void *at, std::size_t bytes) = nullptr;
// CONST: who reads the build's list of the mods' variables, said by snapshot.cpp's start; nullptr: nobody.
constinit void (*g_found_by)() = nullptr;

// "package.id:thing": a package's id as MoonFactory has them, one colon, the thing's own name.
bool NameFits(std::string_view name) {
    const std::size_t colon = name.find(':');
    return name.size() <= kNameMost && colon != name.npos && colon >= 3 && colon + 1 < name.size() && name.find(':', colon + 1) == name.npos &&
           std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ':'; });
}

std::uint32_t IdOf(std::string_view name) {
    state::Sum sum;
    sum.Bytes(name.data(), name.size());
    const auto id = static_cast<std::uint32_t>(sum.value() ^ (sum.value() >> 32));
    return id != 0 ? id : 1;
}

void Asked(const char *name) {
    std::memset(g_door.asked, 0, sizeof g_door.asked);
    std::strncpy(g_door.asked, name != nullptr ? name : "", sizeof g_door.asked - 1);
}

const ActLine *ActOf(std::uint32_t id) {
    const std::span<const ActLine> acts(g_door.acts, static_cast<std::size_t>(g_door.act_count));
    const auto                     found = std::ranges::find(acts, id, &ActLine::id);
    return found != acts.end() ? &*found : nullptr;
}

// A part takes no argument, so each place of the list has its own routine.
template <int kWhich> void WorldValue(state::Fields &fields) {
    fields.Field("value", g_door.values[kWhich].at, g_door.values[kWhich].bytes);
}
template <int... kWhich> constexpr std::array<state::WorldPart, sizeof...(kWhich)> WorldValues(std::integer_sequence<int, kWhich...>) {
    return {WorldValue<kWhich>...};
}
constexpr auto kWorldValues = WorldValues(std::make_integer_sequence<int, kMostHere>());

// (A value kept with the save is the loaded world's, as the bags are: no session's start or end ends it: players mod_saved.hpp.)
void Reset(bool place_alone) {
    for (int i = 0; i < g_door.count; ++i) {
        if (const Registered &value = g_door.values[i]; !value.left && value.lasts != Lasts::kSave && (!place_alone || value.lasts == Lasts::kPlace)) {
            std::memcpy(value.at, value.start, value.bytes);
        }
    }
}

} // namespace

Answer AddValue(const char *name, void *at, std::size_t bytes, Whose whose, Lasts lasts) {
    Asked(name);
    const std::span<const Registered> values(g_door.values, static_cast<std::size_t>(g_door.count));
    auto                             *from = static_cast<unsigned char *>(at);
    if (g_door.shut) {
        return Answer::kLate;
    }
    if (name == nullptr || !NameFits(name)) {
        return Answer::kName;
    }
    if (std::ranges::any_of(values, [&](const Registered &value) { return std::strcmp(value.name, name) == 0; })) {
        return Answer::kNameTwice;
    }
    if (bytes == 0 || bytes > kMostBytes) {
        return Answer::kSize;
    }
    const std::uintptr_t base = state::ImageBase(), here = reinterpret_cast<std::uintptr_t>(at);
    if (here < base || !state::ImageWritable(here - base, bytes)) {
        return Answer::kNotOwn;
    }
    if (std::ranges::any_of(values, [&](const Registered &value) { return from < value.at + value.bytes && value.at < from + bytes; })) {
        return Answer::kOverlaps;
    }
    if (g_door.count == kMostValues) {
        return Answer::kFull;
    }
    unsigned char *start = g_door.start[g_door.count];
    std::memcpy(start, at, bytes);
    Registered &value = g_door.values[g_door.count++];
    value = Registered{};
    value.at = from, value.bytes = bytes, value.whose = whose, value.lasts = lasts, value.start = start;
    std::strcpy(value.name, name);
    std::strcat(std::strcpy(value.part, "mod "), name);
    return Answer::kTaken;
}

Answer AddRoom(const char *name, std::size_t bytes, Whose whose, Lasts lasts, void **at) {
    unsigned char *room = g_rooms.of[std::min(g_door.count, kMostValues - 1)]; // (the piece of the value it would become; full is refused before it is given)
    const Answer   answer = g_door.count == kMostValues && !g_door.shut ? (Asked(name), Answer::kFull) : AddValue(name, room, bytes, whose, lasts);
    *at = answer == Answer::kTaken ? room : nullptr;
    if (answer == Answer::kTaken) {
        g_door.values[g_door.count - 1].room = g_door.count;
    }
    return answer;
}

Answer AddAct(const char *name, std::size_t bytes, ActBytes run, void *context) {
    Asked(name);
    if (g_door.shut) {
        return Answer::kLate;
    }
    if (name == nullptr || !NameFits(name)) {
        return Answer::kName;
    }
    const std::uint32_t id = IdOf(name);
    if (ActOf(id) != nullptr) {
        return Answer::kNameTwice;
    }
    if (bytes == 0 || bytes > kActBytes) {
        return Answer::kSize;
    }
    if (run == nullptr) {
        return Answer::kNoRoutine;
    }
    if (g_door.act_count == kMostActs) {
        return Answer::kFull;
    }
    ActLine &act = g_door.acts[g_door.act_count++];
    act = ActLine{{}, id, bytes, run, context};
    std::strcpy(act.name, name);
    return Answer::kTaken;
}

bool DoBytes(PlayerNo player, const char *name, const void *act, std::size_t bytes) {
    const ActLine *line = name != nullptr ? ActOf(IdOf(name)) : nullptr;
    SaidActs      &said = g_said.of[player.row()];
    if (!InOwnScope()) { // (the step runs on every copy: each would say it, and one of them has the player's input)
        if (!std::exchange(g_said.from_step, true)) {
            LogLine("mods: %s: an act is said from a menu or a draw, never from the game's step, where the value itself is changed: not said\n", name != nullptr ? name : "");
        }
        return false;
    }
    if (line == nullptr || line->bytes != bytes || said.count == SaidActs::kMost) {
        return false;
    }
    SaidAct &one = said.list[static_cast<std::size_t>(said.count++)];
    one = SaidAct{line->id, static_cast<int>(bytes), {}};
    std::memcpy(one.bytes.data(), act, bytes);
    return true;
}

const char *Words(Answer answer) {
    switch (answer) {
        case Answer::kTaken: return "registered";
        case Answer::kName: return "its name must be package.id:thing, at most 88 of a-z, 0-9, '.', '_' and '-'";
        case Answer::kNameTwice: return "this name is registered already";
        case Answer::kSize: return "it is empty or too large (a value 4096 bytes, an act 60)";
        case Answer::kNotOwn: return "it is not a global of this program (a local variable, memory from new, or a library's own)";
        case Answer::kOverlaps: return "part of it is registered already under another name";
        case Answer::kFull: return "there is no room for another (16 values, 16 acts)";
        case Answer::kLate: return "the game has started: register before its first place and its first load of a save";
        case Answer::kNoRoutine: return "it has no routine to run";
        case Answer::kCount: break;
    }
    return "?";
}

bool Say(Answer answer) {
    if (answer != Answer::kTaken) {
        LogLine("mods: %s: %s\n", g_door.asked, Words(answer));
    }
    return answer == Answer::kTaken;
}

std::string Listed() {
    std::vector<std::string> values, acts;
    char                     line[2 * kNameMost + 120], lent[40];
    for (int i = 0; i < g_door.count; ++i) {
        const Registered &value = g_door.values[i];
        if (value.found()) { // (not how it starts: it may count since the game began, and an arriver takes what it is there)
            std::snprintf(line, sizeof line, "%s: a variable of %zu bytes, %zu numbers\n", value.name, value.bytes, value.numbers.size());
            values.emplace_back(line);
            continue;
        }
        state::Sum start;
        start.Bytes(value.start, value.bytes);
        // (a state goes from copy to copy by address: the same values in other pieces, as the calls came in another order, are no alike)
        std::snprintf(lent, sizeof lent, value.room == 0 ? "" : ", in lent piece %d", value.room);
        std::snprintf(line, sizeof line, "%s: a value of %zu bytes, %s, %s, starting as %016llx%s\n", value.name, value.bytes,
                      value.whose == Whose::kPlayer ? "each player's" : "the world's", value.lasts == Lasts::kPlace ? "until the place ends" : value.lasts == Lasts::kSession ? "until the session ends" : "kept with the save",
                      static_cast<unsigned long long>(start.value()), lent);
        values.emplace_back(line);
    }
    for (int i = 0; i < g_door.act_count; ++i) {
        std::snprintf(line, sizeof line, "%s: an act of %zu bytes\n", g_door.acts[i].name, g_door.acts[i].bytes);
        acts.emplace_back(line);
    }
    std::ranges::sort(values);
    std::ranges::sort(acts);
    std::string all;
    for (const std::vector<std::string> *each : {&values, &acts}) {
        for (const std::string &one : *each) {
            all += one;
        }
    }
    return all;
}

std::string Unlike(std::string_view theirs) {
    const std::string here = Listed();
    if (theirs == here) {
        return {};
    }
    const auto lines = [](std::string_view text) {
        std::vector<std::string> all;
        for (std::size_t end = 0; !text.empty(); text.remove_prefix(std::min(end + 1, text.size()))) {
            end = std::min(text.find('\n'), text.size());
            std::string one(text.substr(0, std::min<std::size_t>(end, 2 * kNameMost + 120)));
            std::ranges::replace_if(one, [](char c) { return c < ' ' || c > '~'; }, '?'); // (another PC's bytes, for a log)
            all.push_back(one);
        }
        return all;
    };
    const std::vector<std::string> ours = lines(here), there = lines(theirs);
    const auto                     name = [](const std::string &one) { return one.substr(0, one.find(": ")); };
    for (const std::string &one : ours) {
        if (std::ranges::find(there, one) == there.end()) {
            const auto same = std::ranges::find(there, name(one), name);
            return same == there.end() ? name(one) + " is registered here and not there" : "here " + one + "; there " + *same;
        }
    }
    for (const std::string &one : there) {
        if (std::ranges::find(ours, one) == ours.end()) {
            return name(one) + " is registered there and not here";
        }
    }
    return "the same mods, said otherwise";
}

std::uint64_t Digest() {
    const std::string all = Listed();
    state::Sum        sum;
    sum.Bytes(all.data(), all.size());
    return all.empty() ? 0 : std::max<std::uint64_t>(sum.value(), 1);
}

bool Shut() {
    if (g_door.shut) {
        return false;
    }
    g_door.shut = true;
    if (g_found_by != nullptr) {
        g_found_by();
    }
    const auto games = [](const Registered &value) {
        const bool its = g_game_holds != nullptr && g_game_holds(value.at, value.bytes);
        if (its) {
            LogLine("mods: %s: %s\n", value.name, "a variable of the game's or co-op's own, alike on every PC already: left to it, never reset");
        }
        return its;
    };
    g_door.count = static_cast<int>(std::remove_if(g_door.values, g_door.values + g_door.count, games) - g_door.values);
    std::sort(g_door.values, g_door.values + g_door.count, [](const Registered &a, const Registered &b) { 
        const int by = std::strcmp(a.name, b.name); // (those the build found last: swap_set.cpp ModDoorShut)
        return a.found() != b.found() ? b.found() : by != 0 ? by < 0 : a.at < b.at;
    });
    g_door.digest = Digest();
    if (g_door.digest != 0) {
        LogLine("mods: %d values and %d acts registered, digest %016llx\n", g_door.count, g_door.act_count, static_cast<unsigned long long>(g_door.digest));
    }
    return true;
}

void GameHoldsBy(bool (*holds)(const void *at, std::size_t bytes)) {
    g_game_holds = holds;
}

void FoundBy(void (*read)()) {
    g_found_by = read;
}

void AddFound(const char *name, void *at, std::vector<unsigned char> numbers) {
    auto *const from = static_cast<unsigned char *>(at);
    std::size_t bytes = 0;
    for (const unsigned char number : numbers) {
        bytes += number;
    }
    const std::span<const Registered> values(g_door.values, static_cast<std::size_t>(g_door.count));
    if (bytes == 0 || std::ranges::any_of(values, [&](const Registered &value) { return from < value.at + value.bytes && value.at < from + bytes; })) {
        return; // (the mod registered it itself, and says whose it is)
    }
    if (g_door.count == kMostHere || std::ranges::count_if(values, &Registered::found) == kMostFound || g_door.found_start.size() + bytes > kMostFoundBytes) {
        LogLine("mods: %s: no room for another variable of a mod's (%d, %zu bytes in all): each PC keeps its own\n", name, kMostFound, kMostFoundBytes);
        return;
    }
    g_door.found_start.reserve(kMostFoundBytes); // (it never moves: each value points into it)
    Registered &value = g_door.values[g_door.count++];
    value = Registered{};
    std::snprintf(value.name, sizeof value.name, "%s", name);
    std::snprintf(value.part, sizeof value.part, "mod %s", value.name);
    value.at = from, value.bytes = bytes, value.whose = Whose::kPlayer, value.lasts = Lasts::kSession;
    value.start = g_door.found_start.data() + g_door.found_start.size();
    g_door.found_start.insert(g_door.found_start.end(), from, from + bytes);
    value.numbers = std::move(numbers);
}

void Leave(const Registered &value) {
    for (int i = 0; i < g_door.count; ++i) {
        g_door.values[i].left = g_door.values[i].left || g_door.values[i].at == value.at;
    }
}

int Count() {
    return g_door.shut ? g_door.count : 0;
}

const Registered &At(int which) {
    return g_door.values[which];
}

void AddWorldParts() {
    if (g_door.shut && g_door.digest != 0) {
        state::AddWorldPart("mods", [](state::Fields &fields) { fields.Field("digest", &g_door.digest, sizeof g_door.digest); });
    }
    for (int i = 0; i < Count(); ++i) {
        if (At(i).whose == Whose::kWorld) {
            state::AddWorldPart(At(i).part, kWorldValues[static_cast<std::size_t>(i)]);
        }
    }
}

void AddRegions(std::vector<state::Region> &regions) {
    for (int i = 0; i < Count(); ++i) {
        const Registered &value = At(i);
        if (std::ranges::none_of(regions, [&](const state::Region &region) { return region.start <= value.at && value.at + value.bytes <= region.start + region.size; })) {
            regions.push_back({state::kGlobal, reinterpret_cast<std::uintptr_t>(value.at) - state::ImageBase(), value.at, value.bytes, value.part});
        }
    }
}

void ResetPlace() {
    Reset(true);
}

void ResetSession() {
    Reset(false);
}

SaidActs TakeSaid(PlayerNo player) {
    return std::exchange(g_said.of[player.row()], SaidActs{});
}

void ResetSaid(PlayerNo player) {
    g_said.of[player.row()] = SaidActs{};
}

void Keep(SaidActs &waiting, const SaidActs &more, PlayerNo player) {
    for (int i = 0; i < more.count; ++i) {
        if (waiting.count >= SaidActs::kMost) {
            LogLine("mods: player %d: %d acts with %d not run yet: dropped\n", player.number(), more.count - i, waiting.count);
            return;
        }
        waiting.list[static_cast<std::size_t>(waiting.count++)] = more.list[static_cast<std::size_t>(i)];
    }
}

void RunAll(PlayerNo player, SaidActs &waiting) {
    const SaidActs acts = std::exchange(waiting, SaidActs{});
    for (int i = 0; i < acts.count; ++i) {
        const SaidAct &act = acts.list[static_cast<std::size_t>(i)];
        const ActLine *line = ActOf(act.id);
        if (line == nullptr || line->bytes != static_cast<std::size_t>(act.size)) {
            LogLine("mods: player %d's act %08x of %d bytes is no act here: dropped\n", player.number(), static_cast<unsigned>(act.id), act.size);
            continue;
        }
        try {
            line->run(line->context, player, act.bytes.data(), line->bytes);
        } catch (...) { // (never past here: the pass still has the player's values to take back)
            LogLine("mods: player %d's act %s threw: ended there\n", player.number(), line->name);
        }
    }
}

} // namespace coop::mods
