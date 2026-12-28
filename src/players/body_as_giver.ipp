// body_as_giver.ipp: before a return's state is put, each player's body loaded here as the copy that gives the state has it (part of
// bodies.cpp, included in place: no unit of its own). Jep, 2026-12-16. A body loaded since the two parted (a weapon, a hero, clothes)
// has records in the port's arena register and its tables by address that only a load makes; the state's handles name them by the
// giver's numbers. DC1's load of the changed heroes' files with its state (netplay_stateset.cpp:2158), done before the put, so that a
// state that still does not fit leaves this copy with a whole body and the record it was loaded from. Two loads: the first says how
// far the giver's numbers are ahead, the second counts on from there (own_words.hpp GiverArenas).

namespace {

// A player's body as the copy that gives a state has it: what it was loaded from, the room it lies in (kGameRoom: the game's own body),
// its sound bank's number in the port, and whether its player is in the place there.
constexpr s32 kGameRoom = -1, kNoRoom = -2;
struct GiverBody {
    Worn worn;
    s32  room = kNoRoom;
    s32  bank = -1;
    s32  in = 0;
};

enum class Way { kAreaStart, kHeroChange }; // the game's two loads of a whole body: SetupMainUnit, the quick change's

static_assert(std::is_trivially_copyable_v<CGameDataUsed>, "what is worn goes as bytes");

} // namespace

#include "coop/players/fishing_as_giver.ipp"
#include "coop/players/music_as_giver.ipp"

namespace {

constexpr std::size_t kWornBytes = sizeof(GiverBody) * kMaxPlayers + sizeof(GiverFishing) + sizeof(GiverMusic); // (the bodies, then the one fishing of the place, its music last)

GiverBody GiverOf(const std::vector<unsigned char> &bytes, PlayerNo player) {
    GiverBody body;
    std::memcpy(static_cast<void *>(&body), bytes.data() + static_cast<std::size_t>(player.row()) * sizeof body, sizeof body);
    return body;
}

// Where the player's body lies, its player in the place or not.
std::optional<MenuStorage> StorageOf(PlayerNo player) {
    const Body &body = BodyRow(player);
    if (InPlace(player) || !body.loaded || g_place.scene == nullptr) {
        return BodyStorage(player);
    }
    if (body.game_body || body.room < 0) {
        return GameStorage();
    }
    Room &room = g_place.rooms[body.room];
    return MenuStorage{&room.buffer, room.stacks, room.texb};
}

std::vector<const mgCMemory *> ArenasOf(const MenuStorage &storage) {
    std::vector<const mgCMemory *> out{storage.buffer};
    for (int i = 0; i < kStacks; ++i) {
        out.push_back(&storage.stacks[i]);
    }
    return out;
}

// What of a body here is not as the giver's: each of its arenas' loaded records, and its textures' slots. None: empty.
std::string Unlike(const MenuStorage &storage, const state::GiverArenas &giver) {
    const std::vector<const mgCMemory *> all = ArenasOf(storage);
    std::string                          out = state::TexturesUnlike(storage.texb, giver.textures());
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (const std::string what = giver.Unlike(all[i]); !what.empty()) {
            out += (out.empty() ? "" : "; ") + (i == 0 ? std::string("buffer") : "stack " + std::to_string(i - 1)) + ": " + what;
        }
    }
    return out;
}

// The player's body here: what it was loaded from or left with. Not its record, which may have changed since and waits for the step (worn.ipp):
// so the copy that comes loads what the giver has, and both load the new one at one tick.
GiverBody BodyNow(PlayerNo player) {
    GiverBody         out;
    const Body       &body = BodyRow(player);
    CUserDataManager *user = GetUserDataMan();
    if (!body.loaded || body.object == nullptr || user == nullptr) {
        return out;
    }
    out.in = InPlace(player) ? 1 : 0;
    out.worn = body.from;
    if (out.in != 0) {
        out.worn.monster = MonsterIdOf(player, user);
    }
    out.room = body.game_body ? kGameRoom : body.room;
    out.bank = body.object->sound_info.se_bank;
    return out;
}

// The files a body is loaded from, by number: a hero's five items, the Ridepod's parts with the hat and clothes of the Max who sits in it
// (menusys.cpp CheckEquipListNo loads it anew for those too), a form's monster. Levels and spectrums show in none. A town's model carries no
// melee weapon, and Max's no gun (charasetup.cpp SetupMainUnit, edit_mode).
using WornFiles = std::array<s32, std::max(std::extent_v<decltype(CHARA_DATA::equip)>, std::extent_v<decltype(ROBO_DATA::parts)> + 2) + 1>;
WornFiles FilesOf(const Worn &worn, bool town) {
    WornFiles files{};
    files.back() = worn.hero;
    if (worn.hero == USER_CHARA_ROBO) {
        std::transform(std::begin(worn.parts), std::end(worn.parts), files.begin(), [](const CGameDataUsed &item) { return item.item_no; });
        constexpr std::size_t kSits = std::extent_v<decltype(ROBO_DATA::parts)>;
        files[kSits] = worn.equip[USER_CHARA_MAX][CHARA_EQUIP_HEAD].item_no;
        files[kSits + 1] = worn.equip[USER_CHARA_MAX][CHARA_EQUIP_CLOTHES].item_no;
    } else if (worn.hero == USER_CHARA_MONSTER) {
        files[0] = worn.monster;
    } else if (worn.hero == USER_CHARA_MAX || worn.hero == USER_CHARA_MONICA) {
        const auto &equip = worn.equip[worn.hero];
        std::transform(std::begin(equip), std::end(equip), files.begin(), [](const CGameDataUsed &item) { return item.item_no; });
        if (town) {
            files[CHARA_EQUIP_MELEE] = 0;
            files[CHARA_EQUIP_SUB] = worn.hero == USER_CHARA_MAX ? 0 : files[CHARA_EQUIP_SUB];
        }
    }
    return files;
}

bool SameFiles(const Worn &a, const Worn &b) {
    const bool town = g_place.place == Place::kTown;
    return FilesOf(a, town) == FilesOf(b, town);
}

// What a load counts on from: each arena's counters, and the texture pool's free slots in their order.
struct Stood {
    std::vector<state::ArenaCounts> arenas;
    std::vector<mgCTexture *>       pool;
};

// The player's scene entry i where it is held now (Body::Entries); nullptr: nobody holds any.
unsigned char *EntryOf(PlayerNo player, int i) {
    Body &body = BodyRow(player);
    switch (body.held_by) {
        case Body::Entries::kRow: return body.entries[i];
        case Body::Entries::kSwap:
            return swap::InGlobals(player) ? reinterpret_cast<unsigned char *>(&g_place.scene->chara[i]) : swap::StagedCopy(player, &g_place.scene->chara[i]);
        case Body::Entries::kNone: break;
    }
    return nullptr;
}

// Two players' bodies change places: the six entries (which hold a storage's own objects), and with them the room, what was loaded in it
// and the body's address in the player's fields. Each stands on where it stood; its own hero is loaded there next (LoadBodiesAsGiver:
// as the giver has it, or as it was here where the giver has no body for that player), in the same call, so no frame shows the one as the other.
bool ExchangeRooms(PlayerNo a, PlayerNo b) {
    Body &x = BodyRow(a), &y = BodyRow(b);
    for (int i = 0; i < kParts; ++i) {
        if (EntryOf(a, i) == nullptr || EntryOf(b, i) == nullptr) {
            return false;
        }
    }
    float at[2][4]{}, turned[2][4]{};
    x.object->GetPosition(at[0]);
    x.object->GetRotation(turned[0]);
    y.object->GetPosition(at[1]);
    y.object->GetRotation(turned[1]);
    for (int i = 0; i < kParts; ++i) {
        std::swap_ranges(EntryOf(a, i), EntryOf(a, i) + sizeof(CSceneCharacter), EntryOf(b, i));
    }
    std::swap(reinterpret_cast<CSceneCharacter *>(EntryOf(a, 0))->status, reinterpret_cast<CSceneCharacter *>(EntryOf(b, 0))->status); // (who steps and draws)
    std::swap(x.game_body, y.game_body);
    std::swap(x.room, y.room);
    std::swap(x.object, y.object);
    std::swap(x.chr, y.chr);
    std::swap(x.from, y.from);
    for (const PlayerNo player : {a, b}) {
        Body &body = BodyRow(player);
        if (body.game_body) {
            g_place.game = player.row();
        } else {
            g_place.rooms[body.room].user = player.row();
        }
        for (int i = 0; i < kParts && body.held_by == Body::Entries::kSwap; ++i) {
            body.parts[i] = reinterpret_cast<CSceneCharacter *>(EntryOf(player, i))->Resource().Get();
        }
        const std::size_t me = player == a ? 0 : 1;
        body.object->SetPosition(at[me]);
        body.object->SetRotation(turned[me]);
        if (g_place.place == Place::kDungeon && body.held_by == Body::Entries::kSwap) { // (out of the place too: it is in it while it loads)
            void *const field = swap::InGlobals(player) ? static_cast<void *>(&MainChara__2) : swap::StagedCopy(player, &MainChara__2);
            if (field != nullptr) {
                std::memcpy(field, &body.object, sizeof body.object);
            }
        }
        if (InPlace(player)) {
            PutAlias(player, *reinterpret_cast<CSceneCharacter *>(EntryOf(player, 0)));
        }
    }
    Say("players: players %d and %d change rooms: the game's own body is player %d's", a.number(), b.number(), g_place.game + 1);
    return true;
}

// Every body into the room the giver has it in (RoomOf's answer for the giver's game body): which players' moved.
std::array<bool, kMaxPlayers> RoomsAsGiver(const std::vector<unsigned char> &bytes) {
    std::array<bool, kMaxPlayers> moved{};
    for (PlayerNo player : AllPlayers()) {
        const s32 room = GiverOf(bytes, player).room;
        if (room == kNoRoom || !BodyRow(player).loaded || BodyNow(player).room == room) {
            continue;
        }
        for (PlayerNo there : AllPlayers()) {
            if (there != player && BodyRow(there).loaded && BodyNow(there).room == room && ExchangeRooms(player, there)) {
                moved[static_cast<std::size_t>(player.row())] = moved[static_cast<std::size_t>(there.row())] = true;
                break;
            }
        }
    }
    return moved;
}

// The characters' sound port emptied and filled again with those players' banks, in that order (bank_order.hpp).
void FillPort(const std::vector<PlayerNo> &players) {
    sndInitPort(SND_PORT_CHARA);
    for (BankRoom &room : g_place.banks) {
        room.bank = -1;
    }
    for (const PlayerNo player : players) {
        LoadBank(player, BodyRow(player));
    }
}

// The port as the giver's.
void BanksAsGiver(const std::vector<unsigned char> &bytes) {
    std::vector<PlayerNo>        players;
    std::array<s32, kMaxPlayers> banks{};
    for (PlayerNo player : AllPlayers()) {
        banks[static_cast<std::size_t>(player.row())] = GiverOf(bytes, player).bank;
        if (BodyRow(player).loaded && GiverOf(bytes, player).bank != -1) {
            players.push_back(player);
        }
    }
    FillPort(BankOrder(players, banks));
    for (const PlayerNo player : players) {
        if (const s32 bank = BodyRow(player).object->sound_info.se_bank; bank != GiverOf(bytes, player).bank) {
            Say("players: bank: player %d's is %08x here, %08x on the giver's copy", player.number(), static_cast<unsigned>(bank),
                static_cast<unsigned>(GiverOf(bytes, player).bank));
        }
    }
}

// What a hero wears, put into its record as it is.
void PutWorn(CUserDataManager &user, const Worn &what) {
    for (int person = 0; person < 2; ++person) {
        std::copy(std::begin(what.equip[person]), std::end(what.equip[person]), std::begin(user.chara_data[person].equip));
    }
    std::copy(std::begin(what.parts), std::end(what.parts), std::begin(user.robo_data.parts));
}

// One load of the player's body as it is worn on the giver's copy, counting from `from` (none: as it stands; what it stood at is told), in
// the player's own pass: one out of the place is in it meanwhile (InWhile). keeps: its record stays its own after it.
bool LoadAs(PlayerNo player, const Worn &worn, bool keeps, Way way, const Stood *from, Stood &stood, const HeroChange &game) {
    const std::optional<MenuStorage> storage = StorageOf(player);
    const std::optional<HeroId>      hero = HeroId::FromChrNo(worn.hero);
    if (!storage || storage->buffer == nullptr || !hero || !BeginOwnPass(player)) {
        return false;
    }
    CUserDataManager *user = GetUserDataMan();
    CScene           *scene = g_place.scene;
    const bool        floor = g_place.place == Place::kDungeon;
    const Worn        was = WornNow(*user, user->active_chr_no);
    float at[4]{}, turned[4]{};
    if (CActionChara *body = BodyRow(player).object; body != nullptr) {
        body->GetPosition(at);
        body->GetRotation(turned);
    }
    PutWorn(*user, worn);
    user->monster_id = static_cast<s16>(worn.monster);
    dc2::character::PrepareUnitReload(*scene);
    mgTexManager.DeleteBlock(storage->texb);
    const std::vector<const mgCMemory *> arenas = ArenasOf(*storage);
    struct FarEnd { // (its textures from the pool's far end, as every body's: BodyTexturesIn; the order below is of those)
        FarEnd() { state::BodyTexturesIn(); }
        ~FarEnd() { state::BodyTexturesOut(); }
    } const far_end;
    if (from != nullptr) {
        state::OrderPool(from->pool);
    }
    stood = {{}, state::PoolOrder()};
    for (std::size_t i = 0; i < arenas.size(); ++i) {
        if (from != nullptr) {
            state::CountFrom(arenas[i], from->arenas[i]);
        }
        stood.arenas.push_back(state::CountsOf(arenas[i]));
    }
    // (the battle view with the active body, as the game sets both before a load: a hero's action script asks it for the hero's weapon, and
    // the player's view here may be a monster form's, which has none: the resident's, as it was put in the place to be loaded: InWhile)
    const auto active = [user](int chr) {
        user->SetActiveChrNo(chr);
    };
    bool loaded = false;
    if (way == Way::kHeroChange) {
        active(worn.hero == USER_CHARA_MAX ? USER_CHARA_MONICA : USER_CHARA_MAX); // (it changes to another)
        EndOwnPass();
        loaded = ChangeHero(player, *hero, game);
        if (!BeginOwnPass(player)) {
            return false;
        }
    } else {
        constexpr std::size_t              kReadQuadwords = 260000; // (as LoadJoinersBody's: an open menu may hold the game's)
        const std::unique_ptr<u_long128[]> read(new u_long128[kReadQuadwords]);
        active(worn.hero);
        loaded = SetupMainUnit(std::span<u8>(reinterpret_cast<u8 *>(read.get()), kReadQuadwords * sizeof(u_long128)), storage->buffer, storage->stacks, storage->texb,
                               scene, user, worn.hero, floor ? 0 : 1) != 0;
        scene->SetCharaTexb(0, storage->texb);
        Body &body = BodyRow(player);
        body.chr = worn.hero;
        body.object = static_cast<CActionChara *>(scene->GetCharacter(floor ? 0 : scene->player_chara));
        if (floor && body.object != nullptr) {
            body.object->effect_man = FxScriptMan;
        }
        PutAlias(player, scene->chara[0]);
    }
    BodyRow(player).from = worn;
    if (CActionChara *body = BodyRow(player).object; body != nullptr) {
        body->SetPosition(at);
        body->SetRotation(turned);
        body->ResetDAPosition(); // (its hair and cloth hang there too, not where the load stood it)
    }
    if (keeps) {
        PutWorn(*user, was);
    }
    BattleParamater.SetChrNo(user->active_chr_no); // (as SetActiveChrNo: the HUD reads its items there; a form's has none)
    EndOwnPass();
    return loaded;
}

// The Roster follows a body loaded as another character's (a trade while this copy was apart: the two change places).
void RosterFollows(PlayerNo player) {
    const std::optional<HeroId> body = HeroId::FromChrNo(BodyRow(player).chr);
    if (!body) {
        return;
    }
    const Character whose = roster::WhoseBody(player, *body);
    if (roster::CharacterOf(player) == whose || roster::Apply(roster::SetCharacter{player, whose}) == roster::Refusal::kNone) {
        return;
    }
    for (PlayerNo holder : AllPlayers()) {
        if (holder != player && roster::CharacterOf(holder) == whose) {
            roster::Apply(roster::Trade{player, holder});
            return;
        }
    }
}

// A body the giver has and this copy has not: this copy's place began before that player was in, and the two never stood together here. It
// comes as any joiner's does, out of the place, in the giver's room if nobody has it here; RoomsAsGiver and the loads then find it as one
// that was always here. DC1's: coop_town.cpp:16856 CoopTownSyncApply ("it had no partner in town as it arrived: her model loaded first").
// One a call, each in a frame of its own, as link FrameDrawn brings joiners. True: one came. One that cannot come is due no more.
bool MissingBodyComes(BodiesToLoad &bodies) {
    for (PlayerNo player : AllPlayers()) {
        if (!bodies.due[player.row()] || BodyNow(player).room != kNoRoom) {
            continue;
        }
        const s32 room = GiverOf(bodies.worn, player).room;
        if (LoadJoinersBody(player, room)) {
            Say("players: player %d's body was not here: it came for the giver's world", player.number());
            bodies.brought = true;
            return true;
        }
        Say("players: player %d's body is on the giver's copy and cannot come here", player.number());
        bodies.due[player.row()] = false;
    }
    return false;
}

// A player whose body changed rooms and whom the giver has no body for: one who comes to that group, and is in its world from its In alone. Its own hero
// into the room it has now, as it was: before, it stood there as the other's hero till the state was put, and for good where none was.
void OwnHeroAgain(PlayerNo player, const Worn &was, const HeroChange &game) {
    const bool out = !InPlace(player), row = out && InWhile(player);
    Stood      stood;
    const bool loaded = LoadAs(player, was, true, Way::kAreaStart, nullptr, stood, game);
    if (out) {
        OutAgain(player, row);
    }
    Say("players: player %d's own hero %d loaded in the room it has now%s", player.number(), was.hero, loaded ? "" : ": no load");
}

} // namespace

void LoadBodiesAsGiver(BodiesToLoad &bodies, const HeroChange &game) {
    if (InPass() || g_place.scene == nullptr || !WorldInField()) {
        return; // (a scene of this copy's own: the next call)
    }
    if (bodies.fishing) {
        OwnFishingEnds();
    }
    if (MissingBodyComes(bodies)) {
        return; // (the rest in the next frame)
    }
    const auto                          start = std::chrono::steady_clock::now();
    std::array<Worn, kMaxPlayers>       wore;
    for (PlayerNo player : AllPlayers()) {
        wore[static_cast<std::size_t>(player.row())] = BodyNow(player).worn;
    }
    const std::array<bool, kMaxPlayers> moved = RoomsAsGiver(bodies.worn);
    const bool                          any = std::any_of(moved.begin(), moved.end(), [](bool one) { return one; });
    for (PlayerNo player : AllPlayers()) { // (one's textures may have to go where another's stood)
        if (const std::optional<MenuStorage> storage = StorageOf(player); bodies.due[player.row()] && storage) {
            mgTexManager.DeleteBlock(storage->texb);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (!std::exchange(bodies.due[player.row()], false)) {
            continue;
        }
        const auto  began = std::chrono::steady_clock::now();
        const GiverBody as = GiverOf(bodies.worn, player);
        const Worn     &worn = as.worn;
        const int       was = BodyRow(player).chr;
        // (one that moved was loaded as the place began on the giver's copy, or else by its hero's change since)
        const Way   first = was != worn.hero && !moved[static_cast<std::size_t>(player.row())] ? Way::kHeroChange : Way::kAreaStart;
        const Way   ways[] = {first, first == Way::kAreaStart ? Way::kHeroChange : Way::kAreaStart};
        // (out of the place on one of the two copies: what it wears here is no business of the body kept there)
        const bool  out = !InPlace(player), keeps = out || as.in == 0, row = out && InWhile(player);
        int         loads = 0;
        std::string totals = state::RegisterTotals(), unlike;
        bool        loaded = false;
        for (const Way way : ways) {
            Stood stood, again;
            loaded = LoadAs(player, worn, keeps, way, nullptr, stood, game);
            ++loads;
            totals += ", " + state::RegisterTotals();
            const std::optional<MenuStorage> storage = StorageOf(player);
            unlike = loaded && storage ? Unlike(*storage, *bodies.arenas) : "no load";
            if (loaded && storage && !unlike.empty()) {
                const std::vector<const mgCMemory *> arenas = ArenasOf(*storage);
                bool                                 this_way = true; // (else the giver's body came by the other: a monster's load, then its hero's change)
                for (std::size_t i = 0; i < arenas.size(); ++i) {
                    const std::optional<state::ArenaCounts> from = state::CountsToLoadFrom(stood.arenas[i], bodies.arenas->AheadOf(arenas[i]));
                    this_way = this_way && from;
                    stood.arenas[i] = from.value_or(stood.arenas[i]);
                }
                if (!this_way) {
                    Say("players: player %d's body did not come by %s on the giver's copy: it made fewer allocations in all", player.number(),
                        way == Way::kAreaStart ? "the area's load" : "the hero change");
                    continue;
                }
                stood.pool = state::OrderAsGiver(stood.pool, storage->texb, bodies.arenas->textures());
                loaded = LoadAs(player, worn, keeps, way, &stood, again, game);
                ++loads;
                totals += ", " + state::RegisterTotals();
                state::StandInsFor(storage->texb, bodies.arenas->textures());
                unlike = loaded ? Unlike(*storage, *bodies.arenas) : "no load";
            }
            if (unlike.empty()) {
                break;
            }
            Say("players: player %d's body by %s is not the giver's: %s", player.number(), way == Way::kAreaStart ? "the area's load" : "the hero change", unlike.c_str());
        }
        if (!loaded) { // (a body whole whatever came: this copy plays on with it till a state goes in)
            Stood stood;
            loaded = LoadAs(player, worn, keeps, Way::kAreaStart, nullptr, stood, game);
        }
        if (out) {
            OutAgain(player, row);
        }
        if (as.in != 0) {
            RosterFollows(player);
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        Say("players: player %d's body loaded as the giver's: hero %d (here %d), %d loads in %.0f ms: %s; arenas, allocations and records before and after each: %s", player.number(), worn.hero, was, loads, ms,
            unlike.empty() ? "as the giver's" : loaded ? "not the giver's" : "no load", totals.c_str());
    }
    if (bodies.fishing) { // (after the bodies: it lies in the game's own body's memory, past the body)
        bodies.fishing = !FishingAsGiver(bodies);
    }
    if ((any || bodies.brought) && g_place.place == Place::kDungeon) { // (a town's bodies have no banks)
        BanksAsGiver(bodies.worn);
    }
    LoadEventsAsGiver(std::exchange(bodies.events, {}), *bodies.arenas); // (after the bodies: their textures come first in the pool)
    for (PlayerNo player : AllPlayers()) { // (last: what it takes of the pool and the port is after all that is the giver's)
        const std::size_t row = static_cast<std::size_t>(player.row());
        if (moved[row] && GiverOf(bodies.worn, player).room == kNoRoom) {
            OwnHeroAgain(player, wore[row], game);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (BodyRow(player).loaded && GiverOf(bodies.worn, player).room != kNoRoom) {
            BodyRow(player).mid_place = bodies.mid_place[static_cast<std::size_t>(player.row())];
        }
    }
    Say("players: the bodies here are the giver's after %.0f ms (rooms changed: %s)",
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), any ? "yes" : "no");
}

std::string PlaceUnlike(const BodiesToLoad &bodies) {
    if (!bodies.arenas || g_place.scene == nullptr) {
        return {};
    }
    const std::vector<const mgCMemory *> game = ArenasOf(GameStorage());
    std::vector<const void *>            own(game.begin(), game.end());
    for (Room &room : g_place.rooms) {
        const std::vector<const mgCMemory *> arenas = ArenasOf(MenuStorage{&room.buffer, room.stacks, room.texb});
        own.insert(own.end(), arenas.begin(), arenas.end());
    }
    const GiverFishing fishing = FishingOf(bodies.worn); // (loaded here before the put, at the giver's numbers)
    for (std::size_t i = 0; fishing.player != 0 && i < fishing.begun; ++i) {
        own.push_back(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(fishing.arenas[i].arena)));
    }
    if (!bodies.events.empty() && g_place.place == Place::kDungeon) { // (an own event's things are loaded as the giver's too: LoadEventsAsGiver)
        const std::vector<const mgCMemory *> events = EventLoadArenas(bodies.events);
        own.insert(own.end(), events.begin(), events.end());
    }
    return bodies.arenas->TurnsUnlike(own);
}

std::size_t BodiesWornBytes() {
    return kWornBytes;
}

// Whether each body the giver names wears what the game has. What its load opens a file for must be an item the game has: with none the load
// ends half way (charasetup.cpp SetupMainUnit), so no copy whose body stands wears one. What it does not open (the other hero's, the weapons in a
// town) may be a number a save kept from a mod that is gone, as in a bag (item_rule.hpp ItemInReach).
bool BodiesWornFit(const unsigned char *worn) {
    const std::vector<unsigned char> bytes(worn, worn + kWornBytes);
    for (PlayerNo player : AllPlayers()) {
        const GiverBody body = GiverOf(bytes, player);
        if (body.room == kNoRoom) {
            continue;
        }
        const auto fits = [&](const CGameDataUsed &item, bool opened) {
            const bool ok = opened ? ItemRecordFits(&item) : ItemInReach(&item);
            if (!ok) {
                Say("players: the giver's word of its bodies has an item the game does not have (player %d, hero %d, item %d)", player.number(), body.worn.hero, item.item_no);
            }
            return ok;
        };
        for (int person = 0; person < 2; ++person) {
            for (int slot = 0; slot < static_cast<int>(std::size(body.worn.equip[person])); ++slot) {
                const bool held = slot == CHARA_EQUIP_MELEE || (slot == CHARA_EQUIP_SUB && person == USER_CHARA_MAX); // (Monica's armband is on her in a town too)
                if (!fits(body.worn.equip[person][slot], body.worn.hero == person && (!held || g_place.place == Place::kDungeon))) {
                    return false;
                }
            }
        }
        if (!std::ranges::all_of(body.worn.parts, [&](const CGameDataUsed &part) { return fits(part, body.worn.hero == USER_CHARA_ROBO); })) {
            return false;
        }
        if (body.worn.hero == USER_CHARA_MONSTER && GetMonsterTable(body.worn.monster) == nullptr) {
            Say("players: the giver's word of its bodies has a monster the game does not have (player %d, monster %d)", player.number(), body.worn.monster);
            return false;
        }
    }
    return true;
}

std::vector<unsigned char> BodiesWorn() {
    std::vector<unsigned char> bytes(kWornBytes);
    for (PlayerNo player : AllPlayers()) {
        const GiverBody body = BodyNow(player);
        std::memcpy(bytes.data() + static_cast<std::size_t>(player.row()) * sizeof body, static_cast<const void *>(&body), sizeof body);
    }
    const GiverFishing fishing = FishingNow();
    std::memcpy(bytes.data() + sizeof(GiverBody) * kMaxPlayers, static_cast<const void *>(&fishing), sizeof fishing);
    const GiverMusic music = MusicNow();
    std::memcpy(bytes.data() + bytes.size() - sizeof music, static_cast<const void *>(&music), sizeof music);
    return bytes;
}

std::array<bool, kMaxPlayers> BodiesMidPlace() {
    std::array<bool, kMaxPlayers> out{};
    for (PlayerNo player : AllPlayers()) {
        out[static_cast<std::size_t>(player.row())] = BodyRow(player).loaded && BodyRow(player).mid_place;
    }
    return out;
}

bool BodiesWornWellFormed(const unsigned char *worn) {
    const std::vector<unsigned char> bytes(worn, worn + kWornBytes);
    std::array<bool, kRooms + 1>     held{}; // (each room's, the game's own body's first)
    for (PlayerNo player : AllPlayers()) {
        const GiverBody giver = GiverOf(bytes, player);
        if (giver.room == kNoRoom) {
            continue;
        }
        if (giver.room < kGameRoom || giver.room >= kRooms || std::exchange(held[static_cast<std::size_t>(giver.room + 1)], true)) {
            Say("players: the giver's word of its bodies is malformed (player %d, room %d)", player.number(), giver.room);
            return false;
        }
    }
    const GiverFishing fishing = FishingOf(bytes);
    if (!WellFormed(fishing)) {
        Say("players: the giver's word of its fishing is malformed (player %d, rod %d)", fishing.player, fishing.rod);
        return false;
    }
    return true;
}

BodiesToLoad BodiesAsGiver(const unsigned char *worn, const std::array<bool, kMaxPlayers> &mid_place, std::vector<EventLoad> events,
                           std::shared_ptr<const state::GiverArenas> arenas) {
    BodiesToLoad bodies;
    if (!arenas) {
        return bodies;
    }
    const std::vector<unsigned char> bytes(worn, worn + kWornBytes); // (BodiesWornWellFormed, asked before)
    const GiverFishing               fishing = FishingOf(bytes);
    bodies.worn = bytes;
    bodies.arenas = std::move(arenas);
    bodies.fishing = g_place.place == Place::kTown && (fishing.player != 0 || TownFishes());
    bodies.events = std::move(events);
    bodies.mid_place = mid_place;
    for (PlayerNo player : AllPlayers()) {
        const GiverBody                  wanted = GiverOf(bodies.worn, player), here = BodyNow(player);
        const std::optional<MenuStorage> storage = StorageOf(player);
        if (wanted.room != kNoRoom && here.room == kNoRoom && HeroId::FromChrNo(wanted.worn.hero)) {
            bodies.due[player.row()] = true; // (none here at all: MissingBodyComes)
            continue;
        }
        if (wanted.room == kNoRoom || !HeroId::FromChrNo(wanted.worn.hero) || !storage || storage->buffer == nullptr) {
            continue; // (a body on one copy alone: the state's check says so)
        }
        bodies.due[player.row()] = wanted.room != here.room || (wanted.in != 0 && here.in != 0 && !SameFiles(wanted.worn, here.worn)) ||
                                   !Unlike(*storage, *bodies.arenas).empty();
    }
    return bodies;
}
