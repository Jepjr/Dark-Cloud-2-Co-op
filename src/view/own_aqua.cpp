// own_aqua.cpp: a player's own aquarium menu, its changes of the fish told as its acts and the others' shown while it is open (seam
// coop_seam.hpp CoopSeamFishPut to CoopSeamFishNamed, CoopSeamAquaStep; s9-aquarium-acts). Jep, 2026-12-19. Nothing here draws.
// Each change is told before the menu's own lines make it (players fish_acts.cpp runs it in every copy's step), and the lines run on here,
// on the menu's view (acts_view.cpp), so the menu goes on at once.
// Health is no act each time: a shown fish rests, fights and tires at every frame. What the menu added to each is kept here, shown over
// the world's value in each of its parts, and told as one sum, about once a second, before any other act and as the menu closes. It is kept
// out of the acts' view (put back before that is taken), which would else hold for as long as fish swim.
// The other players' acts change the save's tanks under the open menu, which holds a model for each fish it loaded: before each of its
// frames a fish that went is let go as the game lets a dead one go, one that came is loaded, one that changed its looks is loaded anew.
#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <optional>
#include <vector>

#include "coop/core/switches.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr int kTanks = AQUARIUM_TANK_BREED + 1;
constexpr int kHpFrames = 30; // (the menu's frames between two sums of health: about a second)

struct Looks { // what a fish's model was made of
    int  item_no = 0;
    int  color = 0;
    int  size = 0;
    bool electric = false;
    bool SameModel(const Looks &loaded) const { return item_no == loaded.item_no && color == loaded.color && electric == loaded.electric; }
};
struct Shown {
    std::uint64_t id = 0;
    Looks         looks;
};
struct HpSum {
    struct Sent {
        int           change = 0;
        std::uint32_t until = 0; // its acts run once this one has (PlayerUserData::acts_run)
    };
    std::uint64_t     id = 0;
    int               unsent = 0;
    std::vector<Sent> sent;
};
struct HpPut { // a place's health as the world (and the acts' view) had it, before this menu's own was put over it
    std::uint64_t  id = 0;
    CGameDataUsed *place = nullptr;
    int            hp = 0;
};
struct AquaRow {
    bool                                stepped = false; // the tank's frame ran in this part
    int                                 tank = -1;       // the tank the models are of
    std::array<Shown, AQUA_FISH_SLOT_NUM> shown{};
    std::vector<HpSum>                  hp;
    std::vector<HpPut>                  put; // (a part's: empty outside one)
    int                                 frames = 0;
};
// LOCAL, lifetime: session. Each player's own aquarium menu on this copy. Never summed, never read by the step.
struct OwnAqua {
    AquaRow rows[kMaxPlayers];
};
OwnAqua g_own_aqua;

// The player whose aquarium menu runs now, its changes the world's acts. The twin aquarium-acts-unnamed: none.
std::optional<PlayerNo> FishOwner() {
    return SwitchOn(TestSwitch::kAquariumActsUnnamed) || TheFishTable().find == nullptr ? std::nullopt : ActOwner();
}
AquaRow &RowOf(PlayerNo player) {
    return g_own_aqua.rows[player.row()];
}
Looks LooksOf(const CGameDataUsed &fish) {
    return Looks{fish.item_no, fish.data.fish.color, fish.data.fish.size, (fish.data.fish.flags & BREEDFISH_FLAG_ELECTRIC) != 0};
}

template <typename Each>
void EachFish(Each each) {
    CUserDataManager *user = GetUserDataMan();
    for (int tank = 0; user != nullptr && tank < kTanks; ++tank) {
        for (int place = 0; place < aquarium_fish_maxtbl[tank]; ++place) {
            if (CGameDataUsed &fish = user->aquarium.GetAquariumFishTop(tank)[place]; fish.item_no > 0) {
                each(fish);
            }
        }
    }
}

int Outstanding(const HpSum &sum, std::uint32_t run) {
    int change = sum.unsent;
    for (const HpSum::Sent &one : sum.sent) {
        change += static_cast<std::int32_t>(one.until - run) > 0 ? one.change : 0;
    }
    return change;
}

void SendHp(PlayerNo player) {
    AquaRow &row = RowOf(player);
    row.frames = 0;
    const std::uint32_t run = SessionRow(player).user.acts_run;
    for (HpSum &sum : row.hp) {
        std::erase_if(sum.sent, [&](const HpSum::Sent &one) { return static_cast<std::int32_t>(one.until - run) <= 0; });
        if (sum.unsent == 0) {
            continue;
        }
        FishNote note;
        note.id = sum.id;
        note.value = sum.unsent;
        if (AskAct(player, FishAct(ActKind::kFishHp, note))) {
            sum.sent.push_back({sum.unsent, OwnRow(player).acts_until});
            sum.unsent = 0;
        }
    }
    std::erase_if(row.hp, [](const HpSum &sum) { return sum.unsent == 0 && sum.sent.empty(); });
}

// An act on a fish the table knows, after what its health changed by (so the fish that leaves or is fed is the one the menu had).
void AskFish(PlayerNo player, const char *what, ActKind kind, const CGameDataUsed *fish, FishNote note = {}, int quantity = 0) {
    note.id = TheFishTable().id_of(fish);
    if (note.id == 0) {
        SayUnnamedAct(player, what); // (one whose own act is still on its way)
        return;
    }
    SendHp(player);
    AskAct(player, FishAct(kind, note, quantity));
}

void Think(CAquarium &aqua, int slot, int tank, int living) { // (a loaded fish's first thought, as SettingAqua gives it)
    NEXT_THINK_PARAM param{};
    int              think = GetRandI(3) != 0 ? AQUA_FISH_THINK_SWIM : AQUA_FISH_THINK_REST;
    if (tank == AQUARIUM_TANK_SECOND) {
        think = AQUA_FISH_THINK_BATTLE;
        param.target_no = static_cast<s16>(aqua.GetBattleTarget(slot));
        param.target = param.target_no >= 0 ? aqua.fish[param.target_no] : nullptr;
    }
    if (tank == AQUARIUM_TANK_BREED) {
        think = AQUA_FISH_THINK_LOVE_SEARCH;
        aqua.fish[slot]->action.Initialize();
    }
    aqua.fish[slot]->NextThink(living == 1 ? AQUA_FISH_THINK_REST : think, &param);
}

void LetGo(CAquarium &aqua, CAquaFishEff &effect, int slot) { // (the model alone: its place in the save is the world's)
    effect.Initialize();
    aqua.fish[slot]->data = nullptr;
    aqua.fish[slot]->Initialize();
    aqua.fish[slot] = nullptr;
}

// A pair one of which went before their child was made: no child, and the white screen back.
void PairParted(CAquarium &aqua, CScene *scene) {
    if (aqua.love_phase != AQUA_EVENT_BREED_EFFECT_WAIT && aqua.love_phase != AQUA_EVENT_BREED_FADE_OUT && aqua.love_phase != AQUA_EVENT_BREED_COMBINE) {
        return;
    }
    if (aqua.love_phase == AQUA_EVENT_BREED_COMBINE && scene != nullptr) {
        scene->fade.FadeIn(50, 255.0f, 255.0f, 255.0f);
    }
    if (aqua.love_chara != nullptr) {
        aqua.love_chara->SetFadeFlag(1);
        aqua.love_chara->Show(0);
    }
    aqua.love_phase = AQUA_EVENT_NONE;
}

// The fish under the cursor went: the next one is, as after a death; with none left the menu looks at its tank again.
void CursorOn(CAquarium &aqua) {
    AquaDeadCheck = true;
    if (aqua.sel_fish >= 0 && aqua.fish[aqua.sel_fish] == nullptr) {
        aqua.SelectFish(1);
    }
    const bool picks = aqua.mode == AQUARIUM_MODE_FISH_INFO || aqua.mode == AQUARIUM_MODE_TAKE_OUT || aqua.mode == AQUARIUM_MODE_TAKE_OUT_INFO ||
                       aqua.mode == AQUARIUM_MODE_RENAME_GUIDE || aqua.mode == AQUARIUM_MODE_RENAME_SELECT || aqua.mode == AQUARIUM_MODE_RENAME_BLOCKED ||
                       aqua.mode == AQUARIUM_MODE_MOVE_SELECT || aqua.mode == AQUARIUM_MODE_MOVE_TANK_SELECT || aqua.mode == AQUARIUM_MODE_MOVE_INFO;
    if (aqua.sel_fish < 0 && picks) {
        aqua.mode = AQUARIUM_MODE_VIEW;
        aqua.mes.menu_draw = aqua.mes.guide_draw = aqua.mes.cursor_draw = aqua.mes.question_draw = aqua.mes.info_draw = false;
        aqua.mes.help_draw = true;
        aqua.mes.SetCtrlHelpId(AQUA_MES_HELP_VIEW);
        aqua.fish_info_draw = false;
    }
}

} // namespace

void BeginOwnAqua(PlayerNo player) {
    AquaRow &row = RowOf(player);
    row.stepped = false;
    row.put.clear();
    if (row.hp.empty() || TheFishTable().find == nullptr) {
        return;
    }
    const std::uint32_t run = SessionRow(player).user.acts_run;
    EachFish([&](CGameDataUsed &fish) {
        const std::uint64_t id = TheFishTable().id_of(&fish);
        const auto          sum = std::find_if(row.hp.begin(), row.hp.end(), [&](const HpSum &one) { return one.id == id; });
        if (id != 0 && sum != row.hp.end()) {
            row.put.push_back({id, &fish, fish.data.fish.hp});
            fish.data.fish.hp = static_cast<decltype(fish.data.fish.hp)>(std::clamp(fish.data.fish.hp + Outstanding(*sum, run), 0, 100));
        }
    });
}

void EndOwnAqua(PlayerNo player) {
    AquaRow &row = RowOf(player);
    if (row.stepped) {
        CUserDataManager *user = GetUserDataMan();
        row.tank = user->aquarium.active_tank;
        for (int slot = 0; slot < AQUA_FISH_SLOT_NUM; ++slot) {
            const CAquaFish *const fish = Aquarium.fish[slot];
            row.shown[static_cast<std::size_t>(slot)] =
                fish != nullptr && fish->data != nullptr ? Shown{TheFishTable().id_of(fish->data), LooksOf(*fish->data)} : Shown{};
        }
        if (++row.frames >= kHpFrames) {
            SendHp(player);
        }
    }
    for (const HpPut &put : row.put) { // (the same fish there still: one that left took its health along)
        if (TheFishTable().id_of(put.place) == put.id) {
            put.place->data.fish.hp = static_cast<decltype(put.place->data.fish.hp)>(put.hp);
        }
    }
    row.put.clear();
}

void CloseOwnAqua(PlayerNo player) {
    if (!RowOf(player).hp.empty()) {
        SendHp(player);
    }
    RowOf(player) = AquaRow{};
}

void ResetOwnAqua(PlayerNo player) {
    RowOf(player) = AquaRow{};
}

} // namespace coop

using namespace coop;

void CoopSeamFishPut(CGameDataUsed *item) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        const std::optional<ActPlace> place = MenuPlaceOf(item);
        if (!place) {
            SayUnnamedAct(*owner, "fish put in");
            return;
        }
        PlayerAct act = FishAct(ActKind::kFishPut, {});
        act.a = *place;
        AskAct(*owner, act);
    }
}

void CoopSeamFishTaken(CGameDataUsed *fish) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        AskFish(*owner, "fish taken out", ActKind::kFishTaken, fish);
    }
}

void CoopSeamFishMoved(CGameDataUsed *fish, int tank) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        AskFish(*owner, "fish moved", ActKind::kFishMoved, fish, {}, tank);
    }
}

void CoopSeamFishFed(CGameDataUsed *fish, int food) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        FishNote note;
        note.dice = MenuDice(); // (inside the menu's scope: the menu's own generator, as the lines after this draw from it)
        note.value = food;
        AskFish(*owner, "fish fed", ActKind::kFishFed, fish, note);
    }
}

void CoopSeamFishTrained(CGameDataUsed *fish) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        AskFish(*owner, "fish trained", ActKind::kFishTrained, fish);
    }
}

void CoopSeamFishHp(CGameDataUsed *fish, int change) {
    const std::optional<PlayerNo> owner = change != 0 ? FishOwner() : std::nullopt;
    const std::uint64_t           id = owner ? TheFishTable().id_of(fish) : 0;
    if (id == 0) {
        return; // (a step's, the plain game's, or one whose own act is on its way: the world's health stands)
    }
    AquaRow &row = RowOf(*owner);
    auto     sum = std::find_if(row.hp.begin(), row.hp.end(), [&](const HpSum &one) { return one.id == id; });
    if (sum == row.hp.end()) {
        row.hp.push_back(HpSum{id, 0, {}});
        sum = std::prev(row.hp.end());
    }
    if (std::none_of(row.put.begin(), row.put.end(), [&](const HpPut &one) { return one.id == id; })) { // (its first change: not yet written)
        row.put.push_back({id, fish, fish->data.fish.hp});
    }
    sum->unsent += change;
}

void CoopSeamFishDead(CGameDataUsed *fish) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        AskFish(*owner, "fish's death", ActKind::kFishDead, fish);
    }
}

void CoopSeamFishBred(CGameDataUsed *first, CGameDataUsed *second) {
    if (const std::optional<PlayerNo> owner = FishOwner()) {
        FishNote note;
        note.second = TheFishTable().id_of(second);
        note.dice = MenuDice();
        AskFish(*owner, "child", ActKind::kFishBred, first, note);
        std::erase_if(RowOf(*owner).put, [&](const HpPut &one) { return one.place == first || one.place == second; }); // (the child's health is its own)
    }
}

void CoopSeamFishNamed(CGameDataUsed *item, const char *name) {
    const std::optional<PlayerNo> owner = FishOwner();
    CUserDataManager             *user = GetUserDataMan();
    if (!owner || user == nullptr || name == nullptr) {
        return;
    }
    const AquaRow &row = RowOf(*owner);
    if (row.tank < 0 || row.tank >= kTanks) {
        return; // (no aquarium open: an item's name)
    }
    const CGameDataUsed *const top = user->aquarium.GetAquariumFishTop(row.tank);
    for (int slot = 0; slot < aquarium_fish_maxtbl[row.tank]; ++slot) {
        if (item == &top[slot]) { // (the fish the menu showed there as its name was asked, wherever it lies now)
            const std::uint64_t id = row.shown[static_cast<std::size_t>(slot)].id;
            if (id == 0) {
                SayUnnamedAct(*owner, "fish's name");
                return;
            }
            SendHp(*owner);
            AskAct(*owner, FishNameAct(id, name));
        }
    }
}

void CoopSeamAquaStep(CAquarium *aquarium, CAquaFishEff **effects, CScene *scene) {
    const std::optional<PlayerNo> owner = FishOwner();
    CUserDataManager             *user = GetUserDataMan();
    if (!owner || user == nullptr) {
        return;
    }
    AquaRow  &row = RowOf(*owner);
    const int tank = user->aquarium.active_tank;
    row.stepped = true;
    if (tank < 0 || tank >= kTanks || row.tank != tank) { // (just loaded: as the world is)
        return;
    }
    CAquarium           &aqua = *aquarium;
    CGameDataUsed *const top = user->aquarium.GetAquariumFishTop(tank);
    int                  living = 0;
    for (int slot = 0; slot < aquarium_fish_maxtbl[tank]; ++slot) {
        living += top[slot].item_no > 0 ? 1 : 0;
    }
    bool went = false;
    for (int slot = 0; slot < aquarium_fish_maxtbl[tank]; ++slot) {
        CAquaFish   *fish = aqua.fish[slot];
        const bool   here = top[slot].item_no > 0;
        const Looks  now = LooksOf(top[slot]);
        const Looks &was = row.shown[static_cast<std::size_t>(slot)].looks;
        if (fish != nullptr && here && now.SameModel(was)) {
            if (now.size != was.size) {
                fish->SetAdjustScale();
            }
            continue;
        }
        if (fish == nullptr && !here) {
            continue;
        }
        float pos[4] = {}, rot[4] = {};
        if (fish != nullptr) {
            if (tank == AQUARIUM_TANK_BREED) {
                PairParted(aqua, scene);
            }
            fish->GetPosition(pos);
            fish->GetRotation(rot);
            LetGo(aqua, *effects[slot], slot);
            went = true;
        }
        if (here) {
            mgTexManager.DeleteBlock(aqua.fish_tex_block[slot]);
            if (aqua.LoadFish(slot, &top[slot]) != 0) {
                if (fish != nullptr) { // (the same place's fish, changed: it swims on from there)
                    aqua.fish[slot]->SetPosition(pos);
                    aqua.fish[slot]->SetRotation(rot);
                }
                Think(aqua, slot, tank, living);
            }
        }
    }
    if (went) {
        CursorOn(aqua);
    }
}
