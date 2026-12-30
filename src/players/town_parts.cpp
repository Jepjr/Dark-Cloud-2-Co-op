// town_parts.cpp: see town_parts.hpp. Jep, 2026-12-26.
#include "coop/players/town_parts.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/map_numbers.hpp"
#include "coop/state/state_heap.hpp"

namespace coop {
namespace {

constexpr int kGameSlot = 1;                                                         // (the game's slot for a part: EditInit's sub_map)
constexpr int kFolk = SCENE_SUB_VILLAGER_SLOT_NUM, kGameFolk = SCENE_SUB_VILLAGER_SLOT_TOP;
constexpr int kStacksFrom = 2, kStacks = 12;                                         // (the part's stack is 3, its folk's 4, each made of the one before it)
constexpr int kFurther = kTownRooms - 1;
constexpr int kRoomQuadwords = 262144;                                               // (4 MB: 13's map takes 137,000 quadwords, 14's folk 57,000; measured on the USA disc)

// Where a room's things go. The game's own is EditInit's sub_map (editloop.cpp) and LoadSubVillager's 0x5E. Texture blocks 32 to 63 are nobody's in a
// town, and characters 48 to 63 no scene's in the streets of Palm Brinks (their own blocks are 118 to 133: SetVillagerTexb(78, 56)).
struct RoomPlace {
    int texture, effects, characters, folk_blocks;
};
constexpr RoomPlace kRoomPlaces[kTownRooms] = {{24, 65, kGameFolk, 0x5E}, {32, 48, 48, 118}, {40, 49, 56, 126}};
static_assert(kRoomPlaces[kTownRooms - 1].characters + kFolk <= SCENE_TALK_SLOT_END);

// SHARED, lifetime: floor. By the player's row: its own part (0: as the town was loaded). Written by the step alone, the same on every copy.
// Summed: the player part "town part"; sum: carried.
int g_own_parts[kMaxPlayers] = {};
// SHARED, lifetime: floor. The memory of slots 2 and 3: the whole, the map's stack and the folk's on it, and when its folk were loaded (the scene's
// sub_villager_time). sum: none: carried (the arenas' own numbers are compared as a state goes in: state arena_leases.cpp).
struct FurtherRoom {
    mgCMemory whole, map, folk;
    int       folk_time = -1;
};
FurtherRoom g_town_rooms[kFurther];
// SHARED, lifetime: floor. The slot whose part is being read beside the play (0: none), and the parts a load of the town is to bring.
// Summed: the world part "town parts"; sum: carried.
struct RoomRead {
    int       slot = 0;
    TownRooms asked;
    int       asked_own = 0; // (the part the load itself asked: the one its player starts in, where it is held)
    TownRooms used;          // (held as an event, a scene or a fishing here began: its people and maps, which stay to its end)
    bool      in_use = false;
};
RoomRead g_room_read;
// SHARED, lifetime: tick (around one call of the game's; its calls nest). The room that is where the game has slot 1, and what the scene had there.
struct RoomIn {
    int        slot = 0, depth = 0;
    mgCMemory *stacks[kStacks]{};
    int        stack_no = 0;
};
RoomIn g_room_in;

bool InTheTown() {
    return CurrentPlace() == Place::kTown && GetMainMapNo() == kTownOfParts && InInterior() == 0;
}

int PartOfSlot(CScene &scene, int slot) {
    const CSceneMap *const map = scene.GetSceneMap(slot);
    if (map == nullptr || map->status == 0 || map->map == nullptr) {
        return 0;
    }
    char name[sizeof map->name];
    std::memcpy(name, map->name, sizeof name);
    const int part = SearchMapNo(name);
    return IsTownPart(part) ? part : 0;
}

void SetGameRoom(int slot) {
    const RoomPlace &place = kRoomPlaces[slot - 1];
    MapJumpMapInfo   info;
    info.map_no = kGameSlot;
    info.tex_block = place.texture;
    info.stack_no = 3;
    info.efp_tex_block = place.effects;
    info.sky_tex_block = 169;
    info.load_buf = reinterpret_cast<u8 *>(read_buffer);
    SetSubMapInfo(&info);
}

// The room's map, characters and their villagers change places with the game's slot 1.
void ExchangeThings(CScene &scene, int slot) {
    const int folk = kRoomPlaces[slot - 1].characters;
    std::swap(scene.map[kGameSlot], scene.map[slot]);
    for (int i = 0; i < kFolk; ++i) {
        std::swap(scene.chara[kGameFolk + i], scene.chara[folk + i]);
    }
    for (CVillagerData &villager : scene.villager_mngr.data) {
        const int id = villager.chara_id;
        if (id >= kGameFolk && id < kGameFolk + kFolk) {
            villager.chara_id = id - kGameFolk + folk;
        } else if (id >= folk && id < folk + kFolk) {
            villager.chara_id = id - folk + kGameFolk;
        }
    }
    std::swap(scene.sub_villager_time, g_town_rooms[slot - 2].folk_time);
}

void PutRoomIn(CScene &scene, int slot) {
    if (g_room_in.depth++ > 0 || slot <= kGameSlot) {
        return;
    }
    FurtherRoom &room = g_town_rooms[slot - 2];
    g_room_in.slot = slot;
    g_room_in.stack_no = scene.stack_no;
    for (int i = kStacksFrom; i < kStacks; ++i) {
        g_room_in.stacks[i] = scene.stack[i];
        scene.stack[i] = i == 2 ? &room.whole : i == 3 ? &room.map : i == 4 ? &room.folk : nullptr;
    }
    ExchangeThings(scene, slot);
    SetGameRoom(slot);
    state::StateHeapMapSlot(slot);
}

void PutRoomOut(CScene &scene) {
    if (g_room_in.depth == 0 || --g_room_in.depth > 0 || g_room_in.slot == 0) {
        return;
    }
    ExchangeThings(scene, g_room_in.slot);
    std::copy(g_room_in.stacks + kStacksFrom, g_room_in.stacks + kStacks, scene.stack + kStacksFrom);
    scene.stack_no = g_room_in.stack_no;
    SetGameRoom(kGameSlot);
    state::StateHeapMapSlot(kGameSlot);
    g_room_in = RoomIn{};
}

class InRoom {
public:
    InRoom(CScene &scene, int slot) : scene_(scene) {
        PutRoomIn(scene, slot);
    }
    ~InRoom() {
        PutRoomOut(scene_);
    }
    InRoom(const InRoom &) = delete;
    InRoom &operator=(const InRoom &) = delete;

private:
    CScene &scene_;
};

// The map and folk of a slot go, as LoadSubMap lets the part before go (mapjump.cpp).
void LetGo(CScene &scene, int slot) {
    LogLine("players: part %d of the town goes (slot %d)\n", PartOfSlot(scene, slot), slot);
    mgWaitFrame();
    const InRoom in(scene, slot);
    scene.DeleteMap(kGameSlot, 1);
    scene.DeleteSubVillager();
}

// The game's one number of the part it read last (the save's, the scene's and mapjump.cpp's): the part of who leads the place, as its scripts, its
// place's title and a save made here ask it for the player.
void NumbersOfLeader(CScene &scene) {
    const std::optional<ResidentNo> resident = Resident();
    if (!resident) {
        return;
    }
    const int         own = OwnPart(resident->player());
    state::MapNumbers numbers = state::ReadMapNumbers();
    const int         sub = IsTownPart(own) ? own : -1;
    if (numbers.sub == sub || (sub < 0 && !IsTownPart(numbers.sub))) {
        return;
    }
    numbers.sub = sub;
    state::WriteMapNumbers(numbers);
    scene.SetNowSubMapNo(sub);
    GetSaveData()->sub_map_no = static_cast<s16>(sub);
}

// It is out, and its word of where it is has not come yet: cut off a moment ago, on its way through a door, or in a load on its way back.
bool Untold(const PlayerAway &away) {
    return away.part == 0 && away.house == 0 && away.floor == 0 && (away.map == 0 || away.map == PlaceWord(PlayerPlace{Place::kTown, kTownOfParts}));
}

// The parts of who stands in this town: the group's own, by number, then those of who stands here in another group, by their words: the two are to
// meet, and a state goes in only over the same parts. Who is in a house comes out at its door, so the part that door stands in counts too (inside:
// theirs alone), after those of who stands outdoors: it has the room nobody there needs. So does the part last known of who is out and whose word is
// not come yet: let go meanwhile, it was missing in the state made for it as it came back.
std::array<int, kMaxPlayers> Wanted(bool inside) {
    std::array<int, kMaxPlayers> wanted{};
    for (PlayerNo player : AllPlayers()) {
        const PlayerAway &away = SessionRow(player).away;
        if (inside) {
            const bool in_house = away.house != 0 && away.floor == 0; // (last known 0: no house of this town)
            const bool untold = Untold(away);
            // (one who is in: the part its copy said, while it stands in another here: its state may not have gone in there yet, InBeside)
            wanted[player.row()] = InPlace(player) || (away.away && (in_house || untold)) ? static_cast<int>(away.last_part) : 0;
        } else if (InPlace(player)) {
            wanted[player.row()] = OwnPart(player);
        } else if (away.away && away.part != 0 && away.house == 0 && away.floor == 0) { // (a part is said of this town alone, on the way out of a house before the map is)
            wanted[player.row()] = static_cast<int>(away.last_part);
        }
    }
    return wanted;
}

// The parts here as an event, a scene or a fishing of this group began are its own to the end: its script may name anybody and any map of them.
// One read later is nobody's but its walker's, so with two players a room is always free. DC1's answer: nothing of its towns goes before a load.
void NotePartsUsed(const TownRooms &rooms) {
    bool used = !FieldAlone();
    for (PlayerNo player : AllPlayers()) {
        used = used || (InPlace(player) && Fishes(player));
    }
    if (used && !g_room_read.in_use) {
        g_room_read.used = rooms;
    }
    g_room_read.in_use = used;
    g_room_read.used = used ? g_room_read.used : TownRooms{};
}

void OwnPartField(PlayerNo player, state::Fields &fields) {
    const int own = InPlace(player) ? g_own_parts[player.row()] : 0; // (who is out has its row's last_part, summed with that)
    fields.Field("own", &own, sizeof own);
}

void RoomsField(state::Fields &fields) {
    const std::uint32_t rooms = CurrentPlace() == Place::kTown ? RoomsNow().Code() : 0;
    fields.Field("held", &rooms, sizeof rooms);
    fields.Field("read", &g_room_read.slot, sizeof g_room_read.slot);
    const std::uint32_t used = g_room_read.in_use ? 1 + g_room_read.used.Code() : 0;
    fields.Field("used", &used, sizeof used);
}

} // namespace

int OwnPart(PlayerNo player) {
    if (GetMainMapNo() != kTownOfParts) {
        return kTownOfParts;
    }
    const int own = g_own_parts[player.row()];
    return own != 0 ? own : InInterior() == 0 && IsTownPart(GetSubMapNo()) ? GetSubMapNo() : kTownOfParts;
}

TownRooms RoomsNow() {
    TownRooms     rooms;
    CScene *const scene = PlaceScene();
    if (scene != nullptr && InTheTown()) {
        for (int slot = 1; slot <= kTownRooms; ++slot) {
            rooms.part[slot - 1] = PartOfSlot(*scene, slot);
        }
    }
    return rooms;
}

int RoomFolkTime(int slot) {
    return InTheTown() && slot > kGameSlot && slot <= kTownRooms ? g_town_rooms[slot - 2].folk_time : -1;
}

int PartInGameSlot() {
    CScene *const scene = PlaceScene();
    return scene != nullptr ? PartOfSlot(*scene, kGameSlot) : 0;
}

PartsWord PartsWordOf(PlayerNo player) {
    const int around = GetMainMapNo() != kTownOfParts ? 0 : InInterior() != 0 ? TownAround(player) : OwnPart(player);
    return around == kTownOfParts || IsTownPart(around) ? PartsWord{around, RoomsNow()} : PartsWord{};
}

void PartAsBeside(PlayerNo player, PlayerNo beside) {
    g_own_parts[player.row()] = CurrentPlace() == Place::kTown ? OwnPart(beside) : 0;
}

void PartKept(PlayerNo player, int part) {
    if (part == kTownOfParts || RoomsNow().Holds(part)) {
        g_own_parts[player.row()] = part;
    }
}

void RoomsReserved(mgCMemory *arena) {
    for (FurtherRoom &room : g_town_rooms) {
        u_long128 *const memory = arena != nullptr ? arena->stAlloc64(kRoomQuadwords) : nullptr;
        if (memory == nullptr) {
            LogLine("players: no memory for a further part of the town (arena %d of %d quadwords used)\n", arena != nullptr ? arena->stGetUsed() : 0,
                    arena != nullptr ? arena->stGetSize() : 0);
            return;
        }
        room.whole.stSetChildBuffer(*arena, memory, kRoomQuadwords);
        room.whole.stReset();
    }
    LogLine("players: rooms for %d further parts of the town (arena %d of %d quadwords used)\n", kFurther, arena->stGetUsed(), arena->stGetSize());
}

void PartRoomStep(int at) {
    CScene *const scene = PlaceScene();
    if (scene == nullptr || g_room_read.slot == 0) {
        return;
    }
    if (at == 1) {
        PutRoomIn(*scene, g_room_read.slot);
        return;
    }
    PutRoomOut(*scene);
    if (at == 2) {
        LogLine("players: part %d of the town is here (slot %d)\n", PartOfSlot(*scene, g_room_read.slot), g_room_read.slot);
        g_room_read.slot = 0;
        NumbersOfLeader(*scene);
    }
}

void RoomsOver() {
    CScene *const scene = PlaceScene();
    if (scene == nullptr || !InTheTown()) {
        return;
    }
    if (g_room_read.slot != 0) { // (a door's load ends a read under way, as the game's own LoadSubMap does)
        const InRoom in(*scene, g_room_read.slot);
        scene->bg_load_step = 0;
        g_room_read.slot = 0;
    }
    const std::optional<ResidentNo> resident = Resident();
    const std::optional<PlayerNo>   goer = TownEventTakerNow();
    const int                       own = goer && InPlace(*goer) ? OwnPart(*goer) : resident ? OwnPart(resident->player()) : kTownOfParts;
    const TownRooms                 rooms = RoomsNow();
    std::ranges::fill(g_own_parts, own);
    for (int slot = kTownRooms; slot > kGameSlot; --slot) {
        if (rooms.part[slot - 1] == 0) {
            continue;
        }
        if (rooms.part[slot - 1] != own) {
            LetGo(*scene, slot);
            continue;
        }
        if (rooms.part[kGameSlot - 1] != 0) {
            LetGo(*scene, kGameSlot);
        }
        {
            const InRoom in(*scene, slot);
            scene->DeleteSubVillager();
        }
        std::swap(scene->map[kGameSlot], scene->map[slot]); // (its name is what the game keeps of it; the load that starts lets it go)
    }
    NumbersOfLeader(*scene);
}

void RoomsAsked(const TownRooms &rooms, int own) {
    g_room_read.asked = rooms;
    g_room_read.asked_own = own;
    std::ranges::fill(g_own_parts, 0);
}

bool RoomsAskedAtDoor(const TownRooms &friends) {
    const int                      door = state::MapBeforeHouse();
    const std::optional<TownRooms> rooms = RoomsWithOwn(friends, door);
    if (!rooms) {
        return false;
    }
    RoomsAsked(*rooms, 0);
    std::ranges::fill(g_own_parts, IsTownPart(door) ? door : kTownOfParts); // (slot 1's may be another's)
    state::MapBeforeHouseAs(rooms->part[0] != 0 ? rooms->part[0] : -1);
    return true;
}

PartWalk::PartWalk(PlayerNo player, int &now_load) : player_(player), now_load_(now_load), load_was_(std::exchange(now_load, -1)) {
    CScene &scene = *PlaceScene();
    std::copy_n(CharaOldPos, 4, old_);
    const int own = OwnPart(player), read = scene.bg_load_step != 0 && g_room_read.slot != 0 ? load_was_ : 0;
    if (read != own && (!IsTownPart(own) || RoomsNow().Holds(own))) { // (its own comes after the one read now: it waits at the lines too)
        hidden_ = true;
        step_was_ = std::exchange(scene.bg_load_step, 0);
    }
    name_was_ = std::exchange(scene.map[kGameSlot].name[0], '\0');
}

PartWalk::~PartWalk() {
    CScene &scene = *PlaceScene();
    if (scene.map[kGameSlot].name[0] == '\0') {
        scene.map[kGameSlot].name[0] = name_was_;
    }
    if (hidden_) {
        scene.bg_load_step = step_was_;
    }
    now_load_ = load_was_;
}

void PartWalk::Ends(bool at_line) {
    const int           own = OwnPart(player_);
    const bool          missing = IsTownPart(own) && !RoomsNow().Holds(own); // (read later, or no room for it: a fourth player's fourth part)
    CActionChara *const body = at_line || missing ? BodyOf(player_) : nullptr;
    if (body == nullptr || PortTownControlMode != EDIT_CONTROL_PLAYER) {
        return;
    }
    constexpr float kStep = 60.0f; // (further than a step: its last place is of before a door or a load)
    sceVu0FVECTOR   at{};
    body->GetPosition(at);
    if (mgDistVector(at, old_) < kStep && (at_line || !GroundAt(at))) {
        body->SetPosition(old_);
        std::copy_n(old_, 4, CharaOldPos);
    }
}

void PartsStep(void (*read)(int)) {
    CScene *const scene = PlaceScene();
    if (scene == nullptr || !InTheTown()) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (InPlace(player) && g_own_parts[player.row()] == 0) {
            g_own_parts[player.row()] = OwnPart(player);
        }
    }
    const TownRooms rooms = RoomsNow();
    NotePartsUsed(rooms);
    if (g_room_read.slot != 0 || scene->bg_load_step != 0) {
        return; // (one at a time)
    }
    const std::array<int, kMaxPlayers> wanted = Wanted(false), inside = Wanted(true);
    const auto                         among = [](const std::array<int, kMaxPlayers> &parts, int part) { return std::ranges::find(parts, part) != parts.end(); };
    const auto                         first = [&](const std::array<int, kMaxPlayers> &parts) {
        const auto found = std::ranges::find_if(parts, [&](int part) { return IsTownPart(part) && !rooms.Holds(part); });
        return found != parts.end() ? *found : 0;
    };
    const auto used = [&](int part) { return g_room_read.in_use && g_room_read.used.Holds(part); };
    const auto has = [&](int part) { return among(wanted, part) || among(inside, part) || used(part); };
    const int  outdoors = first(wanted), due = outdoors != 0 ? outdoors : first(inside);
    int        to = 0;
    for (int slot = 1; slot <= kTownRooms; ++slot) {
        const int part = rooms.part[slot - 1];
        if (part != 0 && has(part)) {
            continue;
        }
        if (due != 0 && to == 0) {
            to = slot; // (what lies there goes as the game reads the next in its place)
        } else if (part != 0) {
            LetGo(*scene, slot);
        }
    }
    for (int slot = kTownRooms; slot > 0 && outdoors != 0 && to == 0; --slot) { // (none is free: one kept for who is in a house alone)
        const int part = rooms.part[slot - 1];
        to = part != 0 && !among(wanted, part) && !used(part) ? slot : 0;
    }
    if (due == 0 || to == 0) {
        NumbersOfLeader(*scene);
        return;
    }
    LogLine("players: part %d of the town is read (slot %d)\n", due, to);
    g_room_read.slot = to;
    const InRoom in(*scene, to);
    read(due);
}

void ResetTownPart(PlayerNo player) {
    g_own_parts[player.row()] = 0;
}

void ResetTownRooms() {
    for (FurtherRoom &room : g_town_rooms) {
        room.folk.stSetBuffer(nullptr, 0);
        room.map.stSetBuffer(nullptr, 0);
        room.whole.stSetBuffer(nullptr, 0);
        room.folk_time = -1;
    }
}

void ResetRoomRead() {
    g_room_read = RoomRead{};
}

void ResetRoomIn() {
    g_room_in = RoomIn{};
}

void TownPartsStart() {
    state::AddPlayerPart("town part", OwnPartField);
    state::AddWorldPart("town parts", RoomsField);
}

// Everyone's own part (0: as the town was loaded).
static void PlayersPart(int part) {
    std::ranges::fill(g_own_parts, part);
}

} // namespace coop

using namespace coop;

// EditLoop's lines that read the part a walk crossed into: in a player's pass it is that player's own from here, and read after every walk
// (PartsStep); no player's pass, the plain game, at once as it was.
void CoopSeamTownPartRead(void (*once)(int), int part) {
    const std::optional<PlayerNo> player = PassingPlayer();
    if (!player) {
        once(part);
        return;
    }
    SessionRow(*player).away.last_part = 0; // (what its copy said as it came is over: InBeside)
    if (std::exchange(g_own_parts[player->row()], part) != part) {
        LogLine("players: player %d crosses into part %d of the town\n", player->number(), part);
    }
}

// EditMapJump and EditExitInterior, after the town and slot 1's part are loaded: the further parts a comer's friends hold, each by the same lines in its room.
void CoopSeamTownRooms(void (*once)(int &, int &)) {
    CScene *const   scene = PlaceScene();
    const TownRooms asked = std::exchange(g_room_read.asked, TownRooms{});
    if (scene == nullptr || GetMainMapNo() != kTownOfParts) {
        return;
    }
    const int own = std::exchange(g_room_read.asked_own, 0), first = GetSubMapNo();
    for (int slot = kGameSlot + 1; slot <= kTownRooms; ++slot) {
        if (int part = asked.part[slot - 1]; part != 0) {
            const InRoom in(*scene, slot);
            int          loaded = 0;
            once(part, loaded);
            LogLine("players: part %d of the town loaded with it (slot %d, %d)\n", part, slot, loaded);
        }
    }
    if (GetSubMapNo() != first) { // (the game's one number of it: slot 1's, as with that one alone)
        state::MapNumbers numbers = state::ReadMapNumbers();
        numbers.sub = first;
        state::WriteMapNumbers(numbers);
        scene->SetNowSubMapNo(first);
        GetSaveData()->sub_map_no = static_cast<s16>(first);
    }
    if (own != 0) { // (0: a way out of a house, everyone's part known)
        PlayersPart(RoomsNow().Holds(own) ? own : 0);
    }
}

// CScene::LoadSubVillager (scenevillager.cpp): the first texture block of the folk it loads, and the ending their textures' names get (the
// character's number: two rooms' would be alike, and a model finds its pictures by name). Of the room that is in.
void CoopSeamSubVillagerRoom(int *block, char *ending, int size) {
    if (g_room_in.slot == 0) {
        return;
    }
    const RoomPlace &place = kRoomPlaces[g_room_in.slot - 1];
    if (block != nullptr) {
        *block = place.folk_blocks;
    }
    if (ending != nullptr) {
        std::snprintf(ending, static_cast<std::size_t>(size), "%d", std::atoi(ending) - kGameFolk + place.characters);
    }
}
