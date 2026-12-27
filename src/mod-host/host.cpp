// host.cpp: co-op seats the players of the mods built in beside it (mods\door\door.hpp): each entry on their list becomes a value or an act
// of the mod door that is there (state mod_door.hpp), and "whose turn" is the player whose pass runs. Only in a build with -Mods
// (build.ps1), so co-op without a mod is the same program as before. Game-free: mod-host-selftest.cpp runs it. Jep, 2026-12-26.
#include "mods/door/door.hpp"

#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/state/mod_door.hpp"

namespace coop {
namespace {

static_assert(door::kMostBytes == mods::kMostBytes && door::kActBytes == mods::kActBytes && door::kNameMost == mods::kNameMost, "the two doors' limits are one");

mods::Whose WhoseOf(door::Whose whose) {
    return whose == door::Whose::kPlayer ? mods::Whose::kPlayer : mods::Whose::kWorld;
}
mods::Lasts LastsOf(door::Lasts lasts) {
    return lasts == door::Lasts::kPlace ? mods::Lasts::kPlace : lasts == door::Lasts::kSession ? mods::Lasts::kSession : mods::Lasts::kSave;
}

void RunEntry(void *context, PlayerNo player, const unsigned char *bytes, std::size_t size) {
    const auto &entry = *static_cast<const door::Entry *>(context);
    entry.run(entry.context, door::Who::FromNumber(player.number()), bytes, size);
}

// (A refusal is said in the log by its name: the entry's value is then the mod's own variable alone, on each PC.)
void Take(const door::Entry &entry) {
    (void)mods::Say(entry.run == nullptr ? mods::AddValue(entry.name, entry.at, entry.bytes, WhoseOf(entry.whose), LastsOf(entry.lasts))
                                         : mods::AddAct(entry.name, entry.bytes, entry.context != nullptr ? RunEntry : nullptr, const_cast<door::Entry *>(&entry)));
}

bool Act(door::Who who, const door::Entry &entry, const void *bytes) {
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(who.number());
    return player && mods::DoBytes(*player, entry.name, bytes, entry.bytes);
}

// The player whose pass runs; with nobody in (single player) the one there is; between passes nobody.
door::Who Turn() {
    if (const std::optional<PlayerNo> player = PassingPlayer()) {
        return door::Who::FromNumber(player->number());
    }
    return roster::LowestIn() ? door::Who{} : door::kAlone;
}

// CONST: the host's three answers.
constexpr door::Host kHost{Take, Act, Turn};
// CONST: true once the entries made before this unit are taken; each made after it is taken as it is made. All before main.
[[maybe_unused]] const bool g_attached = [] {
    door::Attach(kHost);
    return true;
}();

} // namespace
} // namespace coop
