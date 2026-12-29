// trade_bodies.ipp: two players who trade heroes change bodies, and none is built (part of bodies.cpp, included in place). Jep, 2026-12-28.
// What a hero wears is the hero's (CUserDataManager's chara_data) and goes with it, the bag alone is each player's: so what the game's own hero change
// would build for the one is the body the other has, on every copy. Built, two whole heroes were one frame of 67 to 118 ms (DCO2-NEW-coop-body-in-steps).
// Each body goes with its storage and its sound bank; each player stands on where it stood. Besides the load the change flashes and sounds.

namespace {

// Whether the player's body is a hero's own as its record has it now, and stands (one with a record of what it wears: chara_data): what a build would make. If not, the game's change builds both.
bool StandsAs(PlayerNo player, Character hero, const CUserDataManager &user) {
    const Body &body = BodyRow(player);
    const int   chr = hero.OwnBody().chr_no();
    return chr < Character::kHeroes && InPlace(player) && roster::In(player) && body.loaded && body.object != nullptr && !body.for_state && !body.no_hand && body.chr == chr &&
           SameFiles(body.from, WornNow(user, chr)) && Holds(player, body).empty();
}

// A field of the player's own, by its name in the swap set, in its pass.
template <class Value> void PutField(PlayerNo player, const char *name, const Value &value) {
    if (unsigned char *const live = swap::LiveNamed(player, name); live != nullptr) {
        std::memcpy(live, &value, sizeof value);
    }
}

// In the player's pass: its values say the hero it has now, as the game's change leaves them.
void PlaysBody(PlayerNo player) {
    if (!BeginOwnPass(player)) {
        return;
    }
    CUserDataManager   &user = *GetUserDataMan();
    CActionChara *const object = BodyRow(player).object;
    user.SetActiveChrNo(BodyRow(player).chr); // (the battle view with it)
    object->UpdatePosition();
    object->ResetDAPosition();
    if (g_place.place == Place::kDungeon) {
        object->InitScript(); // (the hero's script asks for its weapon as it begins)
        ResetEyeView(object);
    } else {
        PutField(player, "ActiveCharaNo", BodyRow(player).chr);
        EditControlStatusInit(g_place.scene);
    }
    // The flash and the stars, asked for as the game's change does at its end (menuchr.cpp KeyMainCharaBG); its own step runs them for each player.
    const bool pending = true;
    PutField(player, "change_fx_pending", pending);
    PutField(player, "change_fx_loop", PortLoopNo);
    EndOwnPass();
}

// The two players, each the hero named before the trade. False: nothing was done.
bool BodiesTrade(PlayerNo a, Character a_was, PlayerNo b, Character b_was) {
    const auto              start = std::chrono::steady_clock::now();
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr || !StandsAs(a, a_was, *user) || !StandsAs(b, b_was, *user) || !ExchangeRooms(a, b)) {
        return false;
    }
    PlaysBody(a);
    PlaysBody(b);
    MenuSePlay(SYSTEM_SE_TRANSFORM); // (the change's sound, once for the two; whose names come up the view says: view trade.cpp RunChange)
    Say("players: trade: players %d and %d change bodies: heroes %d and %d, none built, %.1f ms", a.number(), b.number(), BodyRow(a).chr, BodyRow(b).chr, MsSince(start));
    return true;
}

// A player's own change, to its other hero or the Ridepod, or its quick loadout's (the hero it is, with another thing in hand): the body is built over some
// steps beside the old one, which stands and plays on, and the change is when the new one stands (body_build.ipp). What else the game's change does at its
// end (menuchr.cpp KeyMainCharaBG) is asked for as in a trade: the flash, and the sound, but for a loadout.
enum class Changes { kInOneFrame, kUnderWay, kOver, kStands };
Changes ChangeInSteps(PlayerNo player, HeroId to) {
    CUserDataManager *const user = GetUserDataMan();
    const Body             &body = BodyRow(player);
    const int               chr = to.chr_no();
    const auto              hero = [](int one) { return one == USER_CHARA_MAX || one == USER_CHARA_MONICA || one == USER_CHARA_ROBO; };
    if (g_building && (!g_building->change || g_building->player != player)) {
        return Changes::kUnderWay; // (another body's first)
    }
    const bool here = user != nullptr && InPlace(player) && body.loaded && body.object != nullptr && body.held_by == Body::Entries::kSwap && !body.for_state;
    const bool stands = here && Holds(player, body).empty();
    if (!here || !hero(body.chr) || !hero(chr)) {
        DropBuilding("its player plays no hero now");
        return Changes::kInOneFrame;
    }
    Worn wants = WornNow(*user, chr);
    wants.monster = MonsterIdOf(player, user);
    if (!g_building && (!stands || !BeginBuilding(player, wants, true))) {
        return Changes::kInOneFrame;
    }
    const int                          was = body.chr;
    const std::array<s32, kMaxPlayers> port = BanksNow();
    const bool                         banks = stands && g_building->at.parts > 1 && (was != chr || NewBank(player, wants)); // (asked of the old body)
    const bool                         wanted = g_building->worn.hero == chr && SameFiles(g_building->worn, wants);
    if (!BuildStep({.runs = WorldInField(), .wanted = wanted, .stands = stands})) {
        if (!g_building && wanted && stands) {
            return Changes::kInOneFrame; // (it did not load: the game's own change says what it says)
        }
        // (dropped as its hero lay down for long: the change is over, as one asked for lying down. A loadout's thing is on by then, and is loaded once it stands: worn.ipp)
        return !g_building && !stands ? Changes::kOver : Changes::kUnderWay;
    }
    PlaysBody(player);
    if (BeginOwnPass(player)) {
        PortQuickLoadoutReloadDone();
        EndOwnPass();
    }
    if (g_place.place == Place::kDungeon && banks) {
        BanksAnew(port);
    } else if (g_place.place == Place::kDungeon) {
        LoadBank(player, BodyRow(player));
    }
    if (was != chr) {
        MenuSePlay(SYSTEM_SE_TRANSFORM);
    }
    Say("players: trade: player %d changed to hero %d (was %d), built in steps", player.number(), chr, was);
    return Changes::kStands;
}

} // namespace
