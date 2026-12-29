// body_as_giver.ipp: before a return's state is put, each player's body loaded here as the copy that gives the state has it (part of
// bodies.cpp, included in place: no unit of its own). Jep, 2026-12-16. A body loaded since the two parted (a weapon, a hero, clothes)
// has records in the port's arena register and its tables by address that only a load makes; the state's handles name them by the
// giver's numbers. DC1's load of the changed heroes' files with its state (netplay_stateset.cpp:2158), done before the put, so that a
// state that still does not fit leaves this copy with a whole body and the record it was loaded from. Two loads: the first says how
// far the giver's numbers are ahead, the second counts on from there (own_words.hpp GiverArenas). One load a frame (bodies-a-frame, 2026-12-28).

namespace {

// A player's body as the copy that gives a state has it: what it was loaded from, the room it lies in (kGameRoom: the game's own body),
// its sound bank's number in the port, and whether its player is in the place there.
struct GiverBody {
    Worn worn;
    s32  room = kNoRoom;
    s32  bank = -1, bank_room = -1; // ... and which room its tables lie in
    s32  in = 0;
};

enum class Way { kAreaStart, kHeroChange }; // the game's two loads of a whole body: SetupMainUnit, the quick change's

static_assert(std::is_trivially_copyable_v<CGameDataUsed>, "what is worn goes as bytes");

} // namespace

#include "coop/players/fishing_as_giver.ipp"
#include "coop/players/music_as_giver.ipp"

namespace {

constexpr std::size_t kWornBytes = sizeof(GiverBody) * kMaxPlayers + sizeof(GiverFishings) + sizeof(s32) + sizeof(GiverMusic); // (the bodies, then each one's fishing, whose the game's own body was, its music last)
constexpr std::size_t kGameAt = kWornBytes - sizeof(GiverMusic) - sizeof(s32);

GiverBody GiverOf(const std::vector<unsigned char> &bytes, PlayerNo player) {
    GiverBody body;
    std::memcpy(static_cast<void *>(&body), bytes.data() + static_cast<std::size_t>(player.row()) * sizeof body, sizeof body);
    return body;
}

// Which room each body lies in on the giver's copy.
rooms::Rooms RoomsOf(const std::vector<unsigned char> &bytes) {
    rooms::Rooms giver;
    s32          game = -1;
    std::memcpy(&game, bytes.data() + kGameAt, sizeof game);
    giver.game = game;
    for (PlayerNo player : AllPlayers()) {
        giver.Of(player) = GiverOf(bytes, player).room;
    }
    return giver;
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
    out.bank_room = body.bank_room;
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
    std::shared_ptr<const state::GiverArenas> giver{}; // whose numbers and slots those are, as a load counts on from them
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

// A body stands in the room its six entries are of now, where it stood in the other one: its address in its player's fields, and the alias.
struct StoodAt {
    float at[4]{}, turned[4]{};
    explicit StoodAt(CActionChara &object) {
        object.GetPosition(at);
        object.GetRotation(turned);
    }
};
void StandsInRoom(PlayerNo player, StoodAt stood) { // (a copy: the game takes them as its own)
    Body &body = BodyRow(player);
    if (!body.game_body) {
        g_place.rooms[body.room].user = player.row();
    }
    for (int i = 0; i < kParts && body.held_by == Body::Entries::kSwap; ++i) {
        body.parts[i] = reinterpret_cast<CSceneCharacter *>(EntryOf(player, i))->Resource().Get();
    }
    body.object->SetPosition(stood.at);
    body.object->SetRotation(stood.turned);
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

// Two players' bodies change places: the six entries (which hold a storage's own objects), and with them the room, what was loaded in it
// and the body's address in the player's fields. Each stands on where it stood; its own hero is loaded there next (LoadBodiesAsGiver:
// as the giver has it, or as it was here where the giver has no body for that player), in the same call, so no frame shows the one as the other.
// In a trade of heroes nothing is loaded after it: each body is what the other player is now (trade_bodies.ipp).
bool ExchangeRooms(PlayerNo a, PlayerNo b) {
    Body &x = BodyRow(a), &y = BodyRow(b);
    for (int i = 0; i < kParts; ++i) {
        if (EntryOf(a, i) == nullptr || EntryOf(b, i) == nullptr) {
            return false;
        }
    }
    const StoodAt xs(*x.object), ys(*y.object);
    for (int i = 0; i < kParts; ++i) {
        std::swap_ranges(EntryOf(a, i), EntryOf(a, i) + sizeof(CSceneCharacter), EntryOf(b, i));
    }
    std::swap(reinterpret_cast<CSceneCharacter *>(EntryOf(a, 0))->status, reinterpret_cast<CSceneCharacter *>(EntryOf(b, 0))->status); // (who steps and draws)
    std::swap(x.game_body, y.game_body);
    std::swap(x.room, y.room);
    std::swap(x.bank_room, y.bank_room);
    std::swap(x.object, y.object);
    std::swap(x.chr, y.chr);
    std::swap(x.from, y.from);
    std::swap(x.no_hand, y.no_hand);
    StandsInRoom(a, xs);
    StandsInRoom(b, ys);
    Say("players: players %d and %d change rooms", a.number(), b.number());
    return true;
}

// A player's body into a room nobody has: six new entries of that room's own objects, as LoadBody makes them, for its own. What it was loaded with stays
// behind: a room is emptied by the world's step (GoneBodiesOut), the game's own storage by the next load there. Its hero is loaded there next, in the same call.
bool MoveInto(PlayerNo player, int room) {
    Body &body = BodyRow(player);
    for (int i = 0; i < kParts; ++i) {
        if (EntryOf(player, i) == nullptr) {
            return false;
        }
    }
    if (!RoomFree(room) || body.object == nullptr) {
        return false;
    }
    CScene              *scene = g_place.scene;
    const bool           game = room == kGameRoom;
    const int            texb = game ? GameStorage().texb : g_place.rooms[room].texb, left = body.game_body ? GameStorage().texb : g_place.rooms[body.room].texb;
    mgCMemory           &arena = game ? *g_place.game_arena : *g_place.arena;
    CActionChara *const *parts = game ? g_place.game_parts.data() : g_place.rooms[room].parts;
    const StoodAt        stood(*body.object);
    alignas(16) unsigned char aside[kParts][sizeof(CSceneCharacter)], fresh[kParts][sizeof(CSceneCharacter)];
    for (int i = 0; i < kParts; ++i) {
        std::memcpy(aside[i], static_cast<void *>(&scene->chara[i]), sizeof(CSceneCharacter));
        ::new (static_cast<void *>(&scene->chara[i])) CSceneCharacter();
        if (parts[i] != nullptr) {
            scene->AssignChara(i, dc2::scene::CharacterResource::FromArena(arena, *parts[i]));
        }
        scene->SetType(SCENE_DATA_CHARA, i, SCENE_CHARA_TYPE_PLAYER);
    }
    scene->SetCharaTexb(0, texb);
    for (int i = 0; i < kParts; ++i) {
        std::memcpy(fresh[i], static_cast<void *>(&scene->chara[i]), sizeof(CSceneCharacter));
        std::memcpy(static_cast<void *>(&scene->chara[i]), aside[i], sizeof(CSceneCharacter));
    }
    reinterpret_cast<CSceneCharacter *>(fresh[0])->status = reinterpret_cast<CSceneCharacter *>(EntryOf(player, 0))->status; // (who steps and draws)
    for (int i = 0; i < kParts; ++i) {
        std::swap_ranges(EntryOf(player, i), EntryOf(player, i) + sizeof(CSceneCharacter), fresh[i]);
        std::destroy_at(reinterpret_cast<CSceneCharacter *>(fresh[i]));
    }
    mgTexManager.DeleteBlock(left);
    if (!body.game_body) {
        g_place.rooms[body.room].user = -1;
    }
    if (!game) {
        g_place.rooms[room].used = true;
    }
    body.game_body = game;
    body.room = room;
    body.object = static_cast<CActionChara *>(reinterpret_cast<CSceneCharacter *>(EntryOf(player, 0))->Resource().Get());
    StandsInRoom(player, stood);
    Say("players: player %d's body goes into room %d, where nobody's is", player.number(), room);
    return true;
}

// Every body into the room it has in the giver's group (body_rooms.hpp), and whose the game's own body is with them: which players' moved.
std::array<bool, kMaxPlayers> RoomsAsGiver(const BodiesToLoad &bodies) {
    std::array<bool, kMaxPlayers> moved{};
    const rooms::Rooms            here = RoomsHere(), to = rooms::AsGiver(here, RoomsOf(bodies.worn), bodies.comers);
    for (const rooms::Move &move : rooms::MovesTo(here, to)) {
        if (!(move.with ? ExchangeRooms(move.player, *move.with) : MoveInto(move.player, move.room))) {
            Say("players: player %d's body can not go into room %d: the state's check says so", move.player.number(), move.room);
            break; // (the moves after it count on this one)
        }
        moved[static_cast<std::size_t>(move.player.row())] = true;
        if (move.with) {
            moved[static_cast<std::size_t>(move.with->row())] = true;
        }
    }
    g_place.game = to.game;
    Say("players: the game's own body is player %d's, as the giver has it", g_place.game + 1);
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
    for (PlayerNo player : AllPlayers()) {
        BodyRow(player).bank_room = GiverOf(bytes, player).bank_room; // (one the giver has not: a free one, as it is asked for)
    }
    FillPort(BankOrder(players, banks));
    for (const PlayerNo player : players) {
        if (const s32 bank = BodyRow(player).object->sound_info.se_bank; bank != GiverOf(bytes, player).bank) {
            Say("players: bank: player %d's is %08x here, %08x on the giver's copy", player.number(), static_cast<unsigned>(bank),
                static_cast<unsigned>(GiverOf(bytes, player).bank));
        }
    }
}

// Whether a body's bank lies in another room than the giver's: a body built beside its old one keeps its bank where it was (body_build.ipp).
bool BankRoomsUnlike(const std::vector<unsigned char> &bytes) {
    for (PlayerNo player : AllPlayers()) {
        if (const GiverBody as = GiverOf(bytes, player); g_place.place == Place::kDungeon && as.room != kNoRoom && as.bank_room != BodyRow(player).bank_room) {
            return true;
        }
    }
    return false;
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
    const auto                       began = std::chrono::steady_clock::now();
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
        state::OrderPool(from->pool, from->giver->textures());
    }
    stood = {{}, state::PoolOrder(), {}};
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
    HandsAsPlaceHas(player);
    Say("players: a load for player %d by %s: %.1f ms", player.number(), way == Way::kAreaStart ? "the area's load" : "the hero change",
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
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

// How far one player's body has come. The first load by a way says how far the giver's numbers are ahead, the second counts from there; a third where
// a texture's slot was another due body's until that one was loaded too. Each is looked at in the next call: the look takes some 6 ms of its own.
struct Try {
    int                  was = -1; // the hero here before
    int                  way = 0;  // of the two, the likelier first
    int                  loads = 0;
    bool                 look = false;      // loaded, and not looked at yet
    bool                 loaded = false;    // ... and it came whole
    bool                 held_slot = false; // the third load asked for
    double               ms = 0;
    Stood                stood; // what the last load stood at
    std::optional<Stood> from;  // the next load counts from here (after it, till it is looked at: it did)
};
// ... and all of them, from the first call to the last (BodiesToLoad::tries).
struct Tries {
    std::array<Try, kMaxPlayers>  of;
    std::array<bool, kMaxPlayers> moved{};
    int                           frames = 0;
    double                        ms = 0;
    Try                          &Of(PlayerNo player) {
        return of[static_cast<std::size_t>(player.row())];
    }
};

// A body the giver has and this copy has not: this copy's place began before that player was in, and the two never stood together here. It
// comes as any joiner's does, out of the place, in the giver's room, the game's own too: whoever lay there here has gone to its own (RoomsAsGiver,
// before this). The loads then find it as one that was always here. DC1's: coop_town.cpp:16856 CoopTownSyncApply ("it had no partner in town as it arrived: her model loaded first").
// One a call, each in a frame of its own, as link FrameDrawn brings joiners. True: one came. One that cannot come is due no more.
bool MissingBodyComes(BodiesToLoad &bodies, Tries &tries) {
    for (PlayerNo player : AllPlayers()) {
        if (!bodies.due[player.row()] || BodyNow(player).room != kNoRoom) {
            continue;
        }
        const s32 room = GiverOf(bodies.worn, player).room;
        if (LoadJoinersBody(player, room)) {
            Say("players: player %d's body was not here: it came for the giver's world", player.number());
            bodies.brought = true;
            tries.Of(player).was = BodyRow(player).chr;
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

double MsFrom(std::chrono::steady_clock::time_point began) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
}

// (one that moved was loaded as the place began on the giver's copy, or else by its hero's change since)
Way WayOf(Tries &tries, PlayerNo player, const Worn &worn) {
    const Try &t = tries.Of(player);
    const bool change_first = t.was != worn.hero && !tries.moved[static_cast<std::size_t>(player.row())];
    return change_first == (t.way == 0) ? Way::kHeroChange : Way::kAreaStart;
}

// One load of a due player's body.
void LoadOnce(const BodiesToLoad &bodies, Tries &tries, PlayerNo player, Way way, const HeroChange &game) {
    const auto      began = std::chrono::steady_clock::now();
    const GiverBody as = GiverOf(bodies.worn, player);
    Try            &t = tries.Of(player);
    // (out of the place on one of the two copies: what it wears here is no business of the body kept there)
    const bool out = !InPlace(player), keeps = out || as.in == 0, row = out && InWhile(player);
    BodyRow(player).for_state = true;
    t.loaded = LoadAs(player, as.worn, keeps, way, t.from ? &*t.from : nullptr, t.stood, game);
    if (out) {
        OutAgain(player, row);
    }
    if (const std::optional<MenuStorage> storage = StorageOf(player); t.from && storage) {
        state::StandInsFor(storage->texb, bodies.arenas->textures());
    }
    ++t.loads;
    t.look = true;
    t.ms += MsFrom(began);
}

// The look at a body loaded in an earlier call: it is the giver's, or how it is loaded next, or it stays as it is and the state's check says so.
void LookAt(BodiesToLoad &bodies, Tries &tries, PlayerNo player, const HeroChange &game) {
    const auto        began = std::chrono::steady_clock::now();
    const GiverBody   as = GiverOf(bodies.worn, player);
    Try              &t = tries.Of(player);
    const Way         way = WayOf(tries, player, as.worn);
    const char *const by = way == Way::kAreaStart ? "the area's load" : "the hero change";
    const std::optional<MenuStorage> storage = StorageOf(player);
    const bool                       whole = t.loaded && storage;
    const std::string                unlike = whole ? Unlike(*storage, *bodies.arenas) : "no load";
    bool                             more_due = false, again = false; // another body is due too; the next load goes by this way
    for (PlayerNo each : AllPlayers()) {
        more_due = more_due || (each != player && bodies.due[each.row()]);
    }
    t.look = false;
    if (whole && !unlike.empty() && !t.from) {
        const std::vector<const mgCMemory *> arenas = ArenasOf(*storage);
        again = true; // (else the giver's body came by the other: a monster's load, then its hero's change)
        for (std::size_t i = 0; i < arenas.size(); ++i) {
            const std::optional<state::ArenaCounts> from = state::CountsToLoadFrom(t.stood.arenas[i], bodies.arenas->AheadOf(arenas[i]));
            again = again && from;
            t.stood.arenas[i] = from.value_or(t.stood.arenas[i]);
        }
        if (!again) {
            Say("players: player %d's body did not come by %s on the giver's copy: it made fewer allocations in all", player.number(), by);
        }
    } else if (whole && !unlike.empty() && !t.held_slot && more_due && !state::TexturesUnlike(storage->texb, bodies.arenas->textures()).empty()) {
        t.held_slot = again = true;
    }
    if (again) {
        t.stood.pool = state::OrderAsGiver(t.stood.pool, storage->texb, bodies.arenas->textures());
        t.stood.giver = bodies.arenas;
        t.from = t.stood;
    } else if (!unlike.empty()) {
        Say("players: player %d's body by %s is not the giver's: %s", player.number(), by, unlike.c_str());
        t.from.reset();
        t.held_slot = false;
        again = ++t.way < 2;
        if (!again && !t.loaded) { // (a body whole whatever came: this copy plays on with it till a state goes in)
            LoadOnce(bodies, tries, player, Way::kAreaStart, game);
        }
    }
    t.ms += MsFrom(began);
    if (again) {
        return;
    }
    t.look = false;
    bodies.due[player.row()] = false;
    if (as.in != 0) {
        RosterFollows(player);
    }
    Say("players: player %d's body loaded as the giver's: hero %d (here %d), %d loads in %.0f ms: %s; the last look %.1f ms", player.number(), as.worn.hero, t.was, t.loads, t.ms,
        unlike.empty() ? "as the giver's" : t.loaded ? "not the giver's" : "no load", MsFrom(began));
}

// Those that change rooms, in one frame: each stands as the other's hero, or as nothing, till its own is loaded. True: any.
bool MovedLoad(BodiesToLoad &bodies, Tries &tries, const HeroChange &game) {
    std::array<Worn, kMaxPlayers> wore;
    for (PlayerNo player : AllPlayers()) {
        wore[static_cast<std::size_t>(player.row())] = BodyNow(player).worn;
    }
    for (PlayerNo player : AllPlayers()) {
        tries.Of(player).was = BodyRow(player).chr;
    }
    tries.moved = RoomsAsGiver(bodies);
    bodies.rooms = false;
    const auto moved = [&](PlayerNo player) { return tries.moved[static_cast<std::size_t>(player.row())]; };
    for (PlayerNo player : AllPlayers()) { // (one's textures may have to go where another's stood)
        if (const std::optional<MenuStorage> storage = StorageOf(player); moved(player) && storage) {
            mgTexManager.DeleteBlock(storage->texb);
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (moved(player) && bodies.due[player.row()]) {
            LoadOnce(bodies, tries, player, WayOf(tries, player, GiverOf(bodies.worn, player).worn), game);
        }
    }
    for (PlayerNo player : AllPlayers()) { // (last: what it takes of the pool is after what is the giver's)
        if (moved(player) && !bodies.due[player.row()]) {
            OwnHeroAgain(player, wore[static_cast<std::size_t>(player.row())], game);
        }
    }
    return std::any_of(tries.moved.begin(), tries.moved.end(), [](bool one) { return one; });
}

// The bodies due, as the rule of whose turn it is asks for them (body_turns.hpp).
turns::Turns TurnsNow(const BodiesToLoad &bodies, const Tries &tries) {
    turns::Turns out{};
    for (PlayerNo player : AllPlayers()) {
        const std::size_t row = static_cast<std::size_t>(player.row());
        out[row] = {bodies.due[player.row()], tries.of[row].look, tries.of[row].loads};
    }
    return out;
}

} // namespace

void ReadBodiesAhead(BodiesToLoad &bodies) {
    CUserDataManager *const user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    const Worn was = WornNow(*user, user->active_chr_no);
    for (PlayerNo player : AllPlayers()) {
        const Worn                  worn = GiverOf(bodies.worn, player).worn;
        const std::optional<HeroId> hero = HeroId::FromChrNo(worn.hero);
        if (!bodies.due[player.row()] || !hero) {
            continue;
        }
        PutWorn(*user, worn); // (the game names the files by its record)
        user->monster_id = static_cast<s16>(worn.monster);
        const std::vector<std::string> models = ModelsOfBody(*hero, g_place.place == Place::kTown);
        bodies.models.insert(bodies.models.end(), models.begin(), models.end());
    }
    PutWorn(*user, was);
    user->monster_id = static_cast<s16>(was.monster);
    if (!bodies.models.empty()) {
        ReadModelsAhead(bodies.models, "the giver's bodies'");
    }
}

bool BodiesRead(const BodiesToLoad &bodies) {
    return ModelsRead(bodies.models);
}

void BodiesForStateOver() {
    for (PlayerNo player : AllPlayers()) {
        BodyRow(player).for_state = false;
    }
}

bool LoadBodiesAsGiver(BodiesToLoad &bodies, const HeroChange &game) {
    if (InPass() || g_place.scene == nullptr || !WorldInField()) {
        return false; // (a scene of this copy's own: the next call)
    }
    BuildOver("the giver's bodies load"); // (one begun since the state came: these take the rooms, and this copy's old group is behind it)
    if (bodies.fishing && !bodies.held) { // (till the first of the giver's is here)
        OwnFishingEnds();
    }
    const auto start = std::chrono::steady_clock::now();
    const bool first = !bodies.tries;
    if (first) {
        bodies.tries = std::make_shared<Tries>();
    }
    const std::shared_ptr<void> held = bodies.tries;
    Tries                      &tries = *static_cast<Tries *>(held.get());
    ++tries.frames;
    const auto said = [&] {
        const double ms = MsFrom(start);
        tries.ms += ms;
        return ms;
    };
    if ((first && MovedLoad(bodies, tries, game)) || MissingBodyComes(bodies, tries)) {
        said();
        return true; // (the rest in the next frames)
    }
    if (const std::optional<PlayerNo> next = turns::NextToLook(TurnsNow(bodies, tries))) { // (one look a call, then one load)
        LookAt(bodies, tries, *next, game);
    }
    if (const std::optional<PlayerNo> next = turns::NextToLoad(TurnsNow(bodies, tries))) {
        LoadOnce(bodies, tries, *next, WayOf(tries, *next, GiverOf(bodies.worn, *next).worn), game);
    }
    if (std::any_of(std::begin(bodies.due), std::end(bodies.due), [](bool one) { return one; })) {
        said();
        return true;
    }
    if (bodies.fishing) { // (after the bodies: it lies in the game's own body's memory, past the body)
        bodies.fishing = !FishingAsGiver(bodies);
        said();
        return !bodies.fishing;
    }
    const bool any = std::any_of(tries.moved.begin(), tries.moved.end(), [](bool one) { return one; });
    if ((any || BankRoomsUnlike(bodies.worn) || bodies.brought) && g_place.place == Place::kDungeon) { // (a town's bodies have no banks)
        BanksAsGiver(bodies.worn);
    }
    LoadEventsAsGiver(std::exchange(bodies.events, {}), *bodies.arenas); // (after the bodies: their textures come first in the pool)
    for (PlayerNo player : AllPlayers()) {
        if (BodyRow(player).loaded && GiverOf(bodies.worn, player).room != kNoRoom) {
            BodyRow(player).mid_place = bodies.mid_place[static_cast<std::size_t>(player.row())];
        }
    }
    bodies.tries.reset();
    const double ms = said();
    Say("players: the bodies here are the giver's after %.0f ms in %d frames, %.0f of them in this one (rooms changed: %s)", tries.ms, tries.frames, ms, any ? "yes" : "no");
    return true;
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
    for (const GiverFishing &fishing : FishingsOf(bodies.worn)) { // (loaded here before the put, at the giver's numbers)
        for (std::size_t i = 0; fishing.player != 0 && i < fishing.begun; ++i) {
            own.push_back(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(fishing.arenas[i].arena)));
        }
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
    const GiverFishings fishings = FishingsNow();
    std::memcpy(bytes.data() + sizeof(GiverBody) * kMaxPlayers, static_cast<const void *>(&fishings), sizeof fishings);
    const s32 game = g_place.game;
    std::memcpy(bytes.data() + kGameAt, &game, sizeof game);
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
    std::array<bool, kRooms + 1>     held{}, banks{}; // (each room's, the game's own body's first; each bank room's)
    for (PlayerNo player : AllPlayers()) {
        const GiverBody giver = GiverOf(bytes, player);
        if (giver.room == kNoRoom) {
            continue;
        }
        if (giver.room < kGameRoom || giver.room >= kRooms || std::exchange(held[static_cast<std::size_t>(giver.room + 1)], true)) {
            Say("players: the giver's word of its bodies is malformed (player %d, room %d)", player.number(), giver.room);
            return false;
        }
        if (giver.bank_room < -1 || giver.bank_room > kRooms || (giver.bank_room >= 0 && std::exchange(banks[static_cast<std::size_t>(giver.bank_room)], true))) {
            Say("players: the giver's word of its bodies is malformed (player %d, bank room %d)", player.number(), giver.bank_room);
            return false;
        }
    }
    if (const int game = RoomsOf(bytes).game; game < -1 || game >= kMaxPlayers) {
        Say("players: the giver's word of its bodies is malformed (the game's own is row %d's)", game);
        return false;
    }
    if (!WellFormed(FishingsOf(bytes))) {
        Say("players: the giver's word of its fishings is malformed");
        return false;
    }
    return true;
}

BodiesToLoad BodiesAsGiver(const unsigned char *worn, const std::array<bool, kMaxPlayers> &mid_place, std::vector<EventLoad> events,
                           std::shared_ptr<const state::GiverArenas> arenas, std::vector<PlayerNo> comers) {
    BodiesToLoad bodies;
    if (!arenas) {
        return bodies;
    }
    const std::vector<unsigned char> bytes(worn, worn + kWornBytes); // (BodiesWornWellFormed, asked before)
    bodies.worn = bytes;
    bodies.arenas = std::move(arenas);
    bodies.fishing = g_place.place != Place::kNone && (FishingsOf(bytes).front().player != 0 || PlaceFishes());
    bodies.events = EventLoadsDue(std::move(events), *bodies.arenas);
    bodies.mid_place = mid_place;
    bodies.comers = std::move(comers);
    const rooms::Rooms rooms_here = RoomsHere(), to = rooms::AsGiver(rooms_here, RoomsOf(bytes), bodies.comers);
    bodies.rooms = to.game != rooms_here.game || !rooms::MovesTo(rooms_here, to).empty() || BankRoomsUnlike(bytes);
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
