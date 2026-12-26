// players_fish.ipp: the fisher's row (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-19.
// DC2_ROW_FISH="<tick>:<player>:0" (test_fishing_body.py; s9-fishing-monica-body): the player fishes from the stand to the catch, the same on
// every copy. The rod's equip and the menu's close are another row's (test_fishing_rod_any_hero): here the rod is put in the hero's own record in
// its pass and the fishing asked as that close asks it (KeepAsks; asks.cpp RunFishing): everything after is the game's. The row finds the place's own
// fishing water, stands the player by it and plays its pad by what the fishing says, in the tick's input every copy has: walk, run, cast, the
// strike as the fish bites, the rod left, up and the reel; then the battle is won by the game's own InitSuccess (a fight's length is chance),
// the fishing ended and a second one begun.
// "row: fish <n> tick=<t> frame=<f> phase=<p> motion=<hex> full= rod= hold= reach= fingers= lead= fish= ankles= slip= tail= tailend=" each frame
// its body is posed (fish_body.hpp FishBodySays). With DC2_ROW_FISH_SHOTS=1 each copy writes <its folder>\fish-<what>.png ("row: fish shot").
enum class FishPhase : int { kWater, kRod, kShore, kWait, kBattle, kCatch, kAgain, kOver };

// LOCAL, lifetime: process. The row's own place in its script.
struct RowFisher {
    FishPhase phase = FishPhase::kWater;
    int       frames = 0; // in the phase
    float     spot[4]{};
    float     yaw = 0.0f;
    long long posed = -1; // the frame the feet were last read on
    float     wanted[2][2]{}, stands[2][2]{};
    bool      asked_held = false; // DC2_ROW_FISH_HELD: its one ask is made
    long long ran = -1;           // the world's frame it last counted, and the pad it left for the next step
    coop::PlayerInput left;
};
RowFisher g_row_fisher;

void ToPhase(FishPhase phase) {
    g_row_fisher.phase = phase;
    g_row_fisher.frames = -1;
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
            bool  clear = true;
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
                    return true;
                }
            }
        }
    }
    return false;
}

void StandFisher(CActionChara *body, float back) {
    const RowFisher &fisher = g_row_fisher;
    body->SetPosition(fisher.spot[0] - back * std::sin(fisher.yaw), fisher.spot[1], fisher.spot[2] - back * std::cos(fisher.yaw));
    body->SetRotation(0.0f, fisher.yaw, 0.0f);
    body->ResetDAPosition();
}

// How far a foot slid over the ground since the frame before while the lead's was planted (it moved under 0.02, as the design measured it).
float FootSlip(const coop::FishBodySays &says, long long at) {
    RowFisher  &fisher = g_row_fisher;
    const bool  follows = fisher.posed == at - 1;
    float       slip = 0.0f;
    for (int side = 0; side < 2; ++side) {
        const auto moved = [side](const float (&now)[2][2], const float (&before)[2][2]) {
            return std::hypot(now[side][0] - before[side][0], now[side][1] - before[side][1]);
        };
        if (follows && moved(says.foot_wanted, fisher.wanted) < 0.02f) {
            slip = std::max(slip, moved(says.foot_stands, fisher.stands));
        }
    }
    std::memcpy(fisher.wanted, says.foot_wanted, sizeof fisher.wanted);
    std::memcpy(fisher.stands, says.foot_stands, sizeof fisher.stands);
    fisher.posed = at;
    return slip;
}

void FishShot(const char *what, long long tick) {
    if (std::getenv("DC2_ROW_FISH_SHOTS") == nullptr || std::getenv("DC2_ROW_LOG") == nullptr) {
        return;
    }
    std::vector<std::uint8_t>   pixels;
    std::uint32_t               width = 0, height = 0;
    const std::filesystem::path path = std::filesystem::path(std::getenv("DC2_ROW_LOG")).parent_path() / (std::string("fish-") + what + ".png");
    const bool ok = (gfx::ReadbackTexture(gfx::kPreviousFrame, pixels, width, height) || gfx::ReadbackFrame(pixels, width, height)) &&
                    gfx::WritePng(path, pixels.data(), width, height);
    Say(std::string("row: fish shot ") + what + " tick=" + std::to_string(tick) + " ok=" + (ok ? "1" : "0"));
}

// The rod in the hero's own record, in its pass, and the fishing asked as a menu's close asks it.
void AskFishing(coop::PlayerNo player, long long tick) {
    const int rod = ITEM_ID_FISHING_ROD;
    if (coop::BeginOwnPass(player)) {
        const int holder = coop::rod::Holder().chr_no();
        const int held = GetUserDataMan()->SetChrEquipDirect(holder, rod);
        coop::EndOwnPass();
        Say("row: fish rod holder=" + std::to_string(holder) + " held=" + std::to_string(held));
    }
    coop::PlayerAsks asks;
    asks.fishing.pieces = PortLoopNo == LOOP_DUNGEON ? coop::PlayerFishing::kDng : coop::PlayerFishing::kTownStart;
    asks.fishing.fishing = true;
    asks.fishing.rod = rod;
    asks.fishing.bait = 0x11F; // (fishing.cpp EsaInfo's first)
    coop::KeepAsks(player, asks);
    Say("row: fish asked player " + std::to_string(player.number()) + " tick=" + std::to_string(tick));
}

// That player puts its rod on and asks to fish, its own weapon in the bag as the menu's equip leaves it.
void AskWithRod(coop::PlayerNo player, long long tick) {
    if (coop::BeginOwnPass(player)) {
        CUserDataManager *const user = GetUserDataMan();
        CGameDataUsed *const    end = user->used_data + GetNowBagMax(ITEM_BOARD_ALL);
        CGameDataUsed *const    place = std::find_if(user->used_data, end, [](const CGameDataUsed &one) { return one.item_no <= 0; });
        if (place != end) {
            place->CopyGameData(coop::rod::Slot());
            SetFishingGamePreEquip(place);
        }
        coop::EndOwnPass();
    }
    AskFishing(player, tick);
}

// DC2_ROW_FISH_HELD=<player>: that player puts its rod on and asks to fish, once, in the very frame another's fishing is loaded here for a state to
// come (test_link_return_own_start_town), its own weapon in the bag as the menu's equip leaves it.
void AskWhileHeld() {
    const char *const text = std::getenv("DC2_ROW_FISH_HELD");
    const auto        player = coop::PlayerNo::FromNumber(text != nullptr ? std::atoi(text) : 0);
    if (player && !std::exchange(g_row_fisher.asked_held, true)) {
        AskWithRod(*player, -1);
    }
}

// DC2_ROW_FISH, a second setup's value 2: that player's menu closes without the rod, as the close asks it (CoopSeamMenuFishing): its own fishing ends.
void CloseWithoutRod(coop::PlayerNo player, long long tick) {
    coop::PlayerAsks asks;
    asks.fishing.pieces = PortLoopNo == LOOP_DUNGEON ? coop::PlayerFishing::kDng : coop::PlayerFishing::kTownExit;
    coop::KeepAsks(player, asks);
    Say("row: fish closes player " + std::to_string(player.number()) + " tick=" + std::to_string(tick));
}

// DC2_ROW_FISH_SECOND=<player>: it asks so too, as the first one has a fish on the hook, and again as the first one has stopped.
void AskSecond(long long tick) {
    const char *const text = std::getenv("DC2_ROW_FISH_SECOND");
    if (const auto player = coop::PlayerNo::FromNumber(text != nullptr ? std::atoi(text) : 0)) {
        AskWithRod(*player, tick);
    }
}

void FishRow(const LocalRow::Setup &setup, long long at, long long tick) {
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CScene       *scene = GetMainScene();
    RowFisher &fisher = g_row_fisher;
    const auto said = coop::FishBodyNow();
    if (said) {
        char line[320];
        std::snprintf(line, sizeof line,
                      "row: fish %d tick=%lld frame=%lld phase=%d motion=%s full=%.2f rod=%.3f hold=%.2f reach=%.3f fingers=%.3f lead=%.3f fish=%.3f "
                      "ankles=%.3f slip=%.3f tail=%.3f tailend=%.3f",
                      said->player, tick, at, static_cast<int>(fisher.phase), said->motion, said->full, said->rod, said->hold, said->reach, said->fingers,
                      said->lead, said->fish, said->ankles, FootSlip(*said, at), said->tail, said->tail_end);
        Say(line);
    }
    if (at < setup.tick || body == nullptr || scene == nullptr) {
        return;
    }
    const int         frame = fisher.frames;
    coop::PlayerInput &pad = coop::TickRow(*player).pad; // the next step's, the same on every copy
    // (a copy whose own menu is open has two frame ends to a frame of the world: counted twice, its fisher cast 48 frames before the other copy's)
    if (at == fisher.ran) {
        pad = fisher.left;
        coop::TickRow(*player).pad_image = false;
        return;
    }
    fisher.ran = at;
    const auto press = [&](int no) { pad.buttons |= PadCtrl.btn[no].config & PAD_CTRL_BUTTON_MASK; };
    switch (fisher.phase) {
        case FishPhase::kWater: {
            const bool found = FindWater(scene, body, fisher);
            Say("row: fish water=" + std::to_string(found) + " tick=" + std::to_string(tick) + " at " + std::to_string(fisher.spot[0]) + " " +
                std::to_string(fisher.spot[1]) + " " + std::to_string(fisher.spot[2]) + " yaw=" + std::to_string(fisher.yaw));
            ToPhase(found ? FishPhase::kRod : FishPhase::kOver);
            for (const coop::PlayerNo each : coop::AllPlayers()) { // (the others behind, so their copies show it too)
                if (CActionChara *onlooker = found ? coop::BodyOf(each) : nullptr; onlooker != nullptr) {
                    StandFisher(onlooker, each == *player ? 0.0f : 45.0f);
                }
            }
            break;
        }
        case FishPhase::kRod:
            if (frame == 30) {
                AskFishing(*player, tick);
            }
            if (said && said->full >= 1.0f) {
                ToPhase(FishPhase::kShore);
            }
            break;
        case FishPhase::kShore:
            if (frame == 20) {
                FishShot("stand", tick);
            } else if (frame >= 40 && frame < 80) {
                pad.stick.ly = 176; // (a walk)
            } else if (frame >= 80 && frame < 120) {
                pad.stick.ly = 255; // (a run)
            } else if (frame == 150) {
                StandFisher(body, 0.0f);
            } else if (frame == 180 || frame == 240) { // (the casting point, then the cast)
                press(PAD_BTN_FISH_ACTION);
            } else if (frame >= 200 && frame < 215) {
                pad.stick.ly = 0; // (farther out)
            } else if (frame == 268) {
                FishShot("cast", tick);
            } else if (frame == 300) {
                ToPhase(FishPhase::kWait);
            }
            break;
        case FishPhase::kWait: { // (its mark over the head: the fish pulls; a slot is the player's in its own pass)
            bool bites = false;
            if (coop::BeginOwnPass(*player)) {
                bites = (scene->chara[scene->player_chara].status & SCENE_CHARA_EXCLAMATION) != 0;
                coop::EndOwnPass();
            }
            if (frame == 90 && !bites) {
                FishShot("wait", tick);
            }
            if (bites || frame >= 2400) {
                Say("row: fish bites=" + std::to_string(bites) + " tick=" + std::to_string(tick) + " waited=" + std::to_string(frame));
                pad.stick.lx = 255;
                ToPhase(bites ? FishPhase::kBattle : FishPhase::kOver);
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
            if (frame == 30) { // (DC2_ROW_FISH_SECOND=<player>: another starts with a fish on the hook ...)
                AskSecond(tick);
            }
            if (frame == 92) {
                FishShot("reel", tick);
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
                Say("row: fish won=" + std::to_string(won) + " tick=" + std::to_string(tick));
                ToPhase(FishPhase::kCatch);
            }
            break;
        case FishPhase::kCatch:
            if (frame == 60) {
                FishShot("lift", tick);
            } else if (frame == 180) {
                FishShot("catch", tick);
            } else if (frame == 200) { // (the game's own way out, as DC2_ROW_FISH_END's)
                coop::AsSubGameTaker([] { return sgBreakSubGame(); });
                ToPhase(FishPhase::kAgain);
            }
            break;
        case FishPhase::kAgain: // (a later fishing's start: its frames' time)
            if (frame == 10) { // (... and as the first one stops)
                AskSecond(tick);
            } else if (frame == 40 && SubGameRunning() == 0) {
                AskFishing(*player, tick);
            } else if (frame == 120) {
                Say("row: fish again=" + std::to_string(SubGameRunning() != 0) + " tick=" + std::to_string(tick));
                ToPhase(FishPhase::kOver);
            }
            break;
        case FishPhase::kOver:
            if (frame == 0) {
                Say("row: fish over tick=" + std::to_string(tick));
            }
            break;
    }
    coop::TickRow(*player).pad_image = false; // (a pass of this frame end may have built the pad's image already: BuildPadImages)
    fisher.left = pad;
    ++fisher.frames;
}
