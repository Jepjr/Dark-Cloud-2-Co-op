// bodies.cpp: each player's body in the place (plan.md stage 6 tasks 3-4, shape a of M2, SD 102). Jep, 2026-12-08.
// The place's members are the players whose SHARED floor row holds a body (players in this place at this tick); the lowest is
// the resident (the Roster's leader, DC1 v0.4 item 18), whose values the game's globals hold between passes (swap::Handover).
// The game's own body is the player's who plays the game's active person, among players on badges alone their leader's (PlaceBody sets it
// before the game's load), and that player is the first to join the place; a lower member then leads. Every place's start reserves room
// for kMaxPlayers - 1 further bodies (objects, character buffer, texture block) and loads one for each other player in
// (the Roster's rows, not this PC's seats) with the game's own SetupMainUnit, through scene slots 0-5 while the resident's six entries
// wait aside; then its entries go to co-op's table and come back into 0-5 for its passes only (shape a). Slots 120-127 stay free
// for the aliases monsters see (stage 6 task 6). A player taken in while the place goes on gets a body the same way, into a room
// nobody uses, at a frame's end (LoadJoinersBody; s8-joiner-body). Loading is M2's (debug\wt\m2-swap\src\testhooks\m2probe.cpp).
#include "coop/players/hero_effects.hpp"
#include "coop/players/players.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <numbers>
#include <span>
#include <utility>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "coop/core/town_map.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/beside.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/body_rooms.hpp"
#include "coop/players/body_steps.hpp"
#include "coop/players/load_steps.hpp"
#include "coop/players/body_turns.hpp"
#include "coop/players/bank_order.hpp"
#include "coop/players/comes_in.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/entrance.hpp"
#include "coop/players/fish_body.hpp"
#include "coop/players/free.hpp"
#include "coop/players/fisher_slot.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/item_rule.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/key_items.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/place_lead.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/records.hpp"
#include "coop/players/ridepod_voice.hpp"
#include "coop/players/rod.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/scene_place.hpp"
#include "coop/players/seal.hpp"
#include "coop/players/shot.hpp"
#include "coop/players/support.hpp"
#include "coop/players/swap_set.hpp"
#include "coop/players/town_parts.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/trade.hpp"
#include "coop/players/world.hpp"
#include "coop/state/checksum.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/arena_leases.hpp"
#include "coop/state/image.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"
#include "coop/state/world_hold.hpp"
#include "coop/core/log_line.hpp"

namespace coop {
namespace {

constexpr int kStacks = 7;          // ... and its part workspaces (CHARA_MEM_STACK_NUM)
constexpr int kParts = 6;           // a hero's scene parts: body, two weapons, hat, two packs (charasetup.cpp:193)
using rooms::kGameRoom, rooms::kNoRoom, rooms::kRooms; // (body_rooms.hpp: which body lies in which room)
constexpr int kDngFreeSlot = 120;   // the dungeon's unused slots 120-127 (census 0.1)
constexpr int kDngFreeSlots = 8;
constexpr int kAliasSlot = kDngFreeSlot; // stage 6 task 6: one alias slot per player, by its row (monsters' targets, prims' owners)
constexpr int kDngTexFirst = 17, kDngTexLast = 23; // the dungeon's free texture blocks (M2), one per further body
constexpr int kTownTexFirst = 71, kTownTexLast = 99;
constexpr int kTownGameTexb = 70; // the game's own body's block (dng_main.cpp:635, editloop.cpp:859)
static_assert(kMaxPlayers <= kDngFreeSlots, "8 players at most: the game leaves eight character slots of a dungeon's scene free (120 to 127), and every player needs one there");
static_assert(kParts <= kAliasSlot, "bodies load through slots 0-5, apart from the alias slots");
constexpr int kBankQuadwords = 4650; // a hero's bank's tables: the human layout's stack 3 (charasetup.cpp mem_table), where the game loads them
static_assert(kRooms <= kDngTexLast - kDngTexFirst + 1 && kRooms <= kTownTexLast - kTownTexFirst + 1, "a texture block per body");

// What a body loads from: who the player is, and what each person and the robot wear.
struct Worn {
    s32           hero = -1; // -1: no body
    s32           monster = -1;
    CGameDataUsed equip[2][std::extent_v<decltype(CHARA_DATA::equip)>];
    CGameDataUsed parts[std::extent_v<decltype(ROBO_DATA::parts)>];
};

// PER_ACTOR, lifetime: floor. A player's body in the place: the object, its six scene entries while out of the scene (they
// visit slots 0-5 for the player's passes; the game's own body's stay in the scene), its room.
struct Body {
    // Who holds the six entries, each a counted reference moved as plain bytes: one at a time, so each is let go once (EndEntries).
    enum class Entries : unsigned char { kNone, kRow, kSwap }; // this row's table (from the load to the join), then the player's swap copies
    bool          loaded = false;
    bool          game_body = false; // the game's own (the first member's): its entries are the scene's
    bool          mid_place = false; // loaded while the place went on: it stands where it is put, not where the place begins
    bool          no_hand = false;   // its weapon did not load by the step, and its record is as it was then (worn.ipp)
    bool          for_state = false; // loaded as another copy has it, or its fishing is, for a state that is not in yet: its record is not what it wears (body_as_giver.ipp)
    std::string_view waits_for;      // what holds its load by the step back, for the log alone
    bool          refused = false;   // it had no room here, or did not load: the place's next start loads it
    int           chr = -1;
    int           room = -1;
    int           bank_room = -1; // where its sound bank's tables lie (BankRoomOf); -1: nowhere yet
    CActionChara *object = nullptr;
    Entries       held_by = Entries::kNone;
    CCharacter2  *parts[kParts]{};  // whose entries they are, by the characters they hold (SeenInScene; never read through)
    Worn          from;             // what it was loaded from (LoadBody), or wore as its player went out of the place (StepOut)
    int           in_scene = -1;    // how many of them lay in the scene as its place ended (EntriesSeen); -1: the place goes on
    alignas(16) unsigned char entries[kParts][sizeof(CSceneCharacter)]{};
};
// PER_ACTOR, lifetime: floor. Room for one further body, reserved at the place's start whoever is joined: its six objects, its
// character buffer (the game's own mgCMemory per hero, as BuffCharacter for the game's), its texture block.
struct Room {
    bool         ready = false;
    int          user = -1; // the player row whose body it holds, or -1
    bool         used = false; // a body was loaded in it since the place's start: its textures and files go before the next one's
    CActionChara *parts[kParts]{};
    mgCMemory    buffer;
    mgCMemory    stacks[CHARA_MEM_STACK_NUM];
    mgCMemory    trail; // its sword-trail arena: the game's change re-shares it from the weapon's workspace (CoopSeamTrailStack)
    int          texb = -1;
    int          tex_first = 0, tex_last = -1; // where its texture block comes from (the town picks it at the load)
};
// PER_ACTOR, lifetime: floor. Room for the sound bank of the hero whose body lies in one storage (BankRoomOf: two bodies that change places take theirs along) (the bank's tables) when co-op loads it again
// beside another member's (KeepBanks): the game's part workspaces as MenuCharaSoundEnter indexes them (MorattaStack), every
// one on the same block, so whichever the hero's kind picks is the room's.
struct BankRoom {
    bool      ready = false;
    int       chr = -1, monster = -1; // the hero, and a monster form's number, whose bank it holds in the port as it is open now
    int       bank = -1;
    mgCMemory stacks[CHARA_MEM_STACK_NUM];
};
// PER_ACTOR, lifetime: floor. The place's bodies: each player's actor and the room it was loaded in, made by the game's own load
// at the place's start from SHARED rows (who is joined), so every copy in the place holds the same bodies in the same rooms;
// the place they stand in (its kind, scene and arena, as the game's seams gave them). Who is a member is not here: the SHARED
// floor row says it (InPlace). Addresses are this process's own (never carried or summed: a joiner loads the place).
struct PlaceState {
    Place                         place = Place::kNone;
    CScene                       *scene = nullptr;
    mgCMemory                    *arena = nullptr;
    std::array<Body, kMaxPlayers> bodies{};
    Room                          rooms[kRooms];
    BankRoom                      banks[kRooms + 1];  // by the body's room, the game's own body's last (BankRoomOf)
    int                           game = -1;          // the row of the player whose body the game's own is (StartsPlace as the place began)
    std::optional<Character>      badge;              // the badge the game's own body was loaded as; none: a hero's (GameBodyPlayer)
    // The game's own body's storage as the game hands it to its menu (MENU_INIT_ARG: the character buffer, the part
    // workspaces, the texture block), taken at the place's first menu open: what a hero change of the game body's player loads into.
    struct MenuStorage {
        bool       held = false;
        mgCMemory *buffer = nullptr;
        mgCMemory *stacks = nullptr;
        int        texb = -1;
    } game_storage;
    std::array<CActionChara *, kParts> game_parts{}; // the game's own body's six objects (JoinPlace): the storage's, whoever's body lies in it
    mgCMemory *game_arena = nullptr; // ... and where the game made them: in a town another arena than the rooms' (editloop.cpp:793)
    ComesIn    comes_in; // who waits outside the place, as the last frame's end said (ComersLook)
};
PlaceState g_place;

// SHARED, lifetime: tick (set and cleared around one load, which runs alike on every copy; sum: none). The texture block a body loads into outside its player's pass (LoadBody, a scene's switch); none: no such load runs.
std::optional<int> g_loads_block;

struct LoadsBlock { // for as long as one lives
    explicit LoadsBlock(int block) { g_loads_block = block; }
    ~LoadsBlock() { g_loads_block.reset(); }
    LoadsBlock(const LoadsBlock &) = delete;
    LoadsBlock &operator=(const LoadsBlock &) = delete;
};

// A town's map was loaded and its arrival event is not over yet. from: where the first player stood as the others were stood beside it (JoinPlace);
// none: nobody was stood in it (a map jump in the town's loop keeps the bodies where they stood in the place before).
struct Arrival {
    std::optional<std::array<float, 3>> from;
};
// SHARED, lifetime: floor. From a town's map load until its arrival event is over (ArrivalStep). sum: none: carried with a state (one may be taken
// in that event); what it decides, where they stand, is summed.
std::optional<Arrival> g_arrival;

Body &BodyRow(PlayerNo player) {
    return g_place.bodies[static_cast<std::size_t>(player.row())];
}

// The body's bank room: the port keeps a bank's address, so it stays the body's when two change places or its player stands in a new one (body_build.ipp).
// The first time that of the storage it lies in, or, another body's bank there, the first nobody has.
BankRoom &BankRoomOf(Body &body) {
    const auto held = [&body](int room) {
        return std::ranges::any_of(g_place.bodies, [&](const Body &each) { return &each != &body && each.bank_room == room; });
    };
    if (body.bank_room < 0) {
        body.bank_room = body.game_body || body.room < 0 ? kRooms : body.room;
        for (int room = 0; held(body.bank_room) && room <= kRooms; ++room) {
            body.bank_room = held(room) ? body.bank_room : room;
        }
    }
    return g_place.banks[static_cast<std::size_t>(body.bank_room)];
}

template <class... Args> void Say(const char *format, Args... args) {
    coop::LogLine(format, args...);
}

// The game's hero of the place's game body (its user data's active character).
HeroId GameHero() {
    CUserDataManager *user = GetUserDataMan();
    const auto        hero = HeroId::FromChrNo(user != nullptr ? user->active_chr_no : 0);
    return hero ? *hero : HeroId(HeroId::Kind::Max);
}

// The player whose body the game's own is: the one in who plays what it was loaded as, the badge of a place that players on badges began,
// else the game's active person (the Roster's hero).
std::optional<PlayerNo> GameBodyPlayer() {
    return roster::PlayerOf(g_place.badge.value_or(Character::Hero(GameHero())));
}

// Who leads those players now (place_lead.hpp LeadOf).
template <class Among> std::optional<PlayerNo> LeadOf(Among among) {
    return lead::LeadOf(among, loan::LentBits());
}

// The player whose body the game loads as a place starts (place_lead.hpp Starts), by the SHARED rows of who comes into it. The persons to lend
// are asked of the Roster and the story's party, not of the loans, which a copy that arrives begins with its first tick (loan::Step). The same
// before and after PlaceBody.
std::optional<PlayerNo> StartsPlace() {
    const CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return GameBodyPlayer();
    }
    return lead::Starts(GlobalsNow(), lead::Lends(user->party_member, loan::LentBits()));
}

// The room of a player's further body, by the two numbers alone, never by who loaded first (body_rooms.hpp; DC1 coop_town.cpp:12730 TownBodyBlock,
// coop_members.cpp PartnerPlayer). So of two copies whose game body is one player's, every body lies in the same room.
int RoomOf(PlayerNo player) {
    return rooms::RoomOf(player, g_place.game);
}

// Which room each body here lies in.
rooms::Rooms RoomsHere() {
    rooms::Rooms here;
    here.game = g_place.game;
    for (PlayerNo player : AllPlayers()) {
        if (const Body &body = BodyRow(player); body.loaded) {
            here.Of(player) = body.game_body ? kGameRoom : body.room;
        }
    }
    return here;
}

// Whether a body can be loaded there now: a room nobody has, or the game's own body's storage once nobody's body lies in it.
bool RoomFree(int room) {
    if (room == kGameRoom) {
        return !rooms::WhoIn(RoomsHere(), kGameRoom) && g_place.game_parts[0] != nullptr && g_place.game_arena != nullptr;
    }
    return room >= 0 && room < kRooms && g_place.rooms[room].ready && g_place.rooms[room].texb >= 0 && g_place.rooms[room].user < 0;
}

int FreeTextureBlock(int from, int to) {
    for (int i = from; i <= to; ++i) {
        bool held = false;
        for (const Room &room : g_place.rooms) {
            held = held || room.texb == i;
        }
        if (!held && i < mgTexManager.block_max && mgTexManager.blocks != nullptr && mgTexManager.blocks[i].texture == nullptr) {
            return i;
        }
    }
    return -1;
}

// The player's swap (or the scene, its player's values in the globals) holds those six entries from here.
void SwapHolds(Body &body, const CSceneCharacter *entries) {
    body.held_by = Body::Entries::kSwap;
    for (int i = 0; i < kParts; ++i) {
        body.parts[i] = entries[i].Resource().Get();
    }
}

// How many of the body's entries lie in the scene's own slots now: looked at, not worked out from who holds the globals.
int SeenInScene(const Body &body) {
    int seen = 0;
    for (int i = 0; i < kParts && g_place.scene != nullptr && body.held_by == Body::Entries::kSwap; ++i) {
        const CCharacter2 *const there = g_place.scene->chara[i].Resource().Get();
        seen += there != nullptr && there == body.parts[i] ? 1 : 0;
    }
    return seen;
}

void NewPlace(Place place, CScene *scene, mgCMemory *arena) {
    BuildOver("the place is over");
    for (PlayerNo player : AllPlayers()) {
        ResetBody(player); // (before the swap drops the old place's fields: the entries of who joined are in its copies)
    }
    for (Room &room : g_place.rooms) {
        room.ready = false;
        room.user = -1;
        room.used = false;
        room.texb = -1;
        for (CActionChara *&part : room.parts) {
            part = nullptr;
        }
    }
    StartPlaceSteps();
    swap::PlaceStarts(place);
    g_place.place = place;
    g_place.scene = scene;
    g_place.arena = arena;
    g_place.game_storage = {};
    g_place.game_parts = {};
    g_place.game_arena = nullptr;
    g_place.comes_in = {};
    g_place.game = -1;
    g_place.badge.reset();
    StartLifetime(Lifetime::kFloor); // every record of the place's lifetime, every player's and the place's own (records.hpp)
}

// Room for a further body of each player but one, and one to build in (body_rooms.hpp kRooms), at the place's start, whoever is joined (a player arriving later finds its room).
void ReserveRooms(int extra_quadwords, int tex_first, int tex_last, bool tex_now) {
    int reserved = 0;
    for (Room &room : g_place.rooms) {
        room.tex_first = tex_first;
        room.tex_last = tex_last;
        for (CActionChara *&part : room.parts) {
            part = dc2::memory::NewObject<CActionChara>(*g_place.arena);
            if (part == nullptr) {
                break;
            }
        }
        const int size = GetCharaMemAllocSize() + extra_quadwords;
        auto     *memory = room.parts[kParts - 1] != nullptr ? g_place.arena->stAlloc64(size) : nullptr;
        room.texb = tex_now ? FreeTextureBlock(tex_first, tex_last) : -1;
        if (memory == nullptr || (tex_now && room.texb < 0)) {
            Say("players: room for %d of %d further bodies (arena %d of %d quadwords used, texture block %d)", reserved, kRooms,
                g_place.arena->stGetUsed(), g_place.arena->stGetSize(), room.texb);
            room.texb = -1;
            break;
        }
        room.buffer.stSetChildBuffer(*g_place.arena, memory, size);
        room.buffer.stReset();
        room.ready = true;
        ++reserved;
    }
    for (BankRoom &bank : g_place.banks) {
        bank.ready = false;
        bank.bank = -1;
        auto *memory = g_place.arena->stAlloc64(kBankQuadwords);
        if (memory == nullptr) {
            Say("players: no room for a sound bank (arena %d of %d quadwords used)", g_place.arena->stGetUsed(), g_place.arena->stGetSize());
            break;
        }
        for (mgCMemory &stack : bank.stacks) {
            stack.stSetChildBuffer(*g_place.arena, memory, kBankQuadwords);
            stack.stReset();
        }
        bank.ready = true;
    }
    Say("players: room for %d further bodies and a sound bank each (arena %d of %d quadwords used)", reserved,
        g_place.arena->stGetUsed(), g_place.arena->stGetSize());
}

// A member's monster form's number as the player holds it now (a swap line: swap::ValueAt), the global when it is not bound.
int MonsterIdOf(PlayerNo player, const CUserDataManager *user) {
    const unsigned char *held = swap::ValueAt(player, &user->monster_id);
    s16 id = user->monster_id; // (the field's own width: its swap line holds its two bytes)
    if (held != nullptr) {
        std::memcpy(&id, held, sizeof id);
    }
    return id;
}

} // namespace

int BadgeForm(const CUserDataManager &user, int badge) {
    const MOS_CHANGE_PARAM &record = user.monster_box.monster[badge];
    if (record.enable != 0) {
        return record.monster_id;
    }
    int starters[MOS_SELECT_LEVEL_MAX] = {}; // (the game's own list, as its EnableChange reads it: userdata.cpp:2285)
    return get_monster_tbl_bajjilevel(starters, badge, -1, 0) > 0 ? starters[0] : 0;
}

s16 MonsterToLoad(PlayerNo player, const CUserDataManager &user) {
    const std::optional<Character> character = roster::CharacterOf(player);
    const std::optional<int>       badge = character ? character->badge() : std::nullopt;
    return badge ? static_cast<s16>(BadgeForm(user, *badge)) : s16{0};
}

// The monster number the player keeps with its own character: the one that loads by, a hero's Monica's own (as PlaceBody leaves it).
s16 OwnMonster(PlayerNo player, const CUserDataManager &user) {
    const std::optional<Character> own = roster::CharacterOf(player);
    return own && own->badge() ? MonsterToLoad(player, user) : loan::MonicaForm();
}

namespace {

// Before the game loads its own body at a place's start: the globals name the body of the player it is (StartsPlace), so a badge player's
// is loaded as its monster form. A hero's stays as the game has it, its form too.
// A hold, named: when nobody in the session, or on the way into it, picked the game's active person, the hero who leads takes it by a Roster command where the
// story's scenes need it (place_lead.hpp Takes: the prologue, Monica's, with Max nobody's to be; and back after it). Never one who picked Monica: she is lent. A badge player never does. The
// groups elsewhere start no place now: they are told (trade::Becomes). One in a trade stays who it is: its other group reckons with that.
// Every hero's monster number is Monica's own form (loan::MonicaForm): no badge's stays in the globals for a hero, or a save.
void PlaceBody() {
    CUserDataManager *user = GetUserDataMan();
    for (PlayerNo player : AllPlayers()) { // (who was a scene's hero in the place before is who they picked again: scene_hero.ipp)
        const std::optional<Character> picked = roster::In(player) && !SessionRow(player).away.away ? trade::GoesBackTo(player) : std::nullopt;
        if (picked && roster::CharacterFree(*picked, player) && !trade::InTrade(player)) {
            const roster::Refusal refusal = trade::BecomesAgain(player, *picked);
            Say("players: player %d is hero %d again, whom they picked (refusal %d)", player.number(), picked->number(), static_cast<int>(refusal));
        }
    }
    const std::optional<PlayerNo> starts = StartsPlace();
    if (!starts || user == nullptr) {
        return;
    }
    const s16       form = loan::MonicaForm();
    const Character story = Character::Hero(GameHero()), plays = *roster::CharacterOf(*starts);
    const bool      of_badge = lead::OfBadge(GlobalsNow());
    if (!plays.badge()) {
        user->monster_id = form;
    }
    if (!plays.badge() && !of_badge) {
        if (const std::optional<Character> takes = lead::Takes(GlobalsNow(), *starts, user->party_member)) {
            const roster::Refusal refusal = trade::Becomes(*starts, *takes);
            Say("players: no player plays the game's hero %d: player %d takes it (refusal %d)", GameHero().chr_no(), starts->number(),
                static_cast<int>(refusal));
        }
        if (roster::CharacterOf(*starts) == story) {
            return;
        }
    }
    if (plays.badge()) {
        user->monster_id = MonsterToLoad(*starts, *user);
    }
    user->SetActiveChrNo(plays.OwnBody().chr_no());
    Say("players: the place's own body is player %d's: hero %d, monster %d", starts->number(), static_cast<int>(user->active_chr_no),
        static_cast<int>(user->monster_id));
}

// What a body of hero chr loads from now.
Worn WornNow(const CUserDataManager &user, int chr) {
    Worn worn;
    worn.hero = chr;
    worn.monster = user.monster_id;
    for (int person = 0; person < 2; ++person) {
        std::copy(std::begin(user.chara_data[person].equip), std::end(user.chara_data[person].equip), std::begin(worn.equip[person]));
    }
    std::copy(std::begin(user.robo_data.parts), std::end(user.robo_data.parts), std::begin(worn.parts));
    return worn;
}

// The game's battle view as a body's own while it loads, then as it was. The game sets it for the hero before it loads one, and the hero's
// action script asks it for the hero's weapon as it begins (actscript.cpp:2474): of a monster form, which has none, that read is of nothing.
// The two time statics SetChrNo clears go back too, where a player holds the globals (with none, that player's join builds them anew).
class ViewForLoad {
public:
    explicit ViewForLoad(int chr) : view_(BattleParamater) {
        if (const std::optional<HolderNo> holder = swap::Holder()) {
            for (Time &time : times_) {
                time.live = swap::LiveNamed(holder->player(), time.name);
                if (time.live != nullptr) {
                    std::memcpy(time.kept, time.live, sizeof time.kept);
                }
            }
        }
        BattleParamater.SetChrNo(chr);
    }
    ~ViewForLoad() {
        BattleParamater = view_;
        for (const Time &time : times_) {
            if (time.live != nullptr) {
                std::memcpy(time.live, time.kept, sizeof time.kept);
            }
        }
    }
    ViewForLoad(const ViewForLoad &) = delete;
    ViewForLoad &operator=(const ViewForLoad &) = delete;

private:
    struct Time {
        const char    *name;
        unsigned char *live = nullptr;
        unsigned char  kept[4] = {}; // (a float and an int)
    };
    CBattleCharaInfo view_;
    Time             times_[2] = {{"BattleParamater_Time"}, {"BattleParamater_TimeBand"}};
};

// Where a body loads: a room, or the game's own body's storage once nobody's body is in it (LoadJoinersBody).
struct LoadsInto {
    CActionChara *const *parts;
    mgCMemory           *arena; // the parts' own: an object named with another arena is no resource (scene.cpp:710)
    mgCMemory           *buffer;
    mgCMemory           *stacks;
    int                  texb;
    bool                 used; // something was loaded in it before: it goes first
};

LoadsInto Into(Room &room) {
    return {room.parts, g_place.arena, &room.buffer, room.stacks, room.texb, std::exchange(room.used, true)};
}

// Loads a body of hero chr into a room with the game's own SetupMainUnit, through slots 0-5: the resident's six entries wait
// aside, the loader fills 0-5 as it always does, the new body's entries go to the row's table, the resident's come back.
// A monster form's number is the one the game's loader reads from the user data (charasetup.cpp:405): the body's own while it runs.
bool LoadBody(Body &body, const LoadsInto &room, std::span<u8> read, CUserDataManager *user, int town, s16 form) {
    CScene *scene = g_place.scene;
    alignas(16) unsigned char aside[kParts][sizeof(CSceneCharacter)];
    for (int i = 0; i < kParts; ++i) {
        std::memcpy(aside[i], static_cast<void *>(&scene->chara[i]), sizeof(CSceneCharacter));
        ::new (static_cast<void *>(&scene->chara[i])) CSceneCharacter();
        if (room.parts[i] != nullptr) { // (a room has all six)
            scene->AssignChara(i, dc2::scene::CharacterResource::FromArena(*room.arena, *room.parts[i]));
        }
        scene->SetType(SCENE_DATA_CHARA, i, SCENE_CHARA_TYPE_PLAYER);
    }
    if (room.used) { // (a player who left had it: what it held goes as the game's own hero change lets the old hero's go)
        dc2::character::PrepareUnitReload(*scene);
        mgTexManager.DeleteBlock(room.texb);
    }
    state::BodyTexturesIn(); // (from the pool's far end: the world's textures lie alike whenever a body came)
    const s16 global_form = user->monster_id;
    user->monster_id = form;
    const int ok = [&] {
        const ViewForLoad view(body.chr);
        const LoadsBlock  loads(room.texb);
        return SetupMainUnit(read, room.buffer, room.stacks, room.texb, scene, user, body.chr, town);
    }();
    body.from = WornNow(*user, body.chr);
    user->monster_id = global_form;
    state::BodyTexturesOut();
    scene->SetCharaTexb(0, room.texb);
    scene->chara[0].status = reinterpret_cast<CSceneCharacter *>(aside[0])->status;
    body.object = static_cast<CActionChara *>(scene->GetCharacter(0));
    for (int i = 0; i < kParts; ++i) {
        std::memcpy(body.entries[i], static_cast<void *>(&scene->chara[i]), sizeof(CSceneCharacter));
        std::memcpy(static_cast<void *>(&scene->chara[i]), aside[i], sizeof(CSceneCharacter));
    }
    body.held_by = Body::Entries::kRow;
    body.loaded = ok != 0 && body.object != nullptr;
    if (!body.loaded) {
        Say("players: a body of hero %d did not load (SetupMainUnit %d)", body.chr, ok);
    }
    return body.loaded;
}

// What a load really read, whatever number it was asked for: the model's first frame and its first texture, by the names in its files.
std::string ModelRead(const Body &body, int texb) {
    const mgCFrame   *frame = body.object != nullptr ? body.object->CObjectFrame::frame : nullptr;
    const mgCTexture *texture = mgTexManager.blocks[texb].texture;
    return std::string(frame != nullptr && frame->name != nullptr ? frame->name : "-") + "/" + (texture != nullptr ? texture->name : "-");
}

void LoadBank(PlayerNo player, Body &body);

// The four-body measurement (debug\test\measure\players_four_bodies.py and players_four_monsters.py: a job's, never a row's), DC2_BODY_ROOM_MEASURE. Unset: nothing of it runs.
//   1               every room nobody has is filled with Max and Monica in turn, their entries ended again (12-08)
//   start           nothing more is loaded: the same lines, for a start to be timed beside
//   forms:<n>:<n>   each room nobody has gets that monster form as its number's player's body, and stays: the player is no member of the
//                   Roster, but JoinPlace takes it into the place, so its passes step and draw it (players_measure.ipp calls it)
const char *Measure() {
    return std::getenv("DC2_BODY_ROOM_MEASURE");
}

double MsSince(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}

// The form's body and sound bank in its player's room, timed, and what each takes. The bank is loaded into an arena far larger than
// a bank room, so its line says what it needs, fit or not.
void LoadMeasuredForm(PlayerNo player, int form, std::span<u8> read, CUserDataManager *user, int town) {
    constexpr int kBigBank = 40000;
    const int     r = RoomOf(player);
    Body         &body = BodyRow(player);
    Room         &room = g_place.rooms[r];
    if (!room.ready || room.texb < 0 || room.user >= 0) {
        Say("players: measure: form %d: no room %d", form, r);
        return;
    }
    body.chr = HeroId(HeroId::Kind::MonsterForm).chr_no();
    body.room = r;
    body.mid_place = true; // (it stands on a free spot by the first member: FreeSpotBeside)
    room.user = player.row();
    const s16  number = static_cast<s16>(form);
    const int  textures = mgTexManager.texture_num;
    const auto from = std::chrono::steady_clock::now();
    LoadBody(body, Into(room), read, user, town, number);
    const double body_ms = MsSince(from);
    int blocks = 0, count = 0;
    for (const mgCTexture *texture = mgTexManager.blocks[room.texb].texture; texture != nullptr; texture = texture->next) {
        blocks += texture->image_blocks + texture->clut_size;
        ++count;
    }
    Say("players: measure: form %d player %d room %d loaded %d in %.1f ms; %d textures, %d quadwords, pool %d to %d of %d", form,
        player.number(), r, body.loaded ? 1 : 0, body_ms, count, blocks * 16, textures, mgTexManager.texture_num, mgTexManager.texture_max);
    for (int i = 0; i < kStacks; ++i) {
        if (room.stacks[i].stGetSize() > 0) {
            Say("players: measure: form %d workspace %d: %d of %d quadwords", form, i, room.stacks[i].stGetUsed(), room.stacks[i].stGetSize());
        }
    }
    BankRoom &bank = BankRoomOf(body);
    auto     *memory = g_place.arena->stAlloc64(kBigBank);
    if (!body.loaded || memory == nullptr) {
        Say("players: measure: form %d: no bank loaded (body %d, arena %d)", form, body.loaded ? 1 : 0, memory != nullptr ? 1 : 0);
        return;
    }
    for (mgCMemory &stack : bank.stacks) {
        stack.stSetChildBuffer(*g_place.arena, memory, kBigBank);
        stack.stReset();
    }
    const auto bank_from = std::chrono::steady_clock::now();
    LoadBank(player, body);
    int used = 0;
    for (mgCMemory &stack : bank.stacks) {
        used = std::max(used, stack.stGetUsed());
    }
    Say("players: measure: form %d bank %08x needs %d quadwords, a bank room has %d; %.1f ms", form, static_cast<unsigned>(bank.bank), used,
        kBankQuadwords, MsSince(bank_from));
}

// The players whose bodies a place's start loads: every player in but the game body's (the Roster's rows), each as its own
// hero (the Roster's: never worked out here) into the room of its number (RoomOf), the first room first. Every room has its texture block
// from here on, whoever is in (a floor's since ReserveRooms; a town has loaded its own by now, so the free ones are known).
void LoadBodies(std::span<u8> read, CUserDataManager *user, int town) {
    const char *measure = Measure();
    for (Room &room : g_place.rooms) {
        room.texb = room.ready && room.texb < 0 ? FreeTextureBlock(room.tex_first, room.tex_last) : room.texb;
    }
    const std::optional<PlayerNo> game = StartsPlace();
    g_place.game = game ? game->row() : -1;
    if (game) {
        const Character plays = *roster::CharacterOf(*game);
        g_place.badge = plays.badge() ? std::optional<Character>(plays) : std::nullopt;
        BodyRow(*game).chr = roster::CharacterOf(*game)->OwnBody().chr_no();
    }
    for (int r = 0; r < kRooms; ++r) {
        for (PlayerNo player : AllPlayers()) {
            const std::optional<Character> character = roster::CharacterOf(player);
            if (!character || player == game || RoomOf(player) != r) { // (nothing: not in)
                continue;
            }
            Body &body = BodyRow(player);
            Room &room = g_place.rooms[r];
            body.chr = character->OwnBody().chr_no();
            if (!room.ready || room.texb < 0) {
                Say("players: no room left for player %d's body", player.number());
                continue;
            }
            body.room = r;
            room.user = player.row();
            if (LoadBody(body, Into(room), read, user, town, MonsterToLoad(player, *user))) {
                Say("players: player %d's body loaded as hero %d (monster %d), room %d, texture block %d, model %s", player.number(), body.chr, body.from.monster, r,
                    room.texb, ModelRead(body, room.texb).c_str());
            }
        }
    }
    int next = 0; // (the measurement's: each room nobody has)
    for (; measure != nullptr && std::strcmp(measure, "1") == 0 && next < kRooms && g_place.rooms[next].ready; ++next) {
        if (g_place.rooms[next].user >= 0) {
            continue;
        }
        Body scratch;
        scratch.chr = next % 2 == 0 ? HeroId(HeroId::Kind::Monica).chr_no() : HeroId(HeroId::Kind::Max).chr_no();
        LoadBody(scratch, Into(g_place.rooms[next]), read, user, town, 0);
        for (auto &entry : scratch.entries) {
            std::destroy_at(reinterpret_cast<CSceneCharacter *>(entry));
        }
    }
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<int> form = MeasuredForm(player)) {
            LoadMeasuredForm(player, *form, read, user, town);
        }
    }
    if (measure != nullptr) {
        Say("players: measure: %d further bodies loaded, arena %d of %d quadwords used", next, g_place.arena->stGetUsed(),
            g_place.arena->stGetSize());
        for (int r = 0; r < kRooms; ++r) {
            Room &room = g_place.rooms[r];
            Say("players: measure: room %d %s, buffer %d of %d quadwords used, texture block %d", r, room.ready ? "ready" : "none",
                room.ready ? room.buffer.stGetUsed() : 0, room.ready ? room.buffer.stGetSize() : 0, room.texb);
        }
    }
}

// Where the fields are that every place exchanges (census 1, PER_ACTOR): the user data's per-player part, the battle view,
// the pads, the camera item. Each takes its own line of the swap set's table (swap_set.cpp); the routines' own statics hand
// theirs in from their seams (CoopSeamActorStatic).
void BindSessionFields() {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        Say("players: no user data at the place's start: the swap set is not bound");
        return;
    }
    swap::BindAddress(&BattleParamater, sizeof BattleParamater, "BattleParamater");
    swap::Bind(&user->active_chr_no, sizeof user->active_chr_no, "active_chr_no");
    swap::Bind(&user->monster_id, sizeof user->monster_id, "monster_id");
    AddBagFields(); // used_data and money: each player's own record (bags.hpp), never a copy of another player's
    swap::BindAddress(&GamePad__2, sizeof GamePad__2, "GamePad__2");
    swap::BindAddress(&PadCtrl, sizeof PadCtrl, "PadCtrl");
    swap::BindAddress(&action_info, sizeof action_info, "action_info");
    swap::BindAddress(&nowScene__2, sizeof nowScene__2, "nowScene__2");
    swap::Bind(&TakePhotoMode, sizeof TakePhotoMode, "TakePhotoMode");
    swap::Bind(&AddProj, sizeof AddProj, "AddProj");
    swap::Bind(&CameraTexb, sizeof CameraTexb, "CameraTexb");
    swap::Bind(&ShutterAnmCnt, sizeof ShutterAnmCnt, "ShutterAnmCnt");
    swap::Bind(&ShowTakePhotoCnt, sizeof ShowTakePhotoCnt, "ShowTakePhotoCnt");
    swap::Bind(&OpenMenu, sizeof OpenMenu, "OpenMenu");
    CoopSeamWaterCnt();
}

void BindDungeonFields() {
    swap::BindAddress(&MainChara__2, sizeof MainChara__2, "MainChara__2");
    swap::Bind(&DngMainScene->player_chara, sizeof DngMainScene->player_chara, "floor player_chara");
    swap::Bind(&DngStatus.active_item, sizeof DngStatus.active_item, "DngStatus.active_item");
    swap::Bind(&DngStatus.eye_view, sizeof DngStatus.eye_view, "DngStatus.eye_view");
    swap::Bind(&DngStatus.status_count, sizeof DngStatus.status_count, "DngStatus.status_count");
    // the first-person view's angles, set with eye_view (InitEyeCamera) and turned by the viewer's stick (EyeCamera)
    swap::Bind(&viewAngleH__2, sizeof viewAngleH__2, "viewAngleH__2");
    swap::Bind(&viewAngleV__2, sizeof viewAngleV__2, "viewAngleV__2");
    // A player's own notices: its weapon's level-up and the damage number over its body (set in its pass, stepped in its
    // pass), and its message strip and item cursor (the table's view kind).
    swap::Bind(&LevelupInfo, sizeof LevelupInfo, "LevelupInfo");
    swap::Bind(&DamageScore2, sizeof DamageScore2, "DamageScore2");
    swap::Bind(&VoiceUnit, sizeof VoiceUnit, "VoiceUnit");
    swap::BindView(&MsgTaskMan, sizeof MsgTaskMan, "MsgTaskMan");
    swap::BindView(&DngStatus.cursor_fade, sizeof DngStatus.cursor_fade, "DngStatus.cursor_fade");
    swap::BindView(&RedMarkModel->draw_request, sizeof RedMarkModel->draw_request, "RedMarkModel draw_request");
    swap::BindAddress(&BTsubo, sizeof BTsubo, "BTsubo");
    swap::BindAddress(&BTsubo2, sizeof BTsubo2, "BTsubo2");
    swap::BindAddress(&BTsuboCol, sizeof BTsuboCol, "BTsuboCol");
}

constexpr const char *kFloorSlotNames[] = {"floor scene slot 0", "floor scene slot 1", "floor scene slot 2",
                                           "floor scene slot 3", "floor scene slot 4", "floor scene slot 5"};
constexpr const char *kTownSlotNames[] = {"town scene slot 0", "town scene slot 1", "town scene slot 2",
                                          "town scene slot 3", "town scene slot 4", "town scene slot 5"};
static_assert(std::size(kFloorSlotNames) == kParts && std::size(kTownSlotNames) == kParts);

// The place's fields, bound at its start whoever is in it yet (never at a player's first pass).
void BindPlaceFields(CScene *scene) {
    BindSessionFields();
    swap::BindModValues();
    const bool floor = g_place.place == Place::kDungeon;
    if (floor) {
        BindDungeonFields();
    } else {
        swap::Bind(&scene->player_chara, sizeof scene->player_chara, "town player_chara");
        swap::Bind(&scene->map_event_no, sizeof scene->map_event_no, "town map_event_no");
        BindBuilder(); // (its own Georama editor: georama_own.cpp)
    }
    for (int i = 0; i < kParts; ++i) {
        swap::BindAddress(&scene->chara[i], sizeof(CSceneCharacter), floor ? kFloorSlotNames[i] : kTownSlotNames[i]);
    }
}

} // namespace

std::optional<int> MeasuredForm(PlayerNo player) {
    constexpr std::string_view kForms = "forms";
    const char *const          measure = Measure();
    if (measure == nullptr || !std::string_view(measure).starts_with(kForms) || roster::In(player)) {
        return std::nullopt;
    }
    const char *at = measure + kForms.size();
    for (PlayerNo each : AllPlayers()) { // (the players nobody is, the lowest first, take the forms in order)
        if (roster::In(each)) {
            continue;
        }
        if (*at != ':') {
            return std::nullopt;
        }
        char      *end = nullptr;
        const long form = std::strtol(at + 1, &end, 10);
        if (each == player) {
            return static_cast<int>(form);
        }
        at = end;
    }
    return std::nullopt;
}

bool SpotIsHeld(PlayerNo player, const float *point) {
    std::array<Standing, kMaxPlayers> holders{};
    for (PlayerNo each : AllPlayers()) {
        CCharacter2 *const body = each != player ? BodyOf(each) : nullptr;
        if (body != nullptr) {
            sceVu0FVECTOR pos{};
            body->GetPosition(pos);
            holders[static_cast<std::size_t>(each.row())] = {std::array<float, 3>{pos[0], pos[1], pos[2]}, entrance::HeadsFor(each)};
        }
    }
    return SpotHeld(point, holders);
}

// A free spot round `at` for a body that comes in while the place goes on (DC1 coop_town.cpp:2682 FreeSpotRoundToan): rings round
// it from its side by the way it faces (beside.hpp), the nearest first, each on ground at its height or a little below, with no wall on the way there
// and clear of every body, every spot one walks to, every character the scene holds and every event that starts by touch. The world's own state
// alone, so every copy finds the same one.
// stays: who stands at spot already stays there when it is such a spot.
static bool SpotBeside(PlayerNo player, const float *at, float yaw, float *spot, float from_chests, float drop, bool stays) {
    constexpr float kEye = 12.0f;  // the height the way there is looked along: over a step, under a fence's top
    CScene         *scene = g_place.scene;
    const auto      character = [&](const float *point) {
        for (int slot = kParts; slot < kDngFreeSlot; ++slot) {
            CCharacter2 *const body = (scene->chara[slot].status & SCENE_DATA_ASSIGNED) != 0 ? scene->GetCharacter(slot) : nullptr;
            if (body != nullptr) {
                sceVu0FVECTOR pos{};
                body->GetPosition(pos);
                if (StandsIn(point, {pos[0], pos[1], pos[2]})) {
                    return true;
                }
            }
        }
        return false;
    };
    // The game's own question of a step (map.cpp CMap::GetEvent, asked of the maps: the scene's own notes what it found): an event that starts by touch
    // there, as a town's way out, would start for whoever is stood in it.
    const auto starts_event = [&](const float *point) {
        float        here[4] = {point[0], point[1], point[2], 1.0f};
        CMap        *maps[4]{};
        const int    count = scene->GetActiveMap(maps, 4);
        MapEventInfo info{};
        return std::any_of(maps, maps + count, [&](CMap *map) { return map->GetEvent(here, MAP_EVENT_CHECK_TOUCH, &info) != nullptr; });
    };
    const std::unique_ptr<CCPoly[]> polys(new CCPoly[256]);
    const auto                      ground = [&](float *point) {
        sceVu0FVECTOR from = {at[0], at[1] + kEye, at[2], 1.0f};
        sceVu0FVECTOR to = {point[0], at[1] + kEye, point[2], 1.0f};
        sceVu0FVECTOR hit{};
        mgVu0FBOX     box{};
        for (int axis = 0; axis < 3; ++axis) {
            box.min[axis] = std::min(from[axis], to[axis]) - (axis == 1 ? kEye + drop : 10.0f);
            box.max[axis] = std::max(from[axis], to[axis]) + 10.0f;
        }
        box.min[3] = box.max[3] = 1.0f;
        const int count = scene->GetColPoly(polys.get(), box, 256);
        if (count <= 0 || CheckHit(polys.get(), count, from, to, hit, 0, 1) >= 0 ||
            CheckHitVertical(polys.get(), count, to, -(kEye + drop), hit, 1) < 0) {
            return false; // a wall on the way, or no ground there
        }
        point[1] = hit[1];
        return true;
    };
    const auto taken = [&](const float *point) {
        float      here[4] = {point[0], point[1], point[2], 1.0f};
        const bool chest = from_chests > 0.0f && TreasureBoxMan != nullptr && TreasureBoxMan->CheckArea(here, from_chests) == 0;
        return SpotIsHeld(player, point) || character(point) || chest;
    };
    const SpotAsks asks{ground, taken, starts_event};
    return stays ? StayOrFindBeside(at, yaw, asks, spot) : FindFreeBeside(at, yaw, asks, spot);
}

bool FreeSpotBeside(PlayerNo player, const float *at, float yaw, float *spot, float from_chests, float drop) {
    return SpotBeside(player, at, yaw, spot, from_chests, drop, false);
}

namespace {

// The member's alias slot takes its body: a copy of its scene entry (the same object and resources), assigned and nothing
// more (no draw or step bit: the body is stepped and drawn by its passes through slot 0).
void PutAlias(PlayerNo player, const CSceneCharacter &entry) {
    if (g_place.place != Place::kDungeon) {
        return;
    }
    CSceneCharacter &alias = g_place.scene->chara[kAliasSlot + player.row()];
    alias = entry;
    alias.status = SCENE_DATA_ASSIGNED;
}

} // namespace

// Whether the world is in its field: no scene plays and no event runs (a hero's change and a joiner's body wait for it).
bool WorldInField() {
    return g_place.place == Place::kDungeon ? DngStatus.mode == DNG_STATUS_FIELD : PortTownLoopMode == EDIT_LOOP_WALK;
}

std::optional<BodySlot> AliasOf(PlayerNo player) {
    return g_place.place == Place::kDungeon && InPlace(player) ? BodySlot::FromSlot(kAliasSlot + player.row()) : std::nullopt;
}

std::optional<PlayerNo> PlayerAtSlot(int scene_slot) {
    const std::optional<PlayerNo> player = PlayerNo::FromRow(scene_slot - kAliasSlot);
    return player && AliasOf(*player) ? player : std::nullopt;
}

bool SessionOpen() {
    return roster::LowestIn().has_value();
}

HeroId GameHeroNow() {
    return GameHero();
}

namespace {

void LoadBank(PlayerNo player, Body &body);

// Whether the player, coming in beside others, waits for a rod: in a town the fishing's things lie in the game's own body's storage, whoever's
// rod it is (editloop.cpp:1360; a floor lends none, dng_main.cpp:1091), so no body loads there meanwhile. By whose storage it is, never by where
// this copy's body lies: one that went into a room here (the storage failed) waits as long as on the copy that has it in the storage.
bool WaitsForRod(PlayerNo player) {
    if (g_place.place != Place::kTown || SubGameRunning() == 0 || g_place.game != player.row()) {
        return false;
    }
    for (PlayerNo each : AllPlayers()) {
        if (each != player && BodyRow(each).loaded && BodyRow(each).game_body) {
            return false; // (another's body lies there: the player's goes into a room)
        }
    }
    return true;
}

} // namespace

static MenuStorage GameStorage();

void ComersLook() {
    g_loads_block.reset();
    BuildLooks();
    for (PlayerNo player : AllPlayers()) {
        g_place.comes_in.FrameEnd(player, WaitsForRod(player));
    }
}

bool LoadJoinersBody(PlayerNo player, std::optional<int> wanted) {
    Body                          &body = BodyRow(player);
    const std::optional<Character> character = roster::CharacterOf(player);
    CUserDataManager              *user = GetUserDataMan();
    if (body.loaded || body.refused || InPlace(player) || g_place.scene == nullptr || !Resident() || !character || user == nullptr ||
        !WorldInField()) {
        return false;
    }
    ResetBody(player); // (one whose load failed as the place began still holds that load's entries and its room)
    if (!wanted && WaitsForRod(player)) {
        return false; // (once the rod is in)
    }
    std::vector<int> storages; // where it may load, the first that takes it
    const auto       may = [&storages](int room) {
        if (RoomFree(room) && std::ranges::find(storages, room) == storages.end()) {
            storages.push_back(room);
        }
    };
    if (wanted) { // (the giver has it in that room: there, or the worlds would name two places for one body)
        may(*wanted);
    }
    may(rooms::RoomForComer(RoomsHere(), player));
    may(RoomOf(player));
    for (int r = 0; r < kRooms; ++r) { // (its own is taken: any room nobody has)
        may(r);
    }
    if (storages.empty()) {
        body.refused = true;
        Say("players: no free room here for player %d's body: it comes at the next place's start", player.number());
        return false;
    }
    // (a buffer of this load's own: the game's, BuffReadData, is an open menu's memory (dng_main.cpp:1039), and whose menu is
    // open differs between copies)
    constexpr std::size_t kReadQuadwords = 260000; // (the game's own read buffer's size, dng_main.cpp:372)
    const std::unique_ptr<u_long128[]> read(new u_long128[kReadQuadwords]);
    const bool floor = g_place.place == Place::kDungeon;
    int        texb = -1;
    for (const int storage : storages) { // (all in this one frame: a player taken in here without a body would be seen by nobody till the next place)
        const bool        game = storage == kGameRoom;
        const MenuStorage games = GameStorage();
        const LoadsInto   into = game ? LoadsInto{g_place.game_parts.data(), g_place.game_arena, games.buffer,
                                                games.stacks, games.texb, true}
                                      : Into(g_place.rooms[storage]);
        body.mid_place = true;
        body.chr = character->OwnBody().chr_no();
        body.game_body = game;
        body.room = storage;
        if (!game) {
            g_place.rooms[storage].user = player.row();
        }
        if (LoadBody(body, into, std::span<u8>(reinterpret_cast<u8 *>(read.get()), kReadQuadwords * sizeof(u_long128)), user, floor ? 0 : 1, MonsterToLoad(player, *user))) {
            texb = into.texb;
            break;
        }
        ResetBody(player);
        Say("players: player %d's body did not load into room %d", player.number(), storage);
    }
    if (!body.loaded) {
        body.refused = true;
        return false;
    }
    if (floor) {
        body.object->effect_man = MainChara__2->effect_man;
        LoadBank(player, body);
    }
    Say("players: player %d's body loaded in the running place as hero %d (monster %d), room %d, texture block %d, model %s", player.number(), body.chr,
        body.from.monster, body.room, texb, ModelRead(body, texb).c_str());
    return true;
}

// Where a member that joins stands from here (PlayerAway): with the place's members, its own arrival's number, their door behind it. Its own
// word of the place it stands in stays: should the state not go in on its copy it is out again where it was (StepOut), and its copy, whose
// place never changed, has no reason to say it a second time: without it no second state was ever offered (seen on s9-same-floor's run 3).
static void AwayNoMore(PlayerNo player, const std::optional<ResidentNo> &resident) {
    keys::Moved(); // (its board came by its group's words)
    PlayerAway &away = SessionRow(player).away;
    const PlayerAway here = resident ? SessionRow(resident->player()).away : away;
    away = PlayerAway{.map = away.map, .stands = away.stands, .number = away.number, .door = here.door, .floor = here.floor, .build = here.build,
                       .house = here.house, .villagers = here.villagers, .part = here.part};
    if (resident) {
        PartAsBeside(player, resident->player());
    }
    trade::Moved();
    if (g_place.place == Place::kDungeon) {
        support::FloorReveals(player);
    }
}

// A player who comes into the house the others of this group are in (s9-meet) came by the same door: its way out is theirs.
static void TakeWayOut(PlayerNo player, PlayerNo resident) {
    swap::TakeValue(player, resident, "OldPos");
    swap::TakeValue(player, resident, "OldRot");
}

// The game stands whoever comes through a door at the door's one point. Alone it stays there; with somebody on that point it stands on the nearest free
// spot by it (DC1 coop_town.cpp SpotBesideToan, TownSecondSpot), on the door's own level and with no wall between, so the door is a walk away.
static void StandByDoor(PlayerNo player) {
    constexpr float     kStep = 12.0f; // (a doorstep: no further down, for there may be no way up again)
    CActionChara *const body = BodyRow(player).object;
    sceVu0FVECTOR       at{}, spot{};
    body->GetPosition(at);
    if (!SpotIsHeld(player, at) || !FreeSpotBeside(player, at, body->rotation[1], spot, 0.0f, kStep)) {
        return;
    }
    body->SetPosition(spot);
    body->ResetDAPosition();
    Say("players: player %d stands by the door, somebody is at it: %.1f %.1f %.1f", player.number(), spot[0], spot[1], spot[2]);
}

// ... and it stands inside that door, as the game's own way in puts one (mapjump.cpp SetInteriorDoorPos; the scene's camera left as it
// is: whoever is in looks on), in its own pass, so it is a member by then.
static void StandInside(PlayerNo player) {
    if (!BeginOwnPass(player)) {
        Say("players: player %d not stood inside the door: the place's values are in nobody's hands", player.number());
        return;
    }
    const int camera = std::exchange(g_place.scene->active_camera, -1);
    SetInteriorDoorPos(g_place.scene);
    g_place.scene->active_camera = camera;
    BodyRow(player).object->ResetDAPosition();
    EndOwnPass();
    StandByDoor(player);
}

// A free spot by where play began on the floor, as its own opening left its player (scene_place.hpp FloorsWayIn); else beside who is here. Never round
// the way in's part itself ("way32" to "way35"): its middle is inside the stairs one comes down by, below the ground beside them.
static void StandAtFloorStart(PlayerNo player, CCharacter2 *beside) {
    const std::optional<scene_place::WayIn> start = scene_place::FloorsWayIn();
    sceVu0FVECTOR                           at{}, spot{};
    CCharacter2                            *body = BodyRow(player).object;
    if (start) {
        std::ranges::copy(start->at, at);
    }
    const bool stands = start && FreeSpotBeside(player, at, start->yaw, spot);
    if (stands) {
        body->SetPosition(spot);
        body->SetRotation(0.0f, start->yaw, 0.0f);
    } else if (beside != nullptr) {
        beside->GetPosition(at);
        if (FreeSpotBeside(player, at, beside->rotation[1], spot)) {
            body->SetPosition(spot);
        }
    }
    body->ResetDAPosition();
    body->GetPosition(at);
    Say("players: player %d comes to the floor %s, at %.1f %.1f %.1f", player.number(), stands ? "at its start" : "beside who is there (no start)", at[0], at[1], at[2]);
}

// Whether the place has ground there, at the feet or a little below: the game's own look under a body that walks (gameutil.cpp MoveCheck), as
// wide as its feet, so one that stands past an edge has ground.
bool GroundAt(const float *at) {
    constexpr float               kEye = 12.0f, kDrop = 40.0f, kRound = 10.0f;
    const std::unique_ptr<CCPoly[]> polys(new CCPoly[256]);
    sceVu0FVECTOR                 from = {at[0], at[1] + kEye, at[2], 1.0f}, ground{};
    CCPoly                        found{};
    mgVu0FBOX                     box{};
    for (int axis = 0; axis < 3; ++axis) {
        box.min[axis] = at[axis] - (axis == 1 ? kDrop : kRound);
        box.max[axis] = at[axis] + (axis == 1 ? kEye : kRound);
    }
    box.min[3] = box.max[3] = 1.0f;
    const int count = g_place.scene->GetColPoly(polys.get(), box, 256);
    return count > 0 && GetFootPoly(from, kEye + kDrop, &found, ground, polys.get(), count, 1) != 0;
}

// The ground it went from may be gone as it comes back (another part of the town is read now: DCO2-NEW-coop-s10-part-given): it stands
// beside who is here then, as one who comes into a running place does. By the place's own ground, so alike on every copy.
// Whether it stays where it was.
static bool StandOnGround(PlayerNo player, const float *at, CCharacter2 *beside) {
    if (beside == nullptr || GroundAt(at)) {
        return true;
    }
    sceVu0FVECTOR here{}, spot{};
    beside->GetPosition(here);
    std::copy_n(here, 4, spot);
    FreeSpotBeside(player, here, beside->rotation[1], spot); // (none free: the spot itself, ground at least)
    BodyRow(player).object->SetPosition(spot);
    BodyRow(player).object->ResetDAPosition();
    Say("players: player %d's place has no ground now (%.1f %.1f %.1f): it stands beside who is here, at %.1f %.1f %.1f", player.number(), at[0], at[1], at[2], spot[0], spot[1], spot[2]);
    return false;
}

// Its own camera behind a player who came into the running place, by the game's own call as where a walk in ends (entrance.cpp Over): the place's start
// stood no camera for it, and it looked on from wherever it was last (DC1 DCO-202, DCO-205).
static void LooksAhead(PlayerNo player) {
    const CCharacter2 *const body = BodyRow(player).object;
    CameraBehind(player, body->position, body->rotation[1]);
}

// A player who went out of this place by a door comes back to it (StepOut): its body, its fields and its resources are here as it
// left them, so it stands again where it went in, turned about, as the game's own way out puts a player (mapjump.cpp
// ExitInteriorChara), and its battle view is the game's own rebuild for the person it plays. One who went by another door than the
// one behind this group now (s9-meet) stands inside this group's house, or, out of doors, where its own way out of that house is.
static bool JoinAtDoor(PlayerNo player) {
    Body                           &body = BodyRow(player);
    PlayerDoor                     &door = FloorRow(player).door;
    const std::optional<ResidentNo> resident = Resident();
    if (!body.loaded || body.object == nullptr || !resident) {
        return false;
    }
    const bool          floor = g_place.place == Place::kDungeon;
    const std::uint32_t inside = floor ? 0 : DoorBehind(); // (a floor's way in is no house's door)
    const unsigned char *const pos = swap::NamedValue(player, "OldPos"), *const turn = swap::NamedValue(player, "OldRot");
    if (!floor && door.inside != 0 && inside == 0 && pos != nullptr && turn != nullptr) {
        std::memcpy(door.at, pos, sizeof door.at);
        std::memcpy(door.turn, turn, sizeof door.turn);
    }
    if (inside != 0 && inside != door.inside) {
        TakeWayOut(player, resident->player());
    }
    const PlayerAway &said = SessionRow(player).away;
    int part = said.part != 0 ? PartsWord::From(said.part).own : static_cast<int>(said.last_part); // (its own part of the town, by its word: unchanged, it is not said again)
    swap::Enter(player, false);
    body.object->SetPosition(door.at);
    body.object->SetRotation(0.0f, mgAngleLimit(std::numbers::pi_v<float> + door.turn[1]), 0.0f);
    body.object->ResetDAPosition();
    if (floor) {
        StandAtFloorStart(player, BodyRow(resident->player()).object);
    } else if (inside == 0) {
        part = StandOnGround(player, door.at, BodyRow(resident->player()).object) ? part : 0;
        StandByDoor(player);
    }
    BattleParamater.SetChrNo(GetUserDataMan()->active_chr_no);
    swap::Leave(player, false);
    door = PlayerDoor{};
    AwayNoMore(player, resident);
    PartKept(player, inside == 0 ? part : 0);
    FloorRow(player).body = BodySlot::FromSlot(0);
    if (IsResident(player)) {
        swap::Handover(resident->player(), player);
    }
    if (inside != 0) {
        StandInside(player);
    }
    LooksAhead(player);
    Say("players: player %d is back in the place, at the door it %s", player.number(), inside != 0 ? "came in by" : floor ? "came to the floor by" : "went by");
    return true;
}

std::uint32_t DoorBehind() {
    const std::optional<ResidentNo> resident = Resident();
    const std::uint32_t             door = resident ? SessionRow(resident->player()).away.door : 0;
    const bool                      way = (door & kWayBehind) != 0;
    return g_place.place == Place::kTown ? (InInterior() != 0 && !way ? door : 0) : (way ? door : 0);
}

void StepOut(PlayerNo player, bool keeps_where, bool in_place) {
    Body &body = BodyRow(player);
    const PlayerAway was = SessionRow(player).away;
    const std::uint32_t last_part = !InPlace(player) ? was.last_part : CurrentPlace() == Place::kTown ? static_cast<std::uint32_t>(PartsWordOf(player).own) : 0;
    const PlayerAway now{.away = true, .map = keeps_where ? was.map : 0, .stands = keeps_where ? was.stands : 0, .number = was.number,
                         .floor = keeps_where ? was.floor : 0, .build = keeps_where ? was.build : 0, .house = keeps_where ? was.house : 0,
                         .villagers = keeps_where ? was.villagers : 0, .part = keeps_where ? was.part : 0, .last_part = last_part, .half = keeps_where ? was.half : 0,
                         .down = DownWordOf(player)}; // (its fall is its own wherever it is: its copy says it again only as it changes)
    if (!InPlace(player) || body.object == nullptr) {
        if (roster::In(player)) { // (in the group, its body still to come here: elsewhere now all the same, so no place of this group's
            SessionRow(player).away = now; // loads one, and its next In does)
            MenuParts(player);
            trade::Moved();
        }
        return;
    }
    TownLockGoes(player);    // (first, while its values are here: what holds its control ends without it)
    BuilderGoes(player);
    rod::Leaves(player); // (before what it wears is noted: its own weapon, not the rod)
    MenuParts(player);   // (after the rod: its weapon may be the menu's hand)
    keys::Moved(); // (what it found last is the world's, and both groups part with one list)
    PlayerDoor door{.out = true};
    body.object->GetPosition(door.at);
    body.object->GetRotation(door.turn);
    door.house = SearchMapNo(EditEvent.map_name);
    door.inside = DoorBehind();
    if (const CUserDataManager *user = GetUserDataMan(); user != nullptr) {
        body.from = WornNow(*user, body.chr);
        body.from.monster = MonsterIdOf(player, user);
    }
    LeaveBody(player);
    FloorRow(player).body.reset();
    FloorRow(player).door = door;
    SessionRow(player).away = now;
    if (!in_place) {
        swap::ModPlaceValuesOver(player); // (parted in place, it never left: its word of another place ends them then, sync-world PutOwn)
    }
    trade::Moved(); // (a question up between it and who stays, on both sides of the way)
    Say("players: player %d is out of the place (house %d), its body kept", player.number(), door.house);
}

// The fields of a further body that its row held so far, as its player comes to stand here.
static void FieldsOfBody(PlayerNo player) {
    Body   &body = BodyRow(player);
    CScene *scene = g_place.scene;
    swap::CopyLive(player); // each line from its own start or the place's (swap_set.cpp Comes); then the player's own body, hero and slot
    if (g_place.place == Place::kDungeon) {
        std::memcpy(swap::StagedCopy(player, &MainChara__2), &body.object, sizeof body.object);
        NewRidepodVoice(player);
    }
    const s32 slot = 0;
    std::memcpy(swap::StagedCopy(player, &scene->player_chara), &slot, sizeof slot);
    CUserDataManager *user = GetUserDataMan();
    const s16         chr = static_cast<s16>(body.chr);
    const s16         form = body.chr == USER_CHARA_MONSTER ? static_cast<s16>(body.from.monster) : loan::MonicaForm(); // (what it was loaded by, or left with; a hero's: PlaceBody)
    std::memcpy(swap::StagedCopy(player, &user->active_chr_no), &chr, sizeof chr);
    std::memcpy(swap::StagedCopy(player, &user->monster_id), &form, sizeof form);
    for (int i = 0; i < kParts; ++i) {
        std::memcpy(swap::StagedCopy(player, &scene->chara[i]), body.entries[i], sizeof(CSceneCharacter));
    }
    SwapHolds(body, reinterpret_cast<const CSceneCharacter *>(body.entries));
}

// Whether the player's body here is another character's than the player's now.
static bool BodyOutOfDate(PlayerNo player) {
    const std::optional<HeroId>    loaded = HeroId::FromChrNo(BodyRow(player).chr);
    const std::optional<Character> plays = roster::CharacterOf(player);
    return loaded && plays && roster::WhoseBody(player, *loaded) != *plays;
}

bool JoinPlace(PlayerNo player) {
    Body   &body = BodyRow(player);
    CScene *scene = g_place.scene;
    if (!InPlace(player) && body.loaded && BodyOutOfDate(player)) {
        ResetBody(player); // (it became another character elsewhere, and its group told this one so: loaded anew, LoadJoinersBody)
        FloorRow(player).door = PlayerDoor{}; // (the body kept behind a door too: it comes in as one with none here)
    }
    if (FloorRow(player).door.out && !InPlace(player) && roster::In(player)) {
        return JoinAtDoor(player);
    }
    if (InPlace(player) && SessionRow(player).away.away && roster::In(player)) {
        AwayNoMore(player, Resident()); // (in again where its body still stands: the place it said while apart is no more, nor a meeting's)
    }
    if (InPlace(player) || scene == nullptr || !(roster::In(player) || MeasuredForm(player)) || !swap::Has(&BattleParamater)) {
        return false;
    }
    const std::optional<ResidentNo> resident = Resident();
    if (!resident) { // the place's first member: the game's own body's player
        if (player != GameBodyPlayer()) {
            return false;
        }
        for (PlayerNo each : AllPlayers()) { // (one gone from here last, its entries still in the scene: they are this body's now)
            if (swap::InGlobals(each) && BodyRow(each).held_by == Body::Entries::kSwap) {
                BodyRow(each).held_by = Body::Entries::kNone;
            }
        }
        body.game_body = true;
        SwapHolds(body, &scene->chara[0]);
        for (int i = 0; i < kParts; ++i) {
            g_place.game_parts[static_cast<std::size_t>(i)] = static_cast<CActionChara *>(body.parts[i]);
        }
        g_place.game_arena = scene->chara[0].Resource().Producer();
        body.loaded = true;
        body.chr = GameHero().chr_no(); // (the person is the Roster's; the form the game's own)
        body.object = g_place.place == Place::kDungeon ? MainChara__2 : static_cast<CActionChara *>(scene->GetCharacter(scene->player_chara));
        if (const CUserDataManager *user = GetUserDataMan(); user != nullptr) {
            body.from = WornNow(*user, body.chr); // (the game loaded it from its own values)
        }
        swap::CopyLive(player);
        AwayNoMore(player, std::nullopt);
        FloorRow(player).body = BodySlot::FromSlot(0);
        PutAlias(player, scene->chara[0]);
        const std::optional<HolderNo> holder = swap::Holder();
        const bool                    badge = lead::OfBadge(GlobalsNow()); // (whoever held them: asked before they change hands)
        // (nobody held them, the session's first place: the game's own values become the player's, the bag the player's own record
        // in: swap::BindKept's resting player)
        swap::Handover(holder ? std::optional<PlayerNo>(holder->player()) : std::nullopt, player);
        if (CUserDataManager *user = GetUserDataMan(); !holder && user != nullptr) {
            // The battle view and its time statics are no part of the anchor's document: as nobody held them, they are this
            // copy's own leftovers (a joiner's from before the anchor, the host's from its load), so the game's own routines
            // build the player's anew from the shared world, as its constructor does, for the record's active hero or form, as
            // the game's SetActiveChrNo does (DCO2-NEW-coop-s7-continue-slot).
            BattleParamater.Initialize();
            BattleParamater.SetChrNo(user->active_chr_no);
        }
        if (CUserDataManager *user = GetUserDataMan(); user != nullptr && (badge || user->active_chr_no != body.chr)) {
            // (another held the globals as its body was loaded, and its own copy is from before: its fields say the body it has, alike on a
            // copy that arrived, where nobody held them)
            user->monster_id = static_cast<s16>(body.from.monster);
            BattleParamater.Initialize();
            user->SetActiveChrNo(body.chr);
        }
        Say("players: player %d joined the place as its game body, hero %d (%d fields)", player.number(), body.chr, swap::FieldCount());
        ReadBodyFilesAhead(g_place.place == Place::kTown); // (a player may join in this place: LoadJoinersBody)
        return true;
    }
    if (!body.loaded || (body.mid_place && !WorldInField()) || g_place.comes_in.Waits(player)) { // (a scene began since it loaded: no body comes into one)
        return false;
    }
    FieldsOfBody(player);
    // Beside the resident, each further member one more step along x (not on another's spot).
    int before = 0;
    for (PlayerNo each : AllPlayers()) {
        before += InPlace(each) ? 1 : 0;
    }
    CCharacter2  *beside = BodyRow(resident->player()).object;
    sceVu0FVECTOR pos{};
    if (beside != nullptr) {
        beside->GetPosition(pos);
        body.object->SetRotation(beside->rotation);
        if (!body.mid_place && g_place.place == Place::kTown && !g_arrival) { // (a jump's own mark stays: the others were stood by nobody)
            g_arrival = Arrival{std::array<float, 3>{pos[0], pos[1], pos[2]}};
        }
    }
    if (body.mid_place && beside != nullptr) {
        FreeSpotBeside(player, pos, beside->rotation[1], pos); // (none free: the spot itself, ground at least)
    } else {
        pos[0] += 30.0f * static_cast<float>(before); // (at the place's start the game then stands each where the place begins)
    }
    body.object->SetPosition(pos);
    const bool comes = SessionRow(player).away.away; // (from another place; one that dropped out here comes back beside the rest)
    if (g_place.place == Place::kDungeon && comes) {
        StandAtFloorStart(player, beside);
    }
    const bool inside = g_place.place == Place::kTown && DoorBehind() != 0;
    if (inside) {
        TakeWayOut(player, resident->player());
    }
    swap::Enter(player, false);
    BattleParamater.SetChrNo(body.chr); // the game's own rebuild of the battle view for this hero (census 5.2)
    swap::Leave(player, false);
    AwayNoMore(player, resident);
    FloorRow(player).body = BodySlot::FromSlot(0); // its passes see it in slot 0 (shape a)
    PutAlias(player, *reinterpret_cast<CSceneCharacter *>(body.entries[0]));
    if (IsResident(player)) {
        swap::Handover(resident->player(), player); // the player leads the place now (Resident: the lowest the story's)
    }
    if (inside) {
        StandInside(player);
    }
    if (g_place.place == Place::kDungeon && comes) {
        entrance::ComesIn(player);
    }
    if (body.mid_place || comes) { // (else the place starts, and the game stands its camera)
        LooksAhead(player);
    }
    Say("players: player %d joined the place as hero %d (%d fields)", player.number(), body.chr, swap::FieldCount());
    return true;
}

Place CurrentPlace() {
    return g_place.place;
}

lead::Globals GlobalsNow() {
    lead::Globals globals{.active = GameHero()};
    for (PlayerNo player : AllPlayers()) {
        globals.whose = swap::InGlobals(player) ? std::optional<PlayerNo>(player) : globals.whose;
    }
    return globals;
}

void TakeGlobals(const lead::Globals &globals) {
    if (globals.whose) {
        swap::Brought(*globals.whose);
    }
    if (CUserDataManager *user = GetUserDataMan(); user != nullptr) {
        user->active_chr_no = static_cast<s16>(globals.active.chr_no());
    }
}

namespace {
#include "coop/players/views_carried.ipp"
} // namespace

std::vector<unsigned char> PlayersValuesCarried() {
    std::vector<unsigned char> bytes = swap::ValuesCarried();
    bytes.append_range(ViewsCarried());
    return bytes;
}

bool PlayersValuesFit(const unsigned char *data, std::size_t size) {
    return size >= kViewsCarried && swap::ValuesFit(data, size - kViewsCarried) && ViewsFit(data + (size - kViewsCarried));
}

// The session's fields the game's own globals are (BindSessionFields) take their values here, before the place's start, as on the giver: what
// that start writes in one (InitTakePhoto's CameraTexb) it writes in the holder's on both. Then each player's battle view (views_carried.ipp).
bool TakePlayersValues(const unsigned char *data, std::size_t size) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || !PlayersValuesFit(data, size)) {
        Say("players: FAULT: the anchor's values of every player (%zu bytes) are not taken: %s", size, user == nullptr ? "no user data here" : "they are not this copy's");
        return false;
    }
    BindSessionFields();
    BattleParamater.Initialize();
    BattleParamater.SetChrNo(user->active_chr_no); // (its time statics are bound by this: taken with the rest)
    if (!swap::TakeValues(data, size - kViewsCarried)) { // (a line's size is known here first)
        return false;
    }
    TakeViews(data + (size - kViewsCarried));
    return true;
}

void StartPlayersSession() {
    roster::StartSession();
    swap::SessionStarts();
    g_place.place = Place::kNone; // (the place before it ended: a copy that comes back starts its session at its mode change)
    g_place.scene = nullptr;
    g_place.arena = nullptr;
}

// The place's members: players whose SHARED floor row holds a body (in this place at this tick). The leader, whose values
// the game's globals hold between passes, is the lowest member whose person is not lent (loan.hpp): what the game runs
// outside a pass (a scene the place starts, the story's scripts, the next place's own body) is the story's, and a lent person
// is not the story's (SD 122: every cutscene keeps the save's party), nor is a badge. With no member the story's the lowest. leaving: a member on its way out.
std::optional<PlayerNo> Leader(std::optional<PlayerNo> leaving) {
    return LeadOf([leaving](PlayerNo player) { return player != leaving && FloorRow(player).body.has_value(); });
}

std::optional<ResidentNo> Resident() {
    const std::optional<PlayerNo> leader = Leader(std::nullopt);
    return leader ? std::optional<ResidentNo>(ResidentNo(*leader)) : std::nullopt;
}

std::optional<PlayerNo> PlaysHere(unsigned persons) {
    const bool starts = !Resident(); // (a floor's opening asks before its first body joins: whoever is not in another place comes in)
    for (PlayerNo player : AllPlayers()) {
        const bool                  here = starts ? roster::In(player) && !SessionRow(player).away.away : InPlace(player);
        const std::optional<HeroId> hero = here ? roster::PersonOf(player) : std::nullopt;
        if (hero && (persons & (1u << hero->chr_no())) != 0) {
            return player;
        }
    }
    return std::nullopt;
}

void FollowLeader() {
    const std::optional<ResidentNo> resident = Resident();
    const std::optional<HolderNo>   holder = swap::Holder();
    if (!resident || !holder || !InPlace(holder->player()) || swap::Holds(resident->player())) {
        return;
    }
    Say("players: player %d leads the place now (lent %u): the globals go from player %d", resident->player().number(),
        loan::LentBits(), holder->player().number());
    swap::Handover(holder->player(), resident->player());
}

std::optional<PlayerNo> ResidentPlayer() {
    const std::optional<ResidentNo> resident = Resident();
    return resident ? std::optional<PlayerNo>(resident->player()) : std::nullopt;
}

bool IsResident(PlayerNo player) {
    const std::optional<ResidentNo> resident = Resident();
    return resident && resident->player() == player;
}

bool ResidentHolds() {
    const std::optional<ResidentNo> resident = Resident();
    return resident && swap::Holds(resident->player());
}

// The body's lines of the record registry. LeaveBody: a member leaves the place. What it held in the world goes as its own
// quit lets it go: its prims by the game's own delete, the globals to the next member when it held them, its alias. Nothing
// for a player with no body here. ResetBody: the player's body record to {} (its scene entries ended). What was loaded for it
// goes at the frame's end, whichever way the body went (GoneBodiesOut).
void LeaveBody(PlayerNo player) {
    keys::Moved(); // (before its row says gone: what it found last is the world's)
    if (!InPlace(player)) {
        MenuParts(player);
        return;
    }
    rod::Leaves(player); // (while its body and its values are here)
    entrance::GoesOut(player); // (its walk in too, whichever way it leaves)
    MenuParts(player);   // (one named gone by a drop may play on by itself, and its bag is told: StepOut)
    CallEventOff(player, "it has left"); // (its own event, a Spheda shot too, while its body is here: event_slot.hpp; DC1 DCO-885)
    StopRidepodVoice(player); // (while it still is in the place, and the globals hold whom they held)
    EndEffectsOf(player); // (a throw, a spell under way: hero_effects.hpp)
    PrimsEnter(player);
    ColPrimMan.Delete(0); // (the game's own: every prim of "the player", this player's while its prims are in)
    if (swap::Holds(player)) {
        const std::optional<PlayerNo> next = Leader(player);
        swap::Handover(player, next);
    }
    if (g_place.place == Place::kDungeon && g_place.scene != nullptr) {
        g_place.scene->chara[kAliasSlot + player.row()] = CSceneCharacter();
    }
}

// The player's six scene entries let go, each once, whoever holds them: the game, when they are in the scene (the globals hold this
// player's values: the place's end empties the scene, CScene::Initialize), else co-op, from the player's swap copies or, before it
// joined, this row's table. The game's own body is no other case: out of the scene, its entries are in its player's copies too.
// The line counts what lay in the scene as it was seen there (EntriesSeen), so entries let go by both, or by none, show.
static void EndEntries(PlayerNo player, Body &body) {
    if (body.held_by == Body::Entries::kNone) {
        return;
    }
    const bool scene = body.held_by == Body::Entries::kSwap && swap::InGlobals(player);
    const bool row = body.held_by == Body::Entries::kRow;
    const bool copies = !row && !scene && g_place.scene != nullptr;
    const int  seen = body.in_scene >= 0 ? body.in_scene : SeenInScene(body);
    int        ended = 0;
    for (int i = 0; i < kParts; ++i) {
        unsigned char *const at = row ? body.entries[i] : copies ? swap::StagedCopy(player, &g_place.scene->chara[i]) : nullptr;
        if (at != nullptr) {
            std::destroy_at(reinterpret_cast<CSceneCharacter *>(at));
            ::new (static_cast<void *>(at)) CSceneCharacter();
            ++ended;
        }
    }
    Say("players: scene entries of player %d: held %d, let go %d (the scene's %d, co-op's %d)", player.number(), kParts,
        ended + seen, seen, ended);
    body.held_by = Body::Entries::kNone;
}

void EntriesSeen() {
    for (PlayerNo player : AllPlayers()) {
        BodyRow(player).in_scene = SeenInScene(BodyRow(player));
    }
}

void ResetBody(PlayerNo player) {
    Body &body = BodyRow(player);
    EndEntries(player, body);
    if (body.room >= 0) {
        g_place.rooms[body.room].user = -1;
    }
    body = Body{};
}

bool InPlace(PlayerNo player) {
    return FloorRow(player).body.has_value();
}

bool EveryMemberHeld(PlayerNo asker) {
    if (!InPlace(asker) || LockstepInputsOn()) {
        return false; // (linked, no copy holds the world for a member: the world's hold is the frame's, HoldFrame)
    }
    for (PlayerNo player : AllPlayers()) {
        if (player != asker && InPlace(player)) {
            return false; // (unlinked, a member's own pause or menu holds the world only while it is alone in the place)
        }
    }
    return true;
}

void HoldFrame() {
    bool any = false;
    bool all = true;
    bool paused = false;
    for (PlayerNo player : AllPlayers()) {
        if (!InPlace(player)) {
            continue;
        }
        const PlayerHeld held = TickRow(player).held; // the frame's: what the member's input carries
        any = true;
        all = all && held.any();
        paused = paused || held.pause;
    }
    const bool hold = any && all;
    state::HoldWorld(hold, paused);
    if (hold || SaveScreenNow().step == SaveScreenStep::kOpen) {
        // the frame's asks (a menu's refresh, a save screen left) in each asker's pass: no step takes them at a held frame, nor while an event's menu is open
        RunWorldAsks(false);
    }
}

bool WorldHeld() {
    return state::WorldHeld();
}

std::vector<SummedField> SummedFields() {
    return state::AllFieldSums();
}

CActionChara *BodyOf(PlayerNo player) {
    return InPlace(player) ? BodyRow(player).object : nullptr;
}

// The place's map as the game's menu takes it for the place's name (MenuMainKey's start: the scene's map, and in Palm Brinks
// the part of it the scene is in).
std::optional<PlayerPlace> WhereIs(PlayerNo player) {
    if (!roster::In(player) || g_place.place == Place::kNone || g_place.scene == nullptr) {
        return std::nullopt;
    }
    if (const PlayerAway &away = SessionRow(player).away; away.away) {
        std::optional<PlayerPlace> place = PlaceOfWord(away.map);
        if (place && place->kind == Place::kTown && place->map_no == kTownOfParts && IsTownPart(PartsWord::From(away.part).own)) {
            place->part = PartsWord::From(away.part).own;
        }
        return place;
    }
    const int main = g_place.scene->GetNowMapNo();
    if (g_place.place != Place::kTown) {
        return PlayerPlace{g_place.place, main};
    }
    // (the scene's own number of it stays from the town before: MapJump sets this one alone back; outdoors each player's own part)
    const int sub = InInterior() != 0 ? GetSubMapNo() : OwnPart(player);
    return PlayerPlace{g_place.place, TownMap(main, sub, InInterior() != 0), main == kTownOfParts && IsTownPart(sub) ? sub : 0};
}

std::uint32_t PlaceWord(const std::optional<PlayerPlace> &place) {
    return place && place->kind != Place::kNone && place->map_no >= 0 && place->map_no < 0xFFFF
               ? static_cast<std::uint32_t>(place->kind) << 16 | static_cast<std::uint32_t>(place->map_no + 1)
               : 0;
}

PlaceKey TownKeyAhead(int map_no, int interior_no) {
    const int main = map_no >= 0 ? map_no : GetMainMapNo();
    if (interior_no < 0) {
        return PlaceKey{PlaceWord(PlayerPlace{Place::kTown, TownMap(main, -1, false)}), 0, 0};
    }
    const std::optional<ResidentNo> resident = Resident();
    const std::uint32_t             door = resident ? SessionRow(resident->player()).away.door : 0;
    return PlaceKey{PlaceWord(PlayerPlace{Place::kTown, TownMap(main, interior_no, true)}), (door & kWayBehind) != 0 ? 0 : door, 0};
}

bool HouseOfTown(const PlaceKey &house, const PlaceKey &town) {
    const std::optional<PlayerPlace> in = PlaceOfWord(house.map), of = PlaceOfWord(town.map);
    if (!in || !of || in->kind != Place::kTown || of->kind != Place::kTown || house.floor != 0 || town.floor != 0 || house.door == 0 || town.door != 0) {
        return false;
    }
    return in->map_no == of->map_no || (of->map_no >= kTownOfParts && of->map_no <= kLastPart && GetMapType(in->map_no) == MAP_TYPE_INTERIOR);
}

std::optional<PlayerPlace> PlaceOfWord(std::uint32_t word) {
    const std::uint32_t kind = word >> 16, map = word & 0xFFFF;
    if (map == 0 || kind == 0 || kind > static_cast<std::uint32_t>(Place::kTown)) {
        return std::nullopt;
    }
    return PlayerPlace{static_cast<Place>(kind), static_cast<int>(map) - 1};
}

CScene *PlaceScene() {
    return g_place.scene;
}

int BodyChrOf(PlayerNo player) {
    return InPlace(player) ? BodyRow(player).chr : -1;
}

namespace {

// The game's own load of a hero's sounds (MenuCharaSoundLoad, read whole, then MenuCharaSoundEnter without emptying the port)
// for one member's body, into the member's bank room: the menu's part workspaces (MorattaStack) and, for a monster form, the
// monster's number are the body's while it runs. Its bank goes into the port beside the others. A port holds 16 and gives
// none back till it is emptied, so a player who comes back as the hero its room's bank is of takes that one, as the game does
// for a robot it left (menusys.cpp:6275: no file, MenuCharaSoundEnter, the bank kept).
void LoadBank(PlayerNo player, Body &body) {
    BankRoom         &room = BankRoomOf(body);
    CUserDataManager *user = GetUserDataMan();
    if (!room.ready || user == nullptr || body.object == nullptr || body.chr < 0) {
        Say("players: bank: player %d's bank not loaded (room %d)", player.number(), room.ready ? 1 : 0);
        return;
    }
    const int bank_of = body.chr == USER_CHARA_MONSTER ? body.from.monster : -1; // (a monster form's bank is its monster's: the one the body was
                                                                                // loaded by, for the player's own number comes as it joins, after this)
    if (room.bank != -1 && room.chr == body.chr && room.monster == bank_of) {
        CharaSndBuffer = nullptr;
        body.object->sound_info.se_bank = room.bank;
        MenuCharaSoundEnter(g_place.scene, body.object, 0);
        Say("players: bank: player %d hero %d has its bank %08x still", player.number(), body.chr, static_cast<unsigned>(room.bank));
        return;
    }
    for (mgCMemory &stack : room.stacks) {
        stack.stClearUsed();
        stack.stSetLocked(false);
    }
    mgCMemory *const workspaces = MorattaStack;
    const int        monster = user->monster_id;
    user->monster_id = static_cast<s16>(body.from.monster);
    MorattaStack = room.stacks;
    MenuCharaSoundLoad(&room.stacks[0], body.chr, 0);
    MenuCharaSoundEnter(g_place.scene, body.object, 0);
    MorattaStack = workspaces;
    user->monster_id = monster;
    room.chr = body.chr;
    room.monster = bank_of;
    room.bank = body.object->sound_info.se_bank;
    int used = 0;
    for (mgCMemory &stack : room.stacks) {
        used = std::max(used, stack.stGetUsed());
    }
    Say("players: bank: player %d hero %d bank %08x (%d of %d quadwords), monster %d", player.number(), body.chr,
        static_cast<unsigned>(body.object->sound_info.se_bank), used, kBankQuadwords, bank_of);
}

// The game emptied the character sound port and loaded one body's bank (loaded's): every other member's bank is gone, and is
// loaded again beside it.
void KeepBanks(const CActionChara *loaded) {
    if (!SessionOpen() || g_place.scene == nullptr || loaded == nullptr) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        Body &body = BodyRow(player);
        if (!InPlace(player) || !body.loaded || body.object == nullptr || body.object == loaded || PassingPlayer() == player) {
            continue; // (the passing player's: the bank the game just loaded is its own)
        }
        LoadBank(player, body);
    }
}

} // namespace

#include "coop/players/menu_aside.ipp"

bool MayChangeHero(PlayerNo player, HeroId to) {
    if (HasEvent(player)) {
        return false; // (as the game refuses it in an event)
    }
    const bool inside = PassingPlayer() == player; // (asked in the player's own pass: its values are in; an act's run, acts.cpp)
    if (!inside && !BeginOwnPass(player)) {
        return !InPlace(player); // (a player in another place: its own place's copy runs its change; groups, stage 8)
    }
    CUserDataManager *user = GetUserDataMan();
    const bool        may = user != nullptr && (user->CheckQuickChange(to.chr_no(), nullptr) & QUICK_CHANGE_STATE_ENABLED) != 0;
    if (!inside) {
        EndOwnPass();
    }
    return may;
}

namespace {

constexpr int kChangeKeyFrames = 600; // menu frames a change may take before it is given up (the game's own finishes in one)

// The game's own hero change for one member, its actor in: the request block's own change lines for the hero, then the
// loop's own menu-open block, the menu's keys until it says done, and the loop's own menu-close block. The body's record
// and alias follow what the game loaded.
// One who fishes stops first, by the game's own way out in its pass (DC1 DCO-02: each fishes for itself): the game refuses its own quick
// change there, but a yes to another's ask comes at any time, and the fishing went on with the hero it was begun with gone.
bool ChangeHero(PlayerNo player, HeroId to, const HeroChange &game) {
    rod::StopFishing(player);
    MenuAside aside(player); // (the game has one menu: this copy's own open one makes room)
    if (!BeginOwnPass(player)) {
        return false;
    }
    aside.PassBegan();
    const bool floor = g_place.place == Place::kDungeon;
    const int  rate = mgFrameRate;
    const auto start = std::chrono::steady_clock::now();
    const int  textures = mgTexManager.texture_num;
    game.request(to.chr_no());
    game.open();
    const int opened = mgTexManager.texture_num;
    int done = 0, frames = 0;
    for (; done == 0 && frames < kChangeKeyFrames; ++frames) {
        done = game.key();
    }
    game.close();
    mgFrameRate = rate; // (the menu's close sets the game's literal; the world's rate is the place's)
    CUserDataManager *user = GetUserDataMan();
    Body             &body = BodyRow(player);
    body.chr = user != nullptr ? user->active_chr_no : body.chr;
    // (the floor's body is slot 0 in its pass; the town's is player_chara's: each further member's 0, the game body's the game's)
    body.object = static_cast<CActionChara *>(g_place.scene->GetCharacter(floor ? 0 : g_place.scene->player_chara));
    if (user != nullptr) {
        body.from = WornNow(*user, body.chr); // (one behind a door is told by its record: BodyNow)
    }
    PutAlias(player, g_place.scene->chara[0]);
    aside.PassEnds();
    EndOwnPass();
    Say("players: trade: player %d changed to hero %d (asked %d, %d menu frames, done %d, %.1f ms, textures %d, %d open, %d after)", player.number(), body.chr,
        to.chr_no(), frames, done, MsSince(start), textures, opened, mgTexManager.texture_num);
    return done != 0 && body.chr == to.chr_no();
}

// A player takes over another's character in a trade: a badge's form comes with it, the player's own number, which the change loads by.
// A hero's number is Monica's own form again, whichever badge the player was.
bool ChangeCharacter(PlayerNo player, Character to, bool was_badge, s16 monica, const HeroChange &game) {
    if (const std::optional<int> badge = to.badge(); (badge || was_badge) && BeginOwnPass(player)) {
        if (CUserDataManager *user = GetUserDataMan(); user != nullptr) {
            user->monster_id = badge ? static_cast<s16>(BadgeForm(*user, *badge)) : monica;
        }
        EndOwnPass();
    }
    return ChangeHero(player, to.OwnBody(), game);
}

// A body here whose player is out of the place (gone by a door, or never here) is in it while a load or a change of it runs, and no
// longer: the game's own ways of both know a body in the place alone. True: its row held its entries (Body::Entries), so it does again.
bool InWhile(PlayerNo player) {
    const bool row = BodyRow(player).held_by == Body::Entries::kRow;
    if (row) {
        FieldsOfBody(player);
    }
    FloorRow(player).body = BodySlot::FromSlot(0);
    FollowLeader();
    return row;
}

void OutAgain(PlayerNo player, bool row) {
    Body &body = BodyRow(player);
    if (swap::Holds(player)) {
        swap::Handover(player, Leader(player));
    }
    FloorRow(player).body.reset();
    if (g_place.place == Place::kDungeon) {
        g_place.scene->chara[kAliasSlot + player.row()] = CSceneCharacter(); // (the change put it: nothing of the floor sees one who is out)
    }
    if (row) {
        for (int i = 0; i < kParts; ++i) {
            std::memcpy(body.entries[i], swap::StagedCopy(player, &g_place.scene->chara[i]), sizeof(CSceneCharacter));
        }
        body.held_by = Body::Entries::kRow;
    }
}

// One of a trade's two who is out of this place by a door has its body kept here (StepOut): it changes as the other's does, in the same
// order on every copy, so a meeting finds the two bodies alike on both sides of the door. Any other body of a player out of the place
// goes: loaded anew as it comes in (LoadJoinersBody).
std::array<bool, kMaxPlayers> BehindDoorsIn(const trade::Due &due) {
    std::array<bool, kMaxPlayers> in{};
    for (const PlayerNo player : {due.first, due.second}) {
        if (InPlace(player) || !BodyRow(player).loaded || !roster::In(player)) { // (one named gone: its body goes as it is back, JoinPlace)
            continue;
        }
        if (!FloorRow(player).door.out) {
            ResetBody(player);
            continue;
        }
        InWhile(player);
        in[static_cast<std::size_t>(player.row())] = true;
    }
    return in;
}

void BehindDoorsOut(const std::array<bool, kMaxPlayers> &in) {
    for (PlayerNo player : AllPlayers()) {
        if (in[static_cast<std::size_t>(player.row())]) {
            OutAgain(player, false);
        }
    }
}

} // namespace

// The game's own body's storage: as the place's first menu open handed it, or as the game's place start loads into it.
static MenuStorage GameStorage() {
    if (const auto &held = g_place.game_storage; held.held) {
        return MenuStorage{held.buffer, held.stacks, held.texb};
    }
    return g_place.place == Place::kDungeon ? MenuStorage{&BuffCharacter, BaseCharacter, kDngGameTexb} : MenuStorage{g_place.scene->GetStack(0), CharaBufs, kTownGameTexb};
}

// A model finds its pictures by their names, in any block and the oldest first, and one hero's have one set of names: of two who trade, the first
// to change loads while the other still is that hero, and took that body's pictures, which go as the other changes. So while a body loads, and in
// its player's pass, no look by name finds a picture of another body, whoever's it is or was (DC1 coop_faces.cpp FindSlot: the body's own block).
bool AnotherBodysBlock(int block) {
    const std::optional<PlayerNo> player = PassingPlayer();
    if (g_place.scene == nullptr || (!g_loads_block && !player)) {
        return false;
    }
    std::optional<int> own = g_loads_block;
    if (!own) {
        const std::optional<MenuStorage> storage = BodyStorage(*player);
        own = storage ? std::optional<int>(storage->texb) : std::nullopt;
    }
    if (!own || block == *own) {
        return false;
    }
    return block == GameStorage().texb || std::ranges::any_of(g_place.rooms, [block](const Room &room) { return room.ready && room.texb == block; });
}

namespace {

// What was loaded for a body nobody has any more goes, by the game's own calls before it loads another there (character setup:
// PrepareUnitReload, the texture block, GetCharaMemAllocPtr's resets): the storage is then as one never used. The six objects stay, the
// place's own, with no model. A room alone can be named here, never the game's own body's storage: the game lends the rest of that one's first
// stack to whoever fishes in a town (editloop.cpp:1360 FishingBuff), and a stack with no memory there ends the program.
void EmptyRoom(Room &room) {
    CScene *scene = g_place.scene;
    room.trail.stSetBuffer(nullptr, 0); // (its bytes are a workspace's of the room's)
    room.trail.stReset();
    alignas(16) unsigned char aside[kParts][sizeof(CSceneCharacter)];
    for (int i = 0; i < kParts; ++i) {
        std::memcpy(aside[i], static_cast<void *>(&scene->chara[i]), sizeof(CSceneCharacter));
        ::new (static_cast<void *>(&scene->chara[i])) CSceneCharacter();
        if (room.parts[i] != nullptr) {
            scene->AssignChara(i, dc2::scene::CharacterResource::FromArena(*g_place.arena, *static_cast<CActionChara *>(room.parts[i])));
        }
    }
    dc2::character::PrepareUnitReload(*scene);
    for (int i = 0; i < kParts; ++i) {
        std::destroy_at(&scene->chara[i]);
        std::memcpy(static_cast<void *>(&scene->chara[i]), aside[i], sizeof(CSceneCharacter));
    }
    mgTexManager.DeleteBlock(room.texb);
    room.buffer.stReset();
    for (int i = 0; i < kStacks; ++i) {
        room.stacks[i].stSetBuffer(nullptr, 0);
        room.stacks[i].stReset();
    }
    room.used = false;
}

} // namespace

void GoneBodiesOut() {
    if (g_place.scene == nullptr || g_place.arena == nullptr || InPass() || Measure() != nullptr || !WorldInField()) { // (a scene may hold on to a body's parts: after it)
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    for (Room &room : g_place.rooms) {
        if (!room.ready || !room.used || room.user >= 0) {
            continue;
        }
        EmptyRoom(room);
        Say("players: room %d emptied: nobody's body is in it (%.1f ms)", static_cast<int>(&room - g_place.rooms), MsSince(start));
    }
}

#include "coop/players/body_as_giver.ipp"
#include "coop/players/body_build.ipp"
#include "coop/players/scene_hero.ipp"
#include "coop/players/worn.ipp"
#include "coop/players/trade_bodies.ipp"

static bool ChangeWaits(PlayerNo player) {
    return HoldsChange(player) != nullptr;
}

bool ChangeRunsNow() {
    return trade::DueToRun(&ChangeWaits) || trade::ChangeToRun(&ChangeWaits);
}

std::vector<PlayerNo> RunDueTrade(const HeroChange &game) {
    std::vector<PlayerNo> changed;
    if (InPass() || g_place.scene == nullptr || (!ChangeRunsNow() && !HeroBackDue())) {
        return changed;
    }
    if (!WorldInField()) {
        return changed; // the world is not in its field (a scene): the change waits for it
    }
    HeroesBack(game); // (a scene's hero first: a trade then finds each as the Roster has them)
    while (const std::optional<trade::Change> change = trade::ChangeToRun(&ChangeWaits)) { // each player's own change, the lowest first
        const Character now = roster::WhoseBody(change->player, change->to);
        const bool      floors = seal::GivesKept(now); // (the floor's rule, before the body changes)
        if (!roster::CharacterFree(now, change->player) && !floors) { // (another's since the pick: no body changes that the Roster refuses)
            trade::ChangeRefused(change->player);
            if (roster::CharacterOf(change->player) && !roster::PersonOf(change->player) && BeginOwnPass(change->player)) {
                if (CUserDataManager *user = GetUserDataMan(); user != nullptr) {
                    user->monster_id = MonsterToLoad(change->player, *user); // (it stays the monster it is)
                }
                EndOwnPass();
            }
            Say("players: trade: player %d's change to hero %d refused: it is another's now", change->player.number(), now.number());
            continue;
        }
        const Changes built = ChangeInSteps(change->player, change->to);
        if (built == Changes::kUnderWay) {
            return changed; // (the rest wait for it, some steps)
        }
        trade::ChangeRan(change->player);
        if (built == Changes::kOver) {
            continue;
        }
        if (built == Changes::kInOneFrame && !ChangeHero(change->player, change->to, game)) {
            continue;
        }
        changed.push_back(change->player);
        if (roster::CharacterOf(change->player) != now) { // a lone player's other hero: the Roster follows
            const roster::Refusal refusal = trade::Becomes(change->player, now, floors); // (told to the groups elsewhere)
            Say("players: trade: player %d plays hero %d now (refusal %d)", change->player.number(), now.number(),
                static_cast<int>(refusal));
            FollowLeader(); // (the story's person may have left the one who led for another's, as after a trade)
        }
    }
    const std::optional<trade::Due> due = trade::DueToRun(&ChangeWaits);
    if (!due) {
        return changed;
    }
    const std::optional<Character> first = roster::CharacterAnywhere(due->first), second = roster::CharacterAnywhere(due->second);
    if (!first || !second) {
        trade::Ran();
        return changed;
    }
    const s16                           monica = loan::MonicaForm(); // (while her player before is still her)
    const std::array<bool, kMaxPlayers> behind = BehindDoorsIn(*due);
    const roster::Refusal               refusal = roster::Apply(roster::Trade{due->first, due->second});
    trade::Ran();
    Say("players: trade: players %d and %d trade heroes %d and %d (refusal %d)", due->first.number(), due->second.number(),
        first->number(), second->number(), static_cast<int>(refusal));
    FollowLeader(); // (the persons changed players: a lent one's player gives the lead to the story's person's, before a pass asks who leads)
    if (BodiesTrade(due->first, *first, due->second, *second)) { // (both stand here as what they are: no body is built)
        return {due->first, due->second};
    }
    if (roster::In(due->first)) { // (one named gone since the yes has no body here to change: the Roster's row alone)
        ChangeCharacter(due->first, *second, first->badge().has_value(), monica, game);
        changed.push_back(due->first);
    }
    if (roster::In(due->second)) {
        ChangeCharacter(due->second, *first, second->badge().has_value(), monica, game);
        changed.push_back(due->second);
    }
    BehindDoorsOut(behind);
    FollowLeader(); // (one behind a door is out again)
    return changed;
}

} // namespace coop

using namespace coop;

int CoopSeamLoadStops() {
    return g_building && StepLoad::Runs() && steps::StopsBefore(g_building->file++) && !StepLoad::Stop() ? 1 : 0;
}

void CoopSeamActorStatic(void *address, int size, const char *name) {
    swap::NoteFirst(address, size, name); // (in a session or not: what a player alone built before it hosted is no start value)
    if (SessionOpen() && !swap::Has(address)) {
        swap::BindByLine(address, size, name); // (its kind and place are its line's, swap_set.cpp)
    }
}

void CoopSeamActorAddress(void *address, int size, const char *name) {
    if (SessionOpen() && !swap::Has(address)) {
        swap::BindByLine(address, size, name);
    }
}

namespace {
// A door's arrival runs for every member: a place with members, its resident's values in the globals, outside any pass (the
// door's routines run from the town loop's event answer, outside the passes; inside one, the passing member's alone).
bool ArrivalEachBody() {
    return !InPass() && Resident() && ResidentHolds();
}

void ArrivalPasses(void (*place)(CScene *), CScene *scene) {
    int placed = 0;
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            place(scene); // the game's own, with the member's body in (its scene slot 0, player_chara, its OldPos and OldRot)
            placed += player ? 1 : 0;
        },
        [](PlayerNo) { return true; }, false);
    g_arrival.reset(); // (the game has stood each of them itself)
    Say("players: a door's arrival placed %d members", placed);
}

// Whoever else is in the place stands beside its first player: at the free spot nearest to that one, turned as that one is.
// stay: who stands on such a spot already keeps it.
void StandRestBeside(CCharacter2 *first, bool stay = false) {
    sceVu0FVECTOR at{};
    first->GetPosition(at);
    for (PlayerNo player : AllPlayers()) {
        CCharacter2 *const body = InPlace(player) && !IsResident(player) ? BodyOf(player) : nullptr;
        if (body == nullptr) {
            continue;
        }
        sceVu0FVECTOR spot{};
        sceVu0FVECTOR was{};
        body->GetPosition(was);
        std::copy_n(stay ? was : at, 4, spot);
        if (!SpotBeside(player, at, first->rotation[1], spot, 0.0f, 40.0f, stay)) {
            std::copy_n(at, 4, spot); // (none free: the spot itself, ground at least)
        } else if (stay && std::equal(was, was + 3, spot)) {
            continue;
        }
        body->SetPosition(spot);
        body->SetRotation(first->rotation);
        body->ResetDAPosition();
    }
}
} // namespace

namespace coop {

void ResetArrival() {
    g_arrival.reset();
}

void ArrivalBegins() {
    g_arrival.reset();
    if (Resident()) { // (bodies stand from the place before; at a place's start there are none, and JoinPlace says where it stood them)
        g_arrival.emplace();
    }
}

void DoorArrives() {
    if (g_place.place != Place::kTown || g_arrival || InPass()) { // (a map jump's: ArrivalStep)
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        if (InPlace(player) && !IsResident(player) && BodyRow(player).object != nullptr) {
            StandByDoor(player);
        }
    }
}

// A town's arrival event moves the body of "the player" alone, after everyone was stood beside it (JoinPlace) or with the others still where they
// stood in the place before (a map jump, editloop.cpp TownMenuMove): it is over, so the others go where the first one is now (DC1
// coop_town.cpp SeatPlaceRound, at its load too). Not before: a scene shows whom the game shows, where it has them.
void ArrivalStep() {
    if (!g_arrival || !PlaceFree()) {
        return;
    }
    const Arrival                   arrival = *std::exchange(g_arrival, std::nullopt);
    const std::optional<ResidentNo> resident = Resident();
    CCharacter2 *const              first = resident ? BodyOf(resident->player()) : nullptr;
    if (first == nullptr) {
        return;
    }
    constexpr float kMoved = 24.0f; // (nearer: the others stand beside it still)
    sceVu0FVECTOR   at{};
    first->GetPosition(at);
    if (arrival.from && std::hypot(at[0] - (*arrival.from)[0], at[1] - (*arrival.from)[1], at[2] - (*arrival.from)[2]) < kMoved) {
        StandRestBeside(first, true); // (JoinPlace put them 30 along x from it, whatever is there: a wall, no ground, the way out)
        return;
    }
    StandRestBeside(first);
    Say("players: the place's arrival is over: the others stand beside player %d at %.1f %.1f %.1f", resident->player().number(), at[0], at[1], at[2]);
}

} // namespace coop

void CoopSeamFishingRead(const int *loop, const int *mode, const int *moves, int *fish_read, const int *bait, const int *baits, FISH_DATA *fish,
                         std::span<unsigned char> (*into)()) {
    g_fishing_words = {loop, mode, moves, bait, baits, fish_read, fish, into};
}

void CoopSeamEachBody(void (*place)(CScene *), CScene *scene) {
    if (!ArrivalEachBody()) {
        place(scene);
        return;
    }
    ArrivalPasses(place, scene);
}

int CoopSeamEachBodyFirst(void (*place)(CScene *), CScene *scene) {
    if (!ArrivalEachBody()) {
        return 0;
    }
    ArrivalPasses(place, scene);
    return 1;
}

// The game put its own player (the resident: its values are in the globals between steps) and this copy's camera at a loaded town autosave's
// spot, on every copy after the same frame: whoever else is in the place stands beside it, as at the place's start, not left where that was.
void CoopSeamKeptSpotTaken() {
    StandBesideFirst("the save's kept spot");
}

void coop::StandBesideFirst(const char *what) {
    const std::optional<ResidentNo> resident = Resident();
    CCharacter2 *const              first = resident && !InPass() && ResidentHolds() ? BodyOf(resident->player()) : nullptr;
    if (first == nullptr) {
        return; // (the plain game)
    }
    g_arrival.reset(); // (it is stood by here)
    StandRestBeside(first);
    for (PlayerNo player : AllPlayers()) {
        if (const CCharacter2 *body = InPlace(player) ? BodyOf(player) : nullptr; body != nullptr) {
            sceVu0FVECTOR stands{};
            BodyOf(player)->GetPosition(stands);
            Say("players: %s: player %d at %.1f %.1f %.1f", what, player.number(), stands[0], stands[1], stands[2]);
        }
    }
}

mgCMemory *CoopSeamSceneHeroBuffer(mgCMemory *game) { // (the load begins: whether it succeeds or not, the body is no more what it was)
    const std::optional<MenuStorage> own = SwitchedStorage();
    if (const std::optional<PlayerNo> player = SwitchedPlayer(); own && player && GetUserDataMan() != nullptr) {
        BodyRow(*player).chr = GetUserDataMan()->active_chr_no;
        FloorRow(*player).scene_hero = true;
        g_loads_block = own->texb; // (till it is loaded; one that fails says nothing: till the frame's end, ComersLook)
    }
    return own ? own->buffer : game;
}

mgCMemory *CoopSeamSceneHeroStacks(mgCMemory *game) {
    const std::optional<MenuStorage> own = SwitchedStorage();
    return own ? own->stacks : game;
}

int CoopSeamSceneHeroBlock(int game) {
    const std::optional<MenuStorage> own = SwitchedStorage();
    return own ? own->texb : game;
}

void CoopSeamSceneHeroLoaded(CActionChara *chara) {
    g_loads_block.reset();
    const std::optional<PlayerNo> player = SwitchedPlayer();
    const CUserDataManager *const user = GetUserDataMan();
    if (!player || user == nullptr) {
        return;
    }
    Body &body = BodyRow(*player);
    body.object = chara;
    body.from = WornNow(*user, body.chr);
    CoopSeamCharaPortOpened(chara, 1);
    Say("players: scene: its script puts hero %d into player %d's body", body.chr, player->number());
}

int CoopSeamMenuBodyByStep() {
    return MenuBodyByStep() ? 1 : 0;
}

void CoopSeamMenuWorldBody(signed char *into_world) {
    if (MenuBodyByStep()) {
        *into_world = 0;
    }
}

void CoopSeamMenuWorldBodyOver(unsigned char *sound, short *body) {
    if (MenuBodyByStep()) {
        *sound = 0;
        *body = 0;
    }
}

mgCMemory *CoopSeamTrailStack(mgCMemory *game) {
    const std::optional<PlayerNo> player = PassingPlayer();
    if (!player || !InPlace(*player)) { // the plain game, or a menu that is nobody's pass
        return game;
    }
    const Body &body = BodyRow(*player);
    return body.game_body || body.room < 0 ? game : &g_place.rooms[body.room].trail;
}

// Where the member's body lies: the room it was loaded in, or the game's own storage for the game's own body, as the game's place
// start loaded it there (dng_main.cpp:635, editloop.cpp:859).
std::optional<MenuStorage> coop::BodyStorage(PlayerNo player) {
    if (const std::optional<MenuStorage> held = BodyMenuStorage(player)) {
        return held;
    }
    return InPlace(player) && g_place.scene != nullptr ? std::optional<MenuStorage>(GameStorage()) : std::nullopt;
}

std::optional<MenuStorage> coop::BodyMenuStorage(PlayerNo player) {
    if (!InPlace(player)) {
        return std::nullopt;
    }
    const auto &game = g_place.game_storage;
    const Body &body = BodyRow(player);
    if (body.game_body || body.room < 0) {
        return game.held ? std::optional<MenuStorage>(MenuStorage{game.buffer, game.stacks, game.texb}) : std::nullopt;
    }
    Room &room = g_place.rooms[body.room];
    return MenuStorage{&room.buffer, room.stacks, room.texb};
}

void coop::MenuBodyStorage(MENU_INIT_ARG *arg) {
    const std::optional<PlayerNo> player = PassingPlayer();
    if (arg == nullptr || !player || !InPlace(*player)) { // the plain game, or a menu that is nobody's pass
        return;
    }
    auto &game = g_place.game_storage;
    if (!game.held) {
        game = {true, arg->chara_stack, arg->base_chara_stack, arg->chara_tex_block};
    }
    if (const std::optional<MenuStorage> own = BodyMenuStorage(*player)) {
        arg->chara_stack = own->buffer;
        arg->base_chara_stack = own->stacks;
        arg->chara_tex_block = own->texb;
    }
}

std::optional<MenuStorage> coop::GameMenuStorage() {
    const auto &game = g_place.game_storage;
    return game.held ? std::optional<MenuStorage>(MenuStorage{game.buffer, game.stacks, game.texb}) : std::nullopt;
}

void coop::KeepGameMenuStorage(const std::optional<MenuStorage> &kept) {
    g_place.game_storage = {};
    if (kept) {
        g_place.game_storage = {true, kept->buffer, kept->stacks, kept->texb};
    }
}

void CoopSeamDngBody() {
    if (SessionOpen()) {
        FlightsLandHere();
        PlaceBody();
    }
}

void CoopSeamDngReady() {
    NewPlace(Place::kDungeon, DngMainScene, MainBuffer__2);
    fisher::RoomsReserved(MainBuffer__2); // (a session open or not, before the bodies': as a town's)
    if (!SessionOpen()) {
        return;
    }
    BindPlaceFields(DngMainScene);
    ReserveRooms(0, kDngTexFirst, kDngTexLast, true);
    LoadBodies(std::span<u8>(reinterpret_cast<u8 *>(BuffReadData), static_cast<std::size_t>(260000) * sizeof(u_long128)), DngUserData, 0);
    for (PlayerNo player : AllPlayers()) {
        Body &body = BodyRow(player);
        if (body.loaded && !body.game_body) {
            body.object->effect_man = MainChara__2->effect_man;
        }
    }
    // LoadDungeonMain emptied the character sound port and loaded the game body's bank: each other body's beside it.
    for (PlayerNo player : AllPlayers()) {
        Body &body = BodyRow(player);
        if (body.loaded && !body.game_body) {
            LoadBank(player, body);
        }
    }
}

void CoopSeamCharaPortOpened(CActionChara *chara, int open_port) {
    if (open_port != 0) {
        for (BankRoom &room : g_place.banks) {
            room.bank = -1; // (the port is empty: no room's bank is in it)
        }
        KeepBanks(chara);
    }
}

void CoopSeamTownReady(CScene *scene, mgCMemory *arena, int step) {
    if (step == 0) {
        if (SessionOpen()) {
            FlightsLandHere(); // (before the new place: who stood in the last one is known till then)
        }
        NewPlace(Place::kTown, scene, arena);
        RoomsReserved(arena); // (a session open or not: before the bodies', so alike)
        fisher::RoomsReserved(arena);
        if (SessionOpen()) {
            PlaceBody(); // (the town reads the active body next: editloop.cpp:858)
            BindPlaceFields(scene);
            ReserveRooms(CHARA_MEM_STACK_NUM * 4, kTownTexFirst, kTownTexLast, false);
        }
        return;
    }
    if (SessionOpen()) {
        LoadBodies(ReadBufferBytes(), GetUserDataMan(), 1);
    }
}
