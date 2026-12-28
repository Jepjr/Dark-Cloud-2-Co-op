// before_fight.cpp: the story put back after everyone's defeat at a boss (before_fight.hpp). Jep, 2026-12-27.
#include "coop/players/before_fight.hpp"

#include <cstring>
#include <type_traits>

#include "coop/core/log_line.hpp"
#include "coop/core/story_kept.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/leave.hpp"
#include "coop/state/checksum.hpp"

namespace coop::before {
namespace {

static_assert(StoryKept::kWords == std::extent_v<decltype(CSaveData::bit_flag)>);
static_assert(std::has_unique_object_representations_v<StoryKept>); // (its bytes are its value: carried and summed as they are)

constexpr int kNoLeaving = 1; // the save's control bit (menusys.cpp: the floor menu's way out and the escape item are barred)

// SHARED, lifetime: process (the world's, as the key items': begun anew with a save's load and a new game, Forget; carried by the anchor
// of a place, summed: the part "before the fight"; sum: carried).
StoryKept g_story;

bool Fighting(CSaveData &save) {
    return (save.GetBitCtrl() & kNoLeaving) != 0;
}

StoryKept::Party PartyNow(const CUserDataManager &user) {
    return {user.party_member, user.chara_change, user.chara_change_mask};
}

void StoryPart(state::Fields &fields) {
    fields.Field("before the fight", &g_story, sizeof g_story);
}

} // namespace

void FloorLoads() {
    CSaveData              *save = GetSaveData();
    const CUserDataManager *user = GetUserDataMan();
    if (save == nullptr || user == nullptr) {
        return;
    }
    CSaveDataDungeon   &dungeon = save->save_dungeon;
    const std::uint32_t floor = static_cast<std::uint32_t>(dungeon.stage_id) << 16 | static_cast<std::uint16_t>(dungeon.floor_id[dungeon.stage_id]);
    g_story.Come(floor, FloorListEvent(), save->bit_flag, PartyNow(*user));
}

void Step() {
    if (CSaveData *save = GetSaveData(); save != nullptr && Fighting(*save)) {
        g_story.Fights(save->bit_flag);
    }
}

void Spent(int item_no) {
    if (g_story.known != 0 && !g_story.Spent(item_no)) {
        LogLine("players: before the fight: no room to note item %d as used up\n", item_no);
    }
}

bool Heard(int flag, bool set) {
    if (g_story.Heard(flag, set) || SwitchOn(TestSwitch::kBossMarkKept)) {
        return true;
    }
    LogLine("players: before the fight: story flag %d is this group's own fight's: another group's defeat does not clear it\n", flag);
    return false;
}

void EveryoneFell() {
    CSaveData        *save = GetSaveData();
    CUserDataManager *user = GetUserDataMan();
    if (save == nullptr || user == nullptr || g_story.known == 0 || !Fighting(*save) || SwitchOn(TestSwitch::kBossMarkKept)) {
        return;
    }
    keys::Count(); // (what was used up on this very tick is noted too)
    const int flags = g_story.PutBack(save->bit_flag);
    user->party_member = static_cast<decltype(user->party_member)>(g_story.party.member);
    user->chara_change = static_cast<decltype(user->chara_change)>(g_story.party.change);
    user->chara_change_mask = static_cast<decltype(user->chara_change_mask)>(g_story.party.unmasked);
    int items = 0;
    for (std::int16_t &item_no : g_story.spent) {
        if (item_no != 0) {
            keys::ComesBack(item_no);
            item_no = 0;
            ++items;
        }
    }
    g_story.known = 0; // (the stay is over: the next floor's load begins one, whichever way it is come to)
    LogLine("players: everyone fell in the fight: the story is as before it: %d flags and %d items back\n", flags, items);
}

void Forget() {
    g_story = {};
}

std::vector<unsigned char> Bytes() {
    const auto *at = reinterpret_cast<const unsigned char *>(&g_story);
    return {at, at + sizeof g_story};
}

bool Fits(std::span<const unsigned char> bytes) {
    StoryKept taken;
    if (bytes.size() != sizeof taken) {
        return false;
    }
    std::memcpy(&taken, bytes.data(), sizeof taken);
    for (const std::int16_t item_no : taken.spent) {
        if (item_no != 0 && !keys::Shared(item_no)) {
            return false;
        }
    }
    return taken.known <= 1 && taken.party.member <= 0xFFFF && taken.party.change <= 0xFFFF && taken.party.unmasked <= 0xFF;
}

bool Take(std::span<const unsigned char> bytes) {
    if (!Fits(bytes)) {
        return false;
    }
    std::memcpy(&g_story, bytes.data(), sizeof g_story);
    return true;
}

void Start() {
    state::AddWorldPart("before the fight", StoryPart);
}

} // namespace coop::before
