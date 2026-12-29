// worn.ipp: what a player wears is loaded by the world's step, from the record, on every copy at one tick (part of bodies.cpp, included in
// place). Jep, 2026-12-26; DCO2-NEW-coop-s10-weapon-back, debug\notes\weapon-back.md. DC1's: coop_combat_attack.ipp:334 (each tick, every copy:
// the weapon a player's body holds against the save's), coop_fullmenu.hpp:167 (a menu that shows a member loads nothing into the world).
// The game's menu loads what is put on into its preview and into the world's body in one go. A player's own menu runs on its copy alone, so
// the other copies kept the old weapon: its model (a blow is measured at the model's frames), its class (the hero's script asks it once, as it
// begins: the combo, each blow's time) and its body. So with players here no menu loads the world's body (CoopSeamMenuWorldBody), and the step
// compares what each body was loaded from with the record its player's acts, a rod put away or a leave changed, and loads it.
// It is the whole body, by the game's own SetupMainUnit, for a hat too: built over some steps beside the old one, which stands till then (body_build.ipp),
// or, with no room for it, in one frame of 50 to 60 ms (LoadAs).

namespace {

bool WearsRod(Worn worn) { // (a copy: the game asks it of an item it may change)
    return worn.hero >= 0 && worn.hero < 2 && worn.equip[worn.hero][CHARA_EQUIP_MELEE].IsFishingRod() != 0;
}

// The weapon's place in the player's scene parts, and whether anything is in it. A rod leaves it empty: the fishing shows its own.
bool HandEmpty(PlayerNo player) {
    const unsigned char *const entry = EntryOf(player, 1);
    CCharacter2 *const         weapon = entry != nullptr ? reinterpret_cast<const CSceneCharacter *>(entry)->Resource().Get() : nullptr;
    return weapon == nullptr || weapon->GetFrame() == nullptr;
}

// What keeps the player's body from being loaded now (none: nothing does): never inside a swing, a hit, a fall or with something carried (the hero's script begins anew
// with the load), an event of its own, a shot or a fishing. All of it is the world's, so the answer is every copy's. While it is no, the body
// and the script are the old ones on every copy alike. It has no end by the clock and needs none: what keeps a hero from standing keeps
// its menu shut and its next attack away as well, a fallen one is loaded as it is up again, and the next place loads every body from the record.
std::string_view Holds(PlayerNo player, const Body &body) {
    if (HasEvent(player)) {
        return "an event of its own";
    }
    if (Shoots(player)) {
        return "a shot";
    }
    if (WaitsForRod(player) || Fishes(player)) {
        return "a fishing";
    }
    return g_place.place != Place::kDungeon || body.object->CheckRunEvent() != 0 ? "" : "its hero does not stand"; // (a town's body has no script)
}

// Whether something of it is on its way: a place is empty that was not as the body was loaded. A menu's Equip takes the old thing out some
// steps before the new one lands, and a hero has no body without a weapon or a hat: SetupMainUnit gives up at the empty place, before the action
// script, which is then read from storage already filled anew (job 16104: 0xc0000005 in check_program). It lands whatever the menu does.
bool OnItsWay(const WornFiles &now, const WornFiles &from) {
    for (std::size_t i = 0; i + 1 < now.size(); ++i) {
        if (now[i] <= 0 && from[i] > 0) {
            return true;
        }
    }
    return false;
}

// Each body's bank, as the port is now.
std::array<s32, kMaxPlayers> BanksNow() {
    std::array<s32, kMaxPlayers> banks;
    banks.fill(-1);
    for (PlayerNo player : AllPlayers()) {
        if (const Body &body = BodyRow(player); body.loaded && body.object != nullptr) {
            banks[static_cast<std::size_t>(player.row())] = body.object->sound_info.se_bank;
        }
    }
    return banks;
}

// The sound port filled anew, in the order it was filled in before (`banks`: BanksNow, before the load; not always the lowest player first): it gives no
// single bank back. Every copy fills it at one step: whether a bank has a room lies in the state (PlaceState), as the bodies do. It stops every hero's
// sounds, so it is for a change that names another bank alone.
void BanksAnew(const std::array<s32, kMaxPlayers> &banks) {
    std::vector<PlayerNo> players;
    for (PlayerNo player : AllPlayers()) {
        if (const Body &body = BodyRow(player); InPlace(player) && body.loaded && body.object != nullptr) {
            players.push_back(player);
        }
    }
    FillPort(BankOrder(players, banks));
}

// The file of a hero's sounds with those things on (Max's by his gun, the Ridepod's by its arm), as the game names it. A form's is its monster's,
// which nothing worn changes.
std::string SoundsOf(PlayerNo player, const Worn &worn) {
    if (worn.hero < 0 || worn.hero >= USER_CHARA_MONSTER || !BeginOwnPass(player)) {
        return {};
    }
    CUserDataManager *user = GetUserDataMan();
    const Worn        was = WornNow(*user, user->active_chr_no);
    PutWorn(*user, worn);
    std::string path = dc2::character::SoundAssetPath(user, worn.hero);
    PutWorn(*user, was);
    EndOwnPass();
    return path;
}

// The game's own lines at the close of a menu with a rod on (menumain.cpp MenuExitCore): the hand is emptied.
void EmptyHandInPass(PlayerNo player) {
    if (auto *const weapon = static_cast<CActionChara *>(g_place.scene->GetCharacter(1)); weapon != nullptr) {
        weapon->DeleteImage();
        weapon->Initialize(nullptr);
    }
    SetupUnitMan(g_place.scene, GetUserDataMan(), BodyRow(player).chr, nullptr);
    Say("players: worn: player %d has a rod on: its hand is empty", player.number());
}
void EmptyHand(PlayerNo player) {
    if (BeginOwnPass(player)) {
        EmptyHandInPass(player);
        EndOwnPass();
    }
}

// Each player's worn files, for a desync to name: what its body here was loaded from.
void WornPart(PlayerNo player, state::Fields &fields) {
    const Body &body = BodyRow(player);
    if (!InPlace(player) || !body.loaded) {
        return;
    }
    const WornFiles files = FilesOf(body.from, g_place.place == Place::kTown);
    fields.Field("loaded from", files.data(), sizeof files);
}

// What the player's body is to be loaded from now. rod: it has one on (the rod's own model is the fishing's: no body is loaded with it).
Worn ToWear(const Body &body, const CUserDataManager &user, bool &rod) {
    Worn now = WornNow(user, body.chr);
    now.monster = body.from.monster; // (a form's change is a hero change)
    rod = g_place.place != Place::kTown && WearsRod(now);
    if (rod) {
        now.equip[body.chr][CHARA_EQUIP_MELEE] = body.from.equip[body.chr][CHARA_EQUIP_MELEE];
    }
    return now;
}

bool IsHero(const Body &body) {
    return body.chr == USER_CHARA_MAX || body.chr == USER_CHARA_MONICA;
}

// The change is in: what the game's own menu does after one, the body's sounds, and what a weapon that did not load leaves. banks: it names other sounds.
void WornIn(PlayerNo player, const Worn &before, bool banks, const std::array<s32, kMaxPlayers> &port, bool rod) {
    Body      &body = BodyRow(player);
    const bool hero = IsHero(body), town = g_place.place == Place::kTown;
    if (body.chr == USER_CHARA_MONICA && body.from.equip[body.chr][CHARA_EQUIP_MELEE].item_no != before.equip[body.chr][CHARA_EQUIP_MELEE].item_no && BeginOwnPass(player)) {
        BattleParamater.ClearMagicSwordPow(); // (as her menu does at a change of sword: menusys.cpp CheckEquipListNo)
        EndOwnPass();
    }
    if (!town && banks) { // (a town's bodies have no banks)
        BanksAnew(port);
    } else if (!town) {
        LoadBank(player, body); // (the port as it is, every hero's sounds going on: the new body takes its old bank)
    }
    body.no_hand = !rod && hero && !town && HandEmpty(player); // (a weapon that did not load is asked for no more till the record changes)
}

// (no room's bank: the one the game loaded itself, whose tables lie in the storage a load fills again. Once a place for that player at most)
bool NewBank(PlayerNo player, const Worn &now) {
    Body &body = BodyRow(player);
    return BankRoomOf(body).bank == -1 || SoundsOf(player, body.from) != SoundsOf(player, now);
}

// The step of a body being built for what its player put on. Its record looked at again: another thing put on meanwhile, and it is built anew.
void WornBuilds(const CUserDataManager &user) {
    const PlayerNo player = g_building->player;
    const Body    &body = BodyRow(player);
    const Worn     worn = g_building->worn;
    bool           rod = false;
    steps::Now     now;
    now.wanted = InPlace(player) && body.loaded && body.object != nullptr && body.held_by == Body::Entries::kSwap && !body.for_state && !trade::LoadDue(player) &&
                 body.chr == worn.hero && SameFiles(ToWear(body, user, rod), worn);
    now.stands = now.wanted && Holds(player, body).empty();
    const Worn                         before = body.from;
    const bool                         banks = now.stands && g_building->at.parts > 1 && NewBank(player, worn);
    const std::array<s32, kMaxPlayers> port = BanksNow();
    if (BuildStep(now)) {
        WornIn(player, before, banks, port, rod);
        Say("players: worn: player %d's body loaded from its record at place step %lu: hero %d, in steps", player.number(), PlaceSteps(), body.chr);
    }
}

} // namespace

void WornStart() {
    state::AddPlayerPart("worn", WornPart);
}

bool WeaponInHand(PlayerNo player) {
    return BodyRow(player).loaded && !HandEmpty(player);
}

bool WeaponsAway() {
    return g_place.place == Place::kDungeon && BattleAreaScene != nullptr && (BattleAreaScene->pause_flag & DNG_PAUSE_WEAPON_DRAW) != 0;
}

namespace {
void LookAtHands(PlayerNo player) {
    if (BodyRow(player).object != nullptr && BeginOwnPass(player)) {
        CheckWeaponEnable();
        EndOwnPass();
    }
}
} // namespace

void HandsAsPlaceHas(PlayerNo player) {
    if (WeaponsAway()) {
        LookAtHands(player);
    }
}

void HandsFollowScript(bool was, std::optional<PlayerNo> own) {
    const bool away = WeaponsAway();
    if (away == was || g_place.place != Place::kDungeon || InPass()) {
        return;
    }
    if (away && own && (WeaponShown(*own, 0) || WeaponShown(*own, 1))) {
        return; // (Balance Valley says so and leaves them drawn till a menu closes: everyone's then, as its own player's)
    }
    for (PlayerNo player : AllPlayers()) {
        CActionChara *const body = InPlace(player) && player != own ? BodyRow(player).object : nullptr;
        if (body != nullptr && (away || body->CCharacter2::GetShow() != 0)) { // (one a scene has hidden whole is that scene's to show)
            LookAtHands(player);
        }
    }
}

bool WeaponShown(PlayerNo player, int which) {
    char                name[] = "sword", second[] = "shot"; // (the game's search takes a name it may write)
    CActionChara *const body = BodyRow(player).object;
    CActionChara *const part = body != nullptr ? body->SearchChara(which == 0 ? name : second) : nullptr;
    return part != nullptr && part->CCharacter2::GetShow() != 0;
}

void HandForRod(PlayerNo player) {
    const Body &body = BodyRow(player);
    if (g_place.place == Place::kDungeon && g_place.scene != nullptr && body.loaded && (body.chr == USER_CHARA_MAX || body.chr == USER_CHARA_MONICA) && !HandEmpty(player)) {
        EmptyHandInPass(player);
    }
}

bool MenuBodyByStep() {
    return SessionOpen() && Resident();
}

void WearRecords() {
    const CUserDataManager *const user = GetUserDataMan();
    if (!MenuBodyByStep() || user == nullptr || InPass() || g_place.scene == nullptr || !ResidentHolds() || !WorldInField()) {
        return;
    }
    if (g_building) {
        if (!g_building->change) {
            WornBuilds(*user);
        }
        return;
    }
    const bool town = g_place.place == Place::kTown;
    for (PlayerNo player : AllPlayers()) {
        Body &body = BodyRow(player);
        if (!InPlace(player) || !body.loaded || body.object == nullptr || body.held_by != Body::Entries::kSwap ||
            body.for_state || // (loaded as another copy has it, for the state about to go in: body_as_giver.ipp)
            trade::LoadDue(player)) { // (its trade or hero change loads from the record itself)
            continue;
        }
        bool       rod = false;
        const bool empty = !town && IsHero(body) && WornNow(*user, body.chr).equip[body.chr][CHARA_EQUIP_MELEE].item_no > 0 && HandEmpty(player);
        const Worn now = ToWear(body, *user, rod);
        const bool same = SameFiles(now, body.from);
        body.no_hand = body.no_hand && same;
        const WornFiles files = FilesOf(now, town);
        if (same && (rod ? empty : !empty || body.no_hand)) {
            body.waits_for = {};
            continue;
        }
        const std::string_view holds = OnItsWay(files, FilesOf(body.from, town)) ? "a thing on its way" : Holds(player, body);
        if (holds != body.waits_for && !holds.empty()) {
            Say("players: worn: player %d's body waits at place step %lu for %.*s: hero %d, items %d %d %d %d %d", player.number(), PlaceSteps(),
                static_cast<int>(holds.size()), holds.data(), body.chr, files[0], files[1], files[2], files[3], files[4]);
        }
        body.waits_for = holds;
        if (!holds.empty()) {
            continue;
        }
        if (same && rod) {
            EmptyHand(player);
            continue;
        }
        if (BeginBuilding(player, now)) {
            WornBuilds(*user);
            return;
        }
        const auto began = std::chrono::steady_clock::now();
        const Worn before = body.from;
        Stood      stood;
        const bool banks = NewBank(player, now);
        const std::array<s32, kMaxPlayers> port = BanksNow();
        const bool loaded = LoadAs(player, now, true, Way::kAreaStart, nullptr, stood, HeroChange{});
        WornIn(player, before, banks, port, rod);
        Say("players: worn: player %d's body loaded from its record at place step %lu: hero %d, items %d %d %d %d %d, %s, %.1f ms", player.number(), PlaceSteps(),
            body.chr, files[0], files[1], files[2], files[3], files[4], loaded ? "whole" : "NOT LOADED",
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        return; // (one a step: two whole bodies are two frames' work)
    }
}
