// players_fish.ipp: the fishers' row (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-19; each player its own, 12-28.
// DC2_ROW_FISH="<tick>:<player>:0;..." (test_fishing_own.py): each player named fishes from the stand to the catch, the same on every copy. The rod is put in
// the hero's own record in its pass and the fishing asked as the menu's close asks it (KeepAsks; asks.cpp RunFishing): everything after is the game's. The row
// finds the place's own fishing water, stands the player by it (not where one stands already) and plays its pad by what its fishing says, in the tick's input every
// copy has: cast, the strike as the fish bites, the reel; then the battle is won by the game's own InitSuccess (a fight's length is chance).
// "row: fish <what> player=<n> tick=<t> ..." as each happens. With DC2_ROW_FISH_SHOTS=1 each copy writes <its folder>\fish-<what>-<n>.png.
enum class FishPhase : int { kWater, kRod, kShore, kWait, kBattle, kCatch, kOver };

// SHARED, lifetime: process. The row's own place in each player's script: with a state, so who comes back plays the fisher's pad as the others do.
struct RowFisher {
    FishPhase phase = FishPhase::kWater;
    int       frames = 0; // in the phase
    bool      stands = false;
    float     spot[4]{};
    float     yaw = 0.0f;
    long long ran = -1; // the world's frame it last counted, and the pad it left for the next step
    int       fish = -1;
    coop::PlayerInput left;
};
RowFisher g_row_fishers[coop::kMaxPlayers];

void SayFish(const char *what, coop::PlayerNo player, long long tick, const std::string &more = {}) {
    Say(std::string("row: fish ") + what + " player=" + std::to_string(player.number()) + " tick=" + std::to_string(tick) + (more.empty() ? "" : " " + more));
}

void ToPhase(RowFisher &fisher, FishPhase phase) {
    fisher.phase = phase;
    fisher.frames = -1;
}

// The nearest spot to the player with ground under it, no wall round it, and fishing water in front as far as the row casts.
bool FindWater(CScene *scene, CActionChara *body, RowFisher &fisher) {
    constexpr int kMost = 1024;
    const std::unique_ptr<CCPoly[]> polys(new CCPoly[kMost]);
    float at[4]{};
    body->GetPosition(at);
    for (int ring = 1; ring <= 80; ++ring) {
        const int ways = 8 * ring;
        for (int way = 0; way < ways; ++way) {
            const float turn = 6.2831853f * static_cast<float>(way) / static_cast<float>(ways);
            float       from[4] = {at[0] + 30.0f * static_cast<float>(ring) * std::sin(turn), at[1] + 40.0f, at[2] + 30.0f * static_cast<float>(ring) * std::cos(turn), 1.0f};
            mgVu0FBOX   box{};
            for (int axis = 0; axis < 3; ++axis) {
                box.min[axis] = from[axis] - (axis == 1 ? 300.0f : 30.0f);
                box.max[axis] = from[axis] + 30.0f;
            }
            box.min[3] = box.max[3] = 1.0f;
            float     hit[4]{};
            const int count = scene->GetColPoly(polys.get(), box, kMost);
            const int under = count > 0 ? CheckHitVertical(polys.get(), count, from, -300.0f, hit, 1) : -1;
            if (under < 0 || polys[static_cast<std::size_t>(under)].area_kind == COL_AREA_FISHING_WATER) {
                continue;
            }
            float spot[4] = {from[0], hit[1], from[2], 1.0f};
            bool  clear = std::none_of(std::begin(g_row_fishers), std::end(g_row_fishers), [&](const RowFisher &taken) { // (not where one stands already)
                return taken.stands && std::hypot(taken.spot[0] - spot[0], taken.spot[2] - spot[2]) < 60.0f;
            });
            for (int side = 0; side < 4 && clear; ++side) {
                float eye[4] = {spot[0], spot[1] + 10.0f, spot[2], 1.0f}, wall[4]{};
                float to[4] = {spot[0] + (side == 0 ? 15.0f : side == 1 ? -15.0f : 0.0f), spot[1] + 10.0f, spot[2] + (side == 2 ? 15.0f : side == 3 ? -15.0f : 0.0f), 1.0f};
                clear = CheckHit(polys.get(), count, eye, to, wall, 0, 1) < 0;
            }
            for (int facing = 0; clear && facing < 16; ++facing) {
                const float yaw = 0.39269908f * static_cast<float>(facing) - 3.1415927f;
                bool        water = true;
                for (const float far_out : {160.0f, 250.0f}) {
                    float cast[4] = {spot[0] + far_out * std::sin(yaw), spot[1], spot[2] + far_out * std::cos(yaw), 1.0f};
                    water = water && CheckCasting(scene, spot, cast) != 0;
                }
                if (water) {
                    std::copy(spot, spot + 4, fisher.spot);
                    fisher.yaw = yaw;
                    fisher.stands = true;
                    return true;
                }
            }
        }
    }
    return false;
}

// The picture last drawn, or a part of it, beside the row's log.
struct PicturePart {
    std::uint32_t x = 0, y = 0, width = 0, height = 0; // no width: the whole
};
bool WritePicture(const std::string &name, PicturePart part = {}) {
    std::vector<std::uint8_t>   pixels;
    std::uint32_t               width = 0, height = 0;
    const std::filesystem::path path = std::filesystem::path(std::getenv("DC2_ROW_LOG")).parent_path() / (name + ".png");
    if (!gfx::ReadbackTexture(gfx::kPreviousFrame, pixels, width, height) && !gfx::ReadbackFrame(pixels, width, height)) {
        return false;
    }
    if (part.width != 0 && part.x + part.width <= width && part.y + part.height <= height) {
        const std::size_t pixel = pixels.size() / (static_cast<std::size_t>(width) * height), line = part.width * pixel;
        for (std::uint32_t y = 0; y < part.height; ++y) {
            std::memmove(pixels.data() + y * line, pixels.data() + ((part.y + y) * static_cast<std::size_t>(width) + part.x) * pixel, line);
        }
        width = part.width;
        height = part.height;
    }
    return gfx::WritePng(path, pixels.data(), width, height);
}

void FishShot(const char *what, coop::PlayerNo player, long long tick) {
    if (std::getenv("DC2_ROW_FISH_SHOTS") == nullptr || std::getenv("DC2_ROW_LOG") == nullptr) {
        return;
    }
    const std::string name = std::string(what) + "-" + std::to_string(player.number());
    const bool        ok = WritePicture("fish-" + name);
    SayFish("shot", player, tick, name + " ok=" + (ok ? "1" : "0"));
}

// The scene's window a catch is told in, as the globals hold it: its message, how far it is open (0 to 1), its letters and its width.
std::string CatchWindowNow() {
    const ClsMes *const mes = GetMainScene() != nullptr ? GetMainScene()->GetMessage(1) : nullptr;
    return mes == nullptr ? "none" : "message=" + std::to_string(mes->mes_no) + " open=" + std::to_string(mes->fade) + " letters=" + std::to_string(mes->char_num) + " width=" + std::to_string(mes->fukidashi_w);
}

// The rod in the hero's own record, its own weapon in the bag, as the menu's equip leaves them.
void RodOn() {
    CUserDataManager *const user = GetUserDataMan();
    CGameDataUsed *const    end = user->used_data + GetNowBagMax(ITEM_BOARD_ALL);
    CGameDataUsed *const    place = std::find_if(user->used_data, end, [](const CGameDataUsed &one) { return one.item_no <= 0; });
    if (place != end) {
        place->CopyGameData(coop::rod::Slot());
        SetFishingGamePreEquip(place);
    }
    user->SetChrEquipDirect(coop::rod::Holder().chr_no(), ITEM_ID_FISHING_ROD);
}

int MonstersGone(); // (players_spheda.ipp)

// DC2_ROW_CATCH=<tick>: the plain game, one copy (DC2_ROW_ALONE=1): the fishing its own menu started catches the game's first fish then, by the game's own
// InitSuccess, and 180 ticks later "row: fish window alone ..." and a picture say how the game alone tells it. On a floor, with DC2_ROW_CATCH_FLOOR=1: 1520
// ticks before it the monsters are gone, and 260 before it, the row's menu open, the rod is on: the menu's own close does the rest.
void CatchAlone(long long tick) {
    static const char *const at = std::getenv("DC2_ROW_CATCH"); // CONST: the row's own setup
    if (at != nullptr && GetMainScene() != nullptr && std::getenv("DC2_ROW_CATCH_FLOOR") != nullptr) {
        if (tick == std::atoll(at) - 1520) {
            Say("row: fish alone tick=" + std::to_string(tick) + " monsters=" + std::to_string(MonstersGone()));
        } else if (tick == std::atoll(at) - 400) { // (by the water the two-player row finds, so the picture has the hero in it)
            CScene *const scene = GetMainScene();
            auto *const   body = static_cast<CActionChara *>(scene->GetCharacter(scene->player_chara));
            RowFisher     fisher;
            if (body != nullptr && FindWater(scene, body, fisher)) {
                body->SetPosition(fisher.spot[0], fisher.spot[1], fisher.spot[2]);
                body->SetRotation(0.0f, fisher.yaw, 0.0f);
                body->ResetDAPosition();
            }
        } else if (tick == std::atoll(at) - 260) {
            RodOn();
        }
    }
    if (at == nullptr || GetMainScene() == nullptr || SubGameRunning() == 0 || GetSubGameNo() != SUBGAME_FISHING) {
        return;
    }
    const long long since = tick - std::atoll(at);
    if (since == 0 && InitSuccess(GetMainScene()) != 0) {
        SetNextMode(FISHING_CHARA_MODE_SUCCESS);
    } else if (since == 180) {
        Say("row: fish window alone tick=" + std::to_string(tick) + " " + CatchWindowNow());
        FishShot("alone", *coop::PlayerNo::FromNumber(1), tick);
    }
}

// DC2_ROW_FISH_TOLD=1: past the catch's words with a press, to what the game says after a first fish, or on a floor after its record, which any fish makes here.
bool Told() {
    return std::getenv("DC2_ROW_FISH_TOLD") != nullptr;
}
void AnyFishIsTheRecord() {
    DNG_BATTLE_AREA *const   area = PortLoopNo == LOOP_DUNGEON ? menu_GetBattleAreaScene() : nullptr;
    CSaveDataDungeon *const  save = menu_GetSaveDataDungeon();
    DNGMAP_ROOM_INFO *const  info = area != nullptr && save != nullptr ? area->floor_manager.GetDngMapFloorInfo(save->floor_id[save->stage_id]) : nullptr;
    if (info != nullptr && info->fishing != 0) {
        info->fishing_record = info->fishing > 0 ? 1 : 30000;
    }
}

void SayHand(coop::PlayerNo player, long long tick) {
    SayFish("hand", player, tick, std::string("weapon=") + (coop::WeaponInHand(player) ? "1" : "0"));
}

// Every fish in the player's own bag.
std::string FishInBag(coop::PlayerNo player) {
    std::string fish = "fish:";
    coop::WithBagInGame(player, [](void *arg) {
        for (const CGameDataUsed &one : GetUserDataMan()->used_data) {
            if (one.item_no > 0 && one.used_type == USED_ITEM_TYPE_FISH) {
                *static_cast<std::string *>(arg) += " " + std::to_string(one.item_no) + ":" + std::to_string(one.data.fish.size);
            }
        }
    }, &fish);
    return fish;
}

// The rod on, and the fishing asked as a menu's close asks it.
void AskWithRod(coop::PlayerNo player, long long tick) {
    if (coop::BeginOwnPass(player)) {
        RodOn();
        coop::EndOwnPass();
    }
    coop::PlayerAsks asks;
    asks.fishing.pieces = PortLoopNo == LOOP_DUNGEON ? coop::PlayerFishing::kDng : coop::PlayerFishing::kTownStart;
    asks.fishing.fishing = true;
    asks.fishing.rod = ITEM_ID_FISHING_ROD;
    asks.fishing.bait = 0x11F; // (fishing.cpp EsaInfo's first)
    coop::KeepAsks(player, asks);
    SayFish("had", player, tick, FishInBag(player));
    SayFish("asked", player, tick);
}

// DC2_ROW_FLOOR_TABLE=1, once, as the first fisher's row begins: "row: floor table dungeon=<n> floor=<id> fishing=<way> record=<size> spheda=<n>" for every
// floor of every dungeon, as the game reads them (dngfloor.cpp LoadDataTable) into a manager of the row's own.
void SayFloorTable() {
    if (g_row.floors_said || std::getenv("DC2_ROW_FLOOR_TABLE") == nullptr) {
        return;
    }
    g_row.floors_said = true;
    constexpr int kQuadwords = 0x10000;
    for (int dungeon = 0; dungeon < DNGMAP_DUNGEON_NUM; ++dungeon) {
        const auto       block = std::make_unique<u_long128[]>(kQuadwords);
        mgCMemory        memory;
        CDngFloorManager floors{};
        memory.stSetBuffer(block.get(), kQuadwords);
        floors.LoadDataTable(dungeon, &memory);
        for (int i = 0; floors.glid_info != nullptr && i < floors.glid_num; ++i) {
            if (const GLID_INFO &cell = floors.glid_info[i]; cell.type == GLID_TYPE_ROOM) {
                Say("row: floor table dungeon=" + std::to_string(dungeon) + " floor=" + std::to_string(cell.room.floor_id) + " fishing=" + std::to_string(cell.room.fishing) +
                    " record=" + std::to_string(cell.room.fishing_record) + " spheda=" + std::to_string(cell.room.spheda));
            }
        }
        memory.stSetBuffer(nullptr, 0);
    }
}

void FishRow(const LocalRow::Setup &setup, long long at, long long tick) {
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    if (at < setup.tick || body == nullptr || scene == nullptr) {
        return;
    }
    SayFloorTable();
    RowFisher         &fisher = g_row_fishers[player->row()];
    const int          frame = fisher.frames;
    coop::PlayerInput &pad = coop::TickRow(*player).pad; // the next step's, the same on every copy
    // (a copy whose own menu is open has two frame ends to a frame of the world: counted twice, its fisher cast 48 frames before the other copy's)
    if (at == fisher.ran) {
        pad = fisher.left;
        coop::TickRow(*player).pad_image = false;
        return;
    }
    fisher.ran = at;
    const coop::FishingSeen seen = coop::FishingSeenOf(*player);
    const auto press = [&](int no) { pad.buttons |= PadCtrl.btn[no].config & PAD_CTRL_BUTTON_MASK; };
    if (fisher.phase > FishPhase::kRod && fisher.phase < FishPhase::kOver && !seen.runs) {
        SayFish("lost", *player, tick, "phase=" + std::to_string(static_cast<int>(fisher.phase)));
        ToPhase(fisher, FishPhase::kOver);
    }
    switch (fisher.phase) {
        case FishPhase::kWater: {
            const bool found = FindWater(scene, body, fisher);
            SayFish("water", *player, tick, "found=" + std::to_string(found) + " at " + std::to_string(fisher.spot[0]) + " " + std::to_string(fisher.spot[2]));
            if (found) {
                body->SetPosition(fisher.spot[0], fisher.spot[1], fisher.spot[2]);
                body->SetRotation(0.0f, fisher.yaw, 0.0f);
                body->ResetDAPosition();
            }
            ToPhase(fisher, found || PortLoopNo == LOOP_DUNGEON ? FishPhase::kRod : FishPhase::kOver); // (a floor without water: the rod alone)
            break;
        }
        case FishPhase::kRod:
            if (frame == 30) {
                AskWithRod(*player, tick);
            }
            if (seen.runs && seen.ready) {
                SayFish("ready", *player, tick, "rod=" + std::to_string(seen.rod) + " bait=" + std::to_string(seen.bait));
                ToPhase(fisher, FishPhase::kShore);
            } else if (frame == 600) {
                SayFish("none", *player, tick);
                ToPhase(fisher, FishPhase::kOver);
            }
            break;
        case FishPhase::kShore:
            if (frame == 20) {
                FishShot("stand", *player, tick);
            } else if (!fisher.stands) { // (no water: a walk with the rod, and away with it)
                pad.stick.ly = frame > 40 && frame < 80 ? 255 : pad.stick.ly;
                if (frame == 120) {
                    coop::rod::StopFishing(*player);
                    SayFish("stops", *player, tick, "runs=" + std::to_string(coop::FishingSeenOf(*player).runs));
                    ToPhase(fisher, FishPhase::kOver);
                }
            } else if (frame == 40 || frame == 100) { // (the casting point, then the cast)
                press(PAD_BTN_FISH_ACTION);
            } else if (frame >= 60 && frame < 75) {
                pad.stick.ly = 0; // (farther out)
            } else if (frame == 160) {
                SayFish("cast", *player, tick, "mode=" + std::to_string(seen.mode));
                ToPhase(fisher, FishPhase::kWait);
            }
            break;
        case FishPhase::kWait: { // (its mark over the head: the fish pulls; a slot is the player's in its own pass)
            bool bites = false;
            if (coop::BeginOwnPass(*player)) {
                bites = (scene->chara[scene->player_chara].status & SCENE_CHARA_EXCLAMATION) != 0;
                coop::EndOwnPass();
            }
            if (frame == 60) {
                FishShot("wait", *player, tick);
            }
            if (bites || frame >= 2400) {
                fisher.fish = seen.fish;
                SayFish("bites", *player, tick, "yes=" + std::to_string(bites) + " fish=" + std::to_string(seen.fish) + " waited=" + std::to_string(frame));
                pad.stick.lx = 255;
                ToPhase(fisher, bites ? FishPhase::kBattle : FishPhase::kOver);
            }
            break;
        }
        case FishPhase::kBattle:
            if (frame < 20) {
                pad.stick.lx = 255;
            } else if (frame >= 25 && frame < 45) {
                pad.stick.lx = 0;
            } else if (frame >= 50 && frame < 70) {
                pad.stick.ly = 255;
            } else if (frame >= 75 && frame < 95) {
                press(PAD_BTN_FISH_REEL);
            }
            if (frame == 92) {
                FishShot("reel", *player, tick);
            } else if (frame == 95 && coop::BeginOwnPass(*player)) { // (the game ends a fight itself from its frame 100 on)
                int won = 0;
                {
                    const coop::FisherBodyIn in;
                    won = InitSuccess(scene);
                    if (won != 0) {
                        EndFishBattle();
                        SetNextMode(FISHING_CHARA_MODE_SUCCESS);
                    }
                }
                coop::EndOwnPass();
                SayFish("won", *player, tick, "yes=" + std::to_string(won) + " fish=" + std::to_string(coop::FishingSeenOf(*player).fish));
                ToPhase(fisher, FishPhase::kCatch);
            }
            break;
        case FishPhase::kCatch:
            if (frame == 60 || frame == 180) {
                FishShot(frame == 60 ? "lift" : "catch", *player, tick);
                if (coop::BeginOwnPass(*player)) {
                    const std::string window = CatchWindowNow();
                    coop::EndOwnPass();
                    SayFish("window", *player, tick, window);
                }
                SayHand(*player, tick);
            } else if (frame == 185 && Told()) {
                AnyFishIsTheRecord();
                press(PAD_BTN_FISH_ACTION);
            } else if (frame == 300) {
                FishShot("told", *player, tick);
                if (coop::BeginOwnPass(*player)) {
                    const std::string window = CatchWindowNow();
                    coop::EndOwnPass();
                    SayFish("told", *player, tick, window);
                }
            } else if (frame == (Told() ? 320 : 200)) { // (the game's own way out, as DC2_ROW_FISH_END's)
                SayFish("bag", *player, tick, FishInBag(*player));
                SayFish("holds", *player, tick, "fish=" + std::to_string(seen.fish) + " struck=" + std::to_string(fisher.fish) + " rod=" + std::to_string(seen.rod) + " bait=" + std::to_string(seen.bait));
                coop::rod::StopFishing(*player);
                ToPhase(fisher, FishPhase::kOver);
            }
            break;
        case FishPhase::kOver:
            if (frame == 0) {
                SayFish("over", *player, tick);
            } else if (frame == 60) {
                SayHand(*player, tick);
            }
            break;
    }
    coop::TickRow(*player).pad_image = false; // (a pass of this frame end may have built the pad's image already: BuildPadImages)
    fisher.left = pad;
    ++fisher.frames;
}
