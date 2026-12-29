// body_build.ipp: a player's body built over several steps in a room nobody has, beside the one that stands (part of bodies.cpp, included in place).
// Jep, 2026-12-29. A whole hero built in one frame is 17 to 22 ms of work beside the world's 7 to 10, where 20 to 21 fit under the 50 ms bar
// (DCO2-NEW-coop-s12-weapon-switch-flat): no one kind of that work is enough to leave out, so the load is cut. It is the game's own SetupMainUnit, whole,
// on a stack of its own (load_steps.hpp); it stops at files it asks for (CoopSeamLoadStops), and what a load needs round it (LoadBody) is put round each part.
// The rule, which body stands when: body_steps.hpp. DC1's: DCO-489 (one model a frame), DCO-246 (files read before the frame that needs them: in already).

namespace {

// The body being built; every copy builds the same part at the same step.
struct Building {
    PlayerNo                  player;
    Worn                      worn;
    bool                      change = false; // a hero change's (RunDueTrade takes its steps); else what its player put on (worn.ipp)
    int                       room = kNoRoom;
    steps::Build              at;
    int                       file = 0; // the next it asks for
    unsigned long             began = 0;
    double                    longest = 0;
    std::unique_ptr<u_long128[]> read;
    std::unique_ptr<StepLoad>    load;
    alignas(16) unsigned char entries[kParts][sizeof(CSceneCharacter)]{};
};
// SHARED, lifetime: floor. None: nothing is built. sum: none: a copy gives no state while one is built (BodyBuilds: the arriver waits, some steps), and one
// that takes a state drops its own first.
std::unique_ptr<Building> g_building;

LoadsInto IntoRoom(int room) {
    if (room == kGameRoom) {
        const MenuStorage games = GameStorage();
        return {g_place.game_parts.data(), g_place.game_arena, games.buffer, games.stacks, games.texb, true};
    }
    Room &to = g_place.rooms[room];
    return {to.parts, g_place.arena, &to.buffer, to.stacks, to.texb, to.used};
}

// A room for it: a further one before the game's own body's, which lends its memory to whoever fishes in a town (WaitsForRod).
int RoomToBuild() {
    for (int room = 0; room < kRooms; ++room) {
        if (RoomFree(room)) {
            return room;
        }
    }
    return RoomFree(kGameRoom) && (g_place.place == Place::kDungeon || SubGameRunning() == 0) ? kGameRoom : kNoRoom;
}

// The scene's first six entries are those while one lives; the resident's wait aside (as LoadBody).
class EntriesIn {
public:
    explicit EntriesIn(unsigned char (*entries)[sizeof(CSceneCharacter)]) : entries_(entries) {
        Change();
    }
    ~EntriesIn() {
        Change();
    }
    EntriesIn(const EntriesIn &) = delete;
    EntriesIn &operator=(const EntriesIn &) = delete;

private:
    void Change() {
        for (int i = 0; i < kParts; ++i) {
            auto *const there = reinterpret_cast<unsigned char *>(&g_place.scene->chara[i]);
            std::swap_ranges(there, there + sizeof(CSceneCharacter), entries_[i]);
        }
    }
    unsigned char (*entries_)[sizeof(CSceneCharacter)];
};

void EndBuilding(Building &b) { // (what the room holds goes with the world's step: GoneBodiesOut)
    b.load.reset();
    for (auto &entry : b.entries) {
        std::destroy_at(reinterpret_cast<CSceneCharacter *>(entry));
    }
    if (b.room >= 0) {
        g_place.rooms[b.room].user = -1;
    }
}

void DropBuilding(const char *why) {
    if (const std::unique_ptr<Building> b = std::move(g_building)) {
        Say("players: build: player %d's body dropped after %d parts: %s", b->player.number(), b->at.parts, why);
        EndBuilding(*b);
    }
}

// Begins the player's body as it is to be; false: no room, or one is being built (it waits, or is loaded in one frame as before).
bool BeginBuilding(PlayerNo player, const Worn &worn, bool change = false) {
    const int room = RoomToBuild();
    if (g_building || room == kNoRoom || !HeroId::FromChrNo(worn.hero)) {
        return false;
    }
    constexpr std::size_t kReadQuadwords = 260000; // (as LoadJoinersBody's)
    g_building = std::make_unique<Building>(Building{.player = player, .worn = worn, .change = change, .room = room});
    Building       &b = *g_building;
    const LoadsInto into = IntoRoom(room);
    b.began = PlaceSteps();
    b.read.reset(new u_long128[kReadQuadwords]);
    for (auto &entry : b.entries) {
        ::new (static_cast<void *>(entry)) CSceneCharacter();
    }
    if (room >= 0) {
        g_place.rooms[room].user = player.row();
        g_place.rooms[room].used = true;
    }
    const EntriesIn in(b.entries);
    for (int i = 0; i < kParts; ++i) {
        g_place.scene->AssignChara(i, dc2::scene::CharacterResource::FromArena(*into.arena, *into.parts[i]));
        g_place.scene->SetType(SCENE_DATA_CHARA, i, SCENE_CHARA_TYPE_PLAYER);
    }
    if (into.used) {
        dc2::character::PrepareUnitReload(*g_place.scene);
        mgTexManager.DeleteBlock(into.texb);
    }
    const std::span<u8> read(reinterpret_cast<u8 *>(b.read.get()), kReadQuadwords * sizeof(u_long128));
    b.load = std::make_unique<StepLoad>([into, read, hero = worn.hero, town = g_place.place == Place::kTown ? 1 : 0] {
        return SetupMainUnit(read, into.buffer, into.stacks, into.texb, g_place.scene, GetUserDataMan(), hero, town);
    });
    return true;
}

// The next part. False: the load failed.
bool BuildPart(Building &b) {
    const auto              start = std::chrono::steady_clock::now();
    CUserDataManager *const user = GetUserDataMan();
    const Worn              was = WornNow(*user, user->active_chr_no);
    const int               texb = IntoRoom(b.room).texb, file = b.file;
    std::optional<int>      over;
    PutWorn(*user, b.worn);
    user->monster_id = static_cast<s16>(b.worn.monster);
    if (b.worn.hero == USER_CHARA_ROBO) {
        GetRoboPartsInfo(user); // (the game's one record of a Ridepod, another player's perhaps since the last part)
    }
    {
        const EntriesIn in(b.entries);
        state::BodyTexturesIn();
        const ViewForLoad view(b.worn.hero);
        const LoadsBlock  loads(texb);
        over = b.load->Go();
        state::BodyTexturesOut();
        if (over) {
            g_place.scene->SetCharaTexb(0, texb);
        }
    }
    PutWorn(*user, was);
    user->monster_id = static_cast<s16>(was.monster);
    ++b.at.parts;
    b.at.whole = over.has_value();
    const double ms = MsSince(start);
    b.longest = std::max(b.longest, ms);
    Say("players: build: player %d's hero %d part %d (files %d to %d) in room %d at place step %lu: %.1f ms, the picture's cover %.0f", b.player.number(), b.worn.hero, b.at.parts,
        file, b.file - 1, b.room, PlaceSteps(), ms, g_place.scene->fade.alpha);
    return !over || *over != 0;
}

// The new body, whole, takes the old one's place, in this step: the player's entries, room and fields are its own from here, where the old one stood.
bool StandsInBuilt(Building &b) {
    const PlayerNo player = b.player;
    Body          &body = BodyRow(player);
    for (int i = 0; i < kParts; ++i) {
        if (EntryOf(player, i) == nullptr) {
            return false;
        }
    }
    const StoodAt stood(*body.object);
    if (!BeginOwnPass(player)) {
        return false;
    }
    dc2::character::PrepareUnitReload(*g_place.scene); // (the old one's blows and trail go, as before any load there)
    EndOwnPass();
    mgTexManager.DeleteBlock(IntoRoom(body.game_body ? kGameRoom : body.room).texb);
    reinterpret_cast<CSceneCharacter *>(b.entries[0])->status = reinterpret_cast<CSceneCharacter *>(EntryOf(player, 0))->status; // (who steps and draws)
    BankRoomOf(body); // (its bank's room is its own, whichever it lies in: said before it moves)
    for (int i = 0; i < kParts; ++i) {
        std::swap_ranges(EntryOf(player, i), EntryOf(player, i) + sizeof(CSceneCharacter), b.entries[i]);
    }
    const int left = body.game_body ? kGameRoom : body.room;
    body.game_body = b.room == kGameRoom;
    body.room = b.room;
    body.chr = b.worn.hero;
    body.from = b.worn;
    body.object = static_cast<CActionChara *>(reinterpret_cast<CSceneCharacter *>(EntryOf(player, 0))->Resource().Get());
    b.room = left; // (the building's now, and let go with it)
    if (g_place.place == Place::kDungeon) {
        body.object->effect_man = FxScriptMan;
    }
    StandsInRoom(player, stood);
    if (BeginOwnPass(player)) {
        body.object->UpdatePosition();
        body.object->ResetDAPosition();
        BattleParamater.SetChrNo(GetUserDataMan()->active_chr_no); // (as LoadAs)
        if (g_place.place == Place::kDungeon) {
            body.object->InitScript(); // (the hero's script asks for its weapon as it begins)
        }
        EndOwnPass();
    }
    HandsAsPlaceHas(player);
    return true;
}

// One step of it. True: the body stands now. `now`: the world as the caller finds it.
bool BuildStep(const steps::Now &now) {
    while (g_building) {
        Building &b = *g_building;
        switch (steps::Next(b.at, now)) {
            case steps::Do::kDrop:
                DropBuilding(!now.runs ? "the world is not in its field" : !now.wanted ? "it is not wanted any more" : "its hero does not stand");
                return false;
            case steps::Do::kPart:
                if (!BuildPart(b)) {
                    BodyRow(b.player).no_hand = true; // (not asked for again till the record changes)
                    DropBuilding("it did not load");
                    return false;
                }
                if (!b.at.whole) {
                    return false;
                }
                break; // (whole: whether it stands now)
            case steps::Do::kWait: return false;
            case steps::Do::kStandIn: {
                const auto start = std::chrono::steady_clock::now();
                const bool stands = StandsInBuilt(b);
                if (!stands) {
                    DropBuilding("the old one's entries are in nobody's hands");
                    return false;
                }
                Say("players: build: player %d stands in its new body at place step %lu, %lu steps after its first part: %d parts, the longest %.1f ms, the change %.1f ms", b.player.number(),
                    PlaceSteps(), PlaceSteps() - b.began, b.at.parts, b.longest, MsSince(start));
                EndBuilding(b);
                g_building.reset();
                return true;
            }
        }
    }
    return false;
}

} // namespace

bool BodyBuilds() {
    return g_building != nullptr;
}

void BuildOver(const char *why) {
    DropBuilding(why);
}

void ResetBuilding() {
    DropBuilding("the place is over");
}

// Told at each frame's end, the world's step run or not: none is built through a scene, a held world or a town's fishing in that room.
void BuildLooks() {
    if (g_building && (g_place.scene == nullptr || !SessionOpen() || !WorldInField() || WorldHeld() ||
                       (g_building->change && !trade::Changing(g_building->player)) ||
                       (g_building->room == kGameRoom && g_place.place == Place::kTown && SubGameRunning() != 0))) {
        DropBuilding("the world is not in its field");
    }
}
