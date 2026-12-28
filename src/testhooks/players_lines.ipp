// players_lines.ipp: the row's forms, drops, photo, save and load rows, and the HUD, party and monster lines (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// The character the game shows the player as (its own active_chr_no as the player holds it now: swap::ValueAt), or -1.
int FormOf(coop::PlayerNo player) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return -1;
    }
    s16                  chr = user->active_chr_no;
    const unsigned char *held = coop::swap::ValueAt(player, &user->active_chr_no);
    if (held == nullptr) {
        return coop::swap::Live(player) ? chr : -1;
    }
    std::memcpy(&chr, held, sizeof chr);
    return chr;
}

// The player's own monster form's number (its monster_id as the player holds it now), or -1.
int MonsterOf(coop::PlayerNo player) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return -1;
    }
    s16                  id = user->monster_id;
    const unsigned char *held = coop::swap::ValueAt(player, &user->monster_id);
    if (held == nullptr) {
        return coop::swap::Live(player) ? id : -1;
    }
    std::memcpy(&id, held, sizeof id);
    return id;
}

// DC2_ROW_DROP: a coin where the player stands, thrown up as the game's pot throws its item.
// DC2_ROW_DROP_ITEM: the same for an item (type PULL_ITEM_ITEM).
void DropCoin(LocalRow::Setup &setup, long long tick, int type = PULL_ITEM_MONEY) {
    const auto    player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    CPullItem    *item = body != nullptr ? PullItemMan.GetList(2) : nullptr;
    if (item == nullptr) {
        return;
    }
    setup.done = true;
    float pos[4]{};
    float velo[4] = {0.0f, 1.5f, 0.0f, 0.0f};
    body->GetPosition(pos);
    pos[1] += 10.0f;
    item->SetItem(pos, velo, type);
    item->item_no = static_cast<s16>(setup.value);
    char line[120];
    std::snprintf(line, sizeof line, "row: dropped %s=%d at player %d tick=%lld", type == PULL_ITEM_MONEY ? "money" : "item",
                  static_cast<int>(setup.value), setup.player, tick);
    Say(line);
}

// DC2_ROW_HP: the hero's life set by the game's own SetHpRate, with the player's actor in. DC2_ROW_FORM_LIFE (form): the life of
// its monster form's badge (the game's GetNowAccessWHp), which ends the form with its hero's life left.
void SetLife(LocalRow::Setup &setup, long long tick, bool form = false) {
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (!player || !coop::BeginOwnPass(*player)) {
        static const char *const once = std::getenv("DC2_ROW_HP_ONCE");
        setup.done = once != nullptr && std::string(once) == "1"; // (its player is not here at its tick: not later either, when that player is back)
        return;
    }
    setup.done = true;
    CBattleCharaInfo *info = GetBattleCharaInfo();
    if (COMMON_GAGE *badge = form && info != nullptr && info->chr_no == USER_CHARA_MONSTER ? info->GetNowAccessWHp(0) : nullptr) {
        badge->SetFillRate(setup.value);
    } else if (info != nullptr && !form) {
        info->SetHpRate(setup.value);
    }
    const int hp = info != nullptr ? info->GetNowHp_i() : -1;
    const int badge_life = form && info != nullptr ? info->GetWhpNowVol(0) : 0;
    coop::EndOwnPass();
    char line[96];
    if (form) {
        std::snprintf(line, sizeof line, "row: form life player %d tick=%lld badge=%d hp=%d", setup.player, tick, badge_life, hp);
    } else {
        std::snprintf(line, sizeof line, "row: life player %d tick=%lld hp=%d", setup.player, tick, hp);
    }
    Say(line);
}

// DC2_ROW_GROWN: the weapon in the hero's hand made ready for its first build-up (CGameDataUsed::IsBuildUp asks 0.9 of each value).
void GrowWeapon(LocalRow::Setup &setup, long long tick) {
    const auto        player = coop::PlayerNo::FromNumber(setup.player);
    CUserDataManager *user = GetUserDataMan();
    const int         chr = player ? coop::BodyChrOf(*player) : -1;
    if (user == nullptr || (chr != USER_CHARA_MAX && chr != USER_CHARA_MONICA) || !coop::BeginOwnPass(*player)) {
        return;
    }
    setup.done = true;
    CGameDataUsed     &held = user->GetCharaDataPtr(chr)->equip[CHARA_EQUIP_MELEE];
    const CDataWeapon *now = GameItemDataManage.GetWeaponData(held.item_no);
    const int          into = now != nullptr ? now->buildup_weapon[0] : 0;
    if (const CDataWeapon *next = GameItemDataManage.GetWeaponData(into); next != nullptr) {
        WEAPON_USED &weapon = held.data.weapon;
        weapon.status[WEAPON_STAT_ATTACK] = std::max<float>(weapon.status[WEAPON_STAT_ATTACK], next->status[WEAPON_STAT_ATTACK]);
        for (int i = 0; i < 8; ++i) {
            weapon.attribute[i] = std::max<float>(weapon.attribute[i], next->attribute[i]);
        }
    }
    const int item = held.item_no;
    coop::EndOwnPass();
    Say("row: grown player " + std::to_string(setup.player) + " tick=" + std::to_string(tick) + " item=" + std::to_string(item) + " into=" + std::to_string(into));
}

// DC2_ROW_HIT: an attack of the game's own table at the player's body, in the name of nobody's slot (so it is a monster's).
void HitPlayer(LocalRow::Setup &setup, long long tick) {
    constexpr const char *kKinds[] = {"\x92\x86\x8D\x55\x8C\x82", "\x92\x86\x82\x66\x82\x62", "\x92\x86\x82\x61\x82\x66\x82\x62"};
    const auto            player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara         *body = player ? coop::BodyOf(*player) : nullptr;
    const int             kind = static_cast<int>(setup.value);
    if (body == nullptr || kind < 1 || kind > static_cast<int>(std::size(kKinds))) {
        return;
    }
    setup.done = true;
    CColPrim *prim = ColPrimMan.GetPrim();
    float     at[4]{};
    body->GetEntryObjectPos(CHARA_ENTRY_GROUP_HIT, 0, at);
    const bool made = prim != nullptr && prim->SetDamage(kKinds[kind - 1], 1000) != 0;
    if (made) {
        prim->SetCoord(at, 1.0f);
        prim->damage = 20;
        prim->life = 3;
    }
    Say("row: hit player " + std::to_string(setup.player) + " tick=" + std::to_string(tick) + " kind=" + std::to_string(kind) +
        " made=" + std::to_string(made ? 1 : 0));
}

// DC2_ROW_FORM_EFFECT: a Himarra's goo (loaded with the dungeon, there while its form is in) made in slot 0's name high over the player, as
// another form's shot in flight.
void FormEffect(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    const auto          player = coop::PlayerNo::FromNumber(setup.player);
    CActionChara *const body = player ? coop::BodyOf(*player) : nullptr;
    const int           monster = static_cast<int>(setup.value);
    if (body == nullptr || FxScriptMan == nullptr) {
        return;
    }
    char goo[] = "\x82\xCB\x82\xCE\x82\xCB\x82\xCE\x82\x6B";
    if (monster > 0) {
        float at[4]{}, turn[4]{};
        body->GetPosition(at);
        body->GetRotation(turn);
        at[1] += 120.0f;
        FxScriptMan->CreateEffSpt(goo, 0, 0);
        FxScriptMan->SetScriptVect1(at, -1, -1);
        FxScriptMan->SetScriptVect2(turn, -1, -1);
    }
    Say("row: form effect tick=" + std::to_string(tick) + " monster=" + std::to_string(monster) + " made=" + std::to_string(FxScriptMan->now != nullptr ? 1 : 0));
}

// How many of the effects a form makes run now, whoever's (their own block, slot 0's name).
int FormEffectsUp() {
    int count = 0;
    for (const _EFF_SCRIPT *effect = FxScriptMan != nullptr ? FxScriptMan->head : nullptr; effect != nullptr; effect = effect->next) {
        count += effect->texb == coop::kFormEffectBlock && effect->user_id == 0 ? 1 : 0;
    }
    return count;
}

// How many shields of light (the game's giltoni_shield, which a form's block once raised) stand in the floor, whoever's.
int ShieldsUp() {
    char      name[] = "\x83\x4D\x83\x8B\x83\x67\x81\x5B\x83\x6A\x83\x56\x81\x5B\x83\x8B\x83\x68";
    const int number = FxScriptMan != nullptr ? FxScriptMan->SearchBaseNo(name) : -1;
    int       count = 0;
    for (const _EFF_SCRIPT *effect = number >= 0 ? FxScriptMan->head : nullptr; effect != nullptr; effect = effect->next) {
        count += std::ranges::any_of(FxScriptMan->base, [&](const EFF_SPT_BASE *base) { return base != nullptr && base->base_no == number && base->texb == effect->texb; }) ? 1 : 0;
    }
    return count;
}

// Each hit player's block, every tick from 5 before its hit to 40 after.
void GuardLines(long long tick) {
    for (const LocalRow::Setup &setup : g_row.hits) {
        const auto    player = coop::PlayerNo::FromNumber(setup.player);
        CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
        if (tick < setup.tick - 5 || tick > setup.tick + 40 || body == nullptr || !coop::BeginOwnPass(*player)) {
            continue;
        }
        const int life = GetBattleCharaInfo()->GetNowHp_i();
        coop::EndOwnPass();
        const std::string_view motion = body->GetNowMotionName() != nullptr ? body->GetNowMotionName() : "";
        const int              reels = motion == "\x83\x5F\x83\x81\x81\x5B\x83\x57\x8C\xE3" ? 1 : motion == "\x90\x81\x82\xC1\x94\xF2\x82\xD1" ? 2 : 0; // (reaction.luau)
        const int              pose = motion.starts_with("\x83\x4B\x81\x5B\x83\x68") ? 1 : 0; // (every block motion's name begins so)
        char                   line[220];
        std::snprintf(line, sizeof line, "row: guard %d tick=%lld prog=%d flag=%d life=%d shield=%d reels=%d pose=%d strikes=%d fx=%d form=%d", setup.player, tick,
                      static_cast<int>(body->prog), static_cast<int>(body->guard_flag), life, ShieldsUp(), reels, pose, coop::FormStrikesUp(*player), FormEffectsUp(), coop::EffectsOf(*player, coop::kMonsterEffects));
        Say(line);
    }
}

// DC2_ROW_ACTIVE_ITEM: the item in the active place of the player's hero, made by the game's own CopyGameData with the
// player's actor in.
void ActiveItem(LocalRow::Setup &setup, long long tick) {
    const auto player = coop::PlayerNo::FromNumber(setup.player);
    if (!player || !coop::BeginOwnPass(*player)) {
        return;
    }
    setup.done = true;
    CUserDataManager *user = GetUserDataMan();
    CBattleCharaInfo *info = GetBattleCharaInfo();
    CGameDataUsed    *place = nullptr;
    if (coop::CurrentPlace() == coop::Place::kTown) { // (no fighter in a town: the hero's own first place)
        place = &user->GetCharaDataPtr(user->active_chr_no)->active_item[0];
    } else if (CGameDataUsed *items = info != nullptr ? info->GetActiveItemInfo(0) : nullptr; items != nullptr) {
        place = &items[DngStatus.active_item];
    }
    const bool ok = place != nullptr && user->CopyGameData(place, static_cast<int>(setup.value));
    coop::EndOwnPass();
    char line[120];
    std::snprintf(line, sizeof line, "row: active item=%d for player %d tick=%lld ok=%d", static_cast<int>(setup.value), setup.player, tick, ok ? 1 : 0);
    Say(line);
}

// Each player's Ridepod's voice, when it changed (DC2_ROW_RIDEPOD_VOICE).
void RoboVoiceLines(long long tick) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (!g_row.robo_voice || coop::BodyOf(player) == nullptr) {
            continue;
        }
        CRoboVoiceSystem voice = VoiceUnit; // (the twin's one record is everyone's)
        if (const unsigned char *held = coop::swap::ValueAt(player, &VoiceUnit)) {
            std::memcpy(&voice, held, sizeof voice);
        }
        char said[60];
        std::snprintf(said, sizeof said, " status=%d no=%d", static_cast<int>(voice.status), voice.voice_no);
        if (std::exchange(g_row.robo_voice_said[player.row()], said) != said) {
            Say("row: robovoice " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " frame=" +
                std::to_string(static_cast<long long>(coop::link::Status().next)) + said);
        }
    }
}

// The camera item of each player whose one is up, and the album's places in use.
void PhotoLines(long long tick) {
    int             pictures = 0;
    const CSaveData *save = GetSaveData();
    for (const USER_PICTURE_INFO &photo : save->user_data.invent_data.photo) {
        pictures += photo.used ? 1 : 0;
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const auto photo = coop::PhotoOf(player);
        if (!photo || photo->mode == 0) {
            continue;
        }
        char line[160];
        std::snprintf(line, sizeof line, "row: photo %d tick=%lld mode=%d shutter=%d shown=%d pictures=%d", player.number(), tick,
                      photo->mode, photo->shutter, photo->shown, pictures);
        Say(line);
    }
}

void SaidSaved(long long tick, bool ok, int kind, const std::filesystem::path &save) {
    const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - g_row.save_began).count();
    Say("row: saved tick=" + std::to_string(tick) + " ok=" + (ok ? "1" : "0") + " kind=" + std::to_string(kind) +
        " file=" + save.filename().string() + BagsFileText(BagsFile(save)));
    Say("row: save took us=" + std::to_string(took) + " kind=" + std::to_string(kind));
}

// The game's own SaveToMc as a new save, on a manager of the row's own. taken: another save takes the free slot while the
// loop scans. The game's import hook runs inside each scan that converts a legacy save, after the scan has
// listed the names: a file made there is one the scan did not see, so the loop's write finds the name taken, as a
// competing process would make it.
void MenuSave(long long tick, bool taken) {
    CMemoryCardManager manager;
    manager.InitForMC();
    const auto buffer = std::make_unique<SAVEDATA_FORMAT>();
    manager.save_buffer = buffer.get();
    std::filesystem::path rival;
    SaveSlotRefresh(manager, false); // (before the hook is armed: SaveToMc's own two scans are the ones it counts)
    if (taken) {
        auto document = std::make_unique<SaveDocument>();
        if (SaveSlotRead(SaveSlotAutosavePath(), *document) != SaveSlotState::Ready) {
            Say("row: slot taken: no autosave to make a legacy save of");
            return;
        }
        document->image.check_digit = document->image.check_digit_half = 0; // (a legacy image with no check digits, as the game takes them)
        FilesWrite(SaveSlotPath(5).replace_extension(), &document->image, sizeof document->image, true);
        g_row.taken_scans = -1; // (not counting yet)
        SaveSlotSetImportHook([](SaveSlotImportStage stage, const std::filesystem::path &, const std::filesystem::path &to) {
            if (stage != SaveSlotImportStage::Published) {
                return true;
            }
            // The legacy save was converted: the row takes the conversion back and answers that it failed, so the legacy
            // save stays as it is and every scan comes here again (and nothing is archived).
            std::error_code error;
            std::filesystem::remove(to, error);
            if (g_row.taken_scans >= 0 && ++g_row.taken_scans == 2) { // 1: SaveToMc's scan for the counter; 2: its loop's
                FilesWrite(g_row.taken_name, "taken", 5, false);
                FilesWrite(BagsFile(g_row.taken_name), "taken bags", 10, false);
                Say("row: slot taken file=" + g_row.taken_name.filename().string());
            }
            return false;
        });
        rival = SaveSlotPath(SaveSlotFirstFree(SaveSlotScan(true)));
        g_row.taken_name = rival;
        g_row.taken_scans = 0;
    }
    SaveSlotNew = true;
    manager.SaveToMc(0);
    SaveSlotSetImportHook({});
    const bool ok = manager.error.code == 0;
    const int  row = ok ? manager.GetUpdateFile() : -1;
    g_row.menu_save = row >= 0 ? SaveSlots.saves[row].path : std::filesystem::path();
    manager.save_buffer = nullptr;
    SaidSaved(tick, ok, taken ? 6 : 5, g_row.menu_save);
    if (taken) {
        std::ifstream file(BagsFile(rival), std::ios::binary);
        char          text[16]{};
        file.read(text, sizeof text);
        Say(std::string("row: taken bags=") + (file.gcount() == 10 && std::memcmp(text, "taken bags", 10) == 0 ? "same" : "changed"));
    }
}

// How many of DC2_ROW_ITEM the autosave holds, as the game's own check of it counts (CheckItemLimmitOver): its board and both heroes.
void SayImage(const std::filesystem::path &save) {
    const auto document = std::make_unique<SaveDocument>();
    if (SaveSlotRead(save, *document) != SaveSlotState::Ready) {
        Say("row: image: no save");
        return;
    }
    int        count = 0, worn = 0;
    const auto add = [&](const CGameDataUsed &place) {
        CGameDataUsed item;
        std::memcpy(static_cast<void *>(&item), static_cast<const void *>(&place), sizeof item);
        count += item.item_no == g_row.item ? item.GetNum() : 0;
    };
    const CUserDataManager &user = document->image.save_data.user_data;
    for (const CGameDataUsed &place : user.used_data) {
        add(place);
    }
    for (const CHARA_DATA &chara : user.chara_data) {
        for (const CGameDataUsed &place : chara.active_item) {
            const int before = count;
            add(place);
            worn += count - before;
        }
    }
    Say("row: image item=" + std::to_string(g_row.item) + " count=" + std::to_string(count) + " worn=" + std::to_string(worn));
}

void LoadGame(long long tick);

// The aquariums as the row's fish fill them (s10-aquarium-setting; sync-items RowFishNumbers): " own=<the record holds a player's own>
// shared=<numbers as bits> p<n>=<player n's own>".
std::string AquariumsText() {
    char text[200];
    int  at = std::snprintf(text, sizeof text, " own=%d shared=%llx", coop::AquariumOwnInGame() ? 1 : 0,
                            static_cast<unsigned long long>(coop::SharedAquarium() != nullptr ? coop::sync::RowFishNumbers(*coop::SharedAquarium()) : 0));
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CFishAquarium own;
        if (coop::roster::In(player) && coop::CopyOwnAquarium(player, own) && at > 0 && at < static_cast<int>(sizeof text)) {
            at += std::snprintf(text + at, sizeof text - static_cast<std::size_t>(at), " p%d=%llx", player.number(),
                                static_cast<unsigned long long>(coop::sync::RowFishNumbers(own)));
        }
    }
    return text;
}

// DC2_ROW_SAVES kinds 14 to 21, the bags file's and the aquarium's (s10-aquarium-setting, s10-items-away): 14 Shared aquarium Off, 15 On (player 1's change, as its page's);
// 16 fish <value> into the shared aquarium; 17 fish <value % 100> into player <value / 100>'s record in its own pass (its own while Off);
// 19 the autosave's bags file made one of 3, 21 one of 4, 26 one of 5; 20 the autosave loaded (as DC2_ROW_LOAD, again).
void AquariumAct(long long tick, int kind, int value) {
    if (kind == 14 || kind == 15) {
        if (const auto leader = coop::PlayerNo::FromNumber(1)) {
            coop::ChangeSessionSetting(*leader, coop::SessionSetting::kAquariumShared, kind == 15 ? 1 : 0);
        }
    } else if (kind == 16) {
        coop::sync::RowFish(value, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE);
    } else if (kind == 17) {
        if (const auto player = coop::PlayerNo::FromNumber(value / 100); player && coop::BeginOwnPass(*player)) {
            coop::sync::RowFish(value % 100, AQUARIUM_TANK_FIRST, BREEDFISH_SEX_MALE, true);
            coop::EndOwnPass();
        }
    } else if (kind == 19) {
        BagsAsThree(BagsFile(SaveSlotAutosavePath()));
    } else if (kind == 21 || kind == 26) {
        BagsBefore(BagsFile(SaveSlotAutosavePath()), kind == 21);
    } else if (kind == 20) {
        LoadGame(tick);
    }
    Say("row: aquarium act kind=" + std::to_string(kind) + " value=" + std::to_string(value) + " tick=" + std::to_string(tick));
}

// DC2_ROW_SAVE and DC2_ROW_SAVES: the game's own save routines, to this copy's saves (the game's writers; their seams save the bags).
void SaveGame(long long tick, int kind = 1, int value = 0) {
    if ((kind >= 14 && kind <= 21) || kind == 26) {
        AquariumAct(tick, kind, value);
        return;
    }
    g_row.save_began = std::chrono::steady_clock::now();
    const std::filesystem::path autosave = SaveSlotAutosavePath();
    std::filesystem::path       link = BagsFile(autosave);
    link += ".row-link";
    std::error_code error;
    switch (kind) {
        case 1:
            SaidSaved(tick, SaveSlotWriteAutosave(LOOP_EDIT), kind, autosave);
            break;
        case 2: {
            std::ifstream held(autosave, std::ios::binary); // open without leave to replace it: the game's rename fails
            SaidSaved(tick, SaveSlotWriteAutosave(LOOP_EDIT), kind, autosave);
            break;
        }
        case 3:
            SaveSlotRecordFloorEntry();
            Say("row: floor entry taken tick=" + std::to_string(tick) + " has=" + (SaveSlotHasFloorEntry() ? "1" : "0"));
            break;
        case 4:
            SaidSaved(tick, SaveSlotWriteAutosave(LOOP_DUNGEON), kind, autosave);
            break;
        case 5:
        case 6:
            MenuSave(tick, kind == 6);
            break;
        case 7:
            std::filesystem::remove(link, error);
            std::filesystem::create_hard_link(BagsFile(autosave), link, error);
            Say(std::string("row: bags link made=") + (error ? "0" : "1"));
            break;
        case 8:
            Say("row: bags link" + BagsFileText(link));
            std::filesystem::remove(link, error);
            break;
        case 9:
            std::filesystem::rename(link, BagsFile(autosave), error);
            Say("row: bags put back" + BagsFileText(BagsFile(autosave)));
            break;
        case 10:
            std::filesystem::resize_file(BagsFile(autosave), std::filesystem::file_size(BagsFile(autosave), error) - 2, error);
            Say("row: bags cut" + BagsFileText(BagsFile(autosave)));
            break;
        case 11:
            OlderBags(BagsFile(autosave));
            break;
        case 12:
            SayImage(autosave);
            break;
        case 13:
            GetUserDataMan()->JoinPartyMember(USER_CHARA_MONICA);
            Say("row: Monica joins the story's party tick=" + std::to_string(tick));
            break;
        case 25:
            for (const int step : {7, 1, 9}) {
                SaveGame(tick, step);
            }
            break;
        case 22:
        case 23:
        case 24:
            if (kind != 24) {
                SaidSaved(tick, SaveSlotWriteAutosave(LOOP_EDIT), kind, autosave);
            }
            if (kind != 22) {
                LoadGame(tick);
            }
            break;
        default:
            break;
    }
}

// FNV-1a over Monica's own record (CHARA_DATA) as the game's record holds it, or 0.
unsigned long long MonicaSum() {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return 0;
    }
    const auto        *p = reinterpret_cast<const unsigned char *>(&user->chara_data[USER_CHARA_MONICA]);
    unsigned long long h = 0xCBF29CE484222325ull;
    for (std::size_t i = 0; i < sizeof(CHARA_DATA); ++i) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return h;
}

// The game's party as its record holds it: " party=<party_member> change=<chara_change> monica=<sum>".
std::string PartyText() {
    CUserDataManager *user = GetUserDataMan();
    char              text[160];
    int               equip[5]{};
    for (int slot = 0; user != nullptr && slot < 5; ++slot) {
        equip[slot] = user->chara_data[USER_CHARA_MONICA].equip[slot].item_no;
    }
    std::snprintf(text, sizeof text, " party=%d change=%d monica=%016llx monica_equip=%d,%d,%d,%d,%d",
                  user != nullptr ? static_cast<int>(user->party_member) : -1, user != nullptr ? static_cast<int>(user->chara_change) : -1,
                  MonicaSum(), equip[0], equip[1], equip[2], equip[3], equip[4]);
    return text;
}

// DC2_ROW_LOAD: the game's own loader, from the autosave's document (DC2_ROW_LOAD_MENU: the last SaveToMc save's), into the
// running game (the area is not started again: the row reads the user data, not the place).
void LoadGame(long long tick) {
    CMemoryCardManager manager;
    manager.InitForMC();
    SaveSlotRefresh(manager, true);
    int row = -1;
    for (std::size_t i = 0; i < SaveSlots.saves.size(); ++i) {
        const bool wanted = g_row.load_menu ? SaveSlots.saves[i].path == g_row.menu_save : SaveSlots.saves[i].autosave;
        row = wanted ? static_cast<int>(i) : row;
    }
    if (row >= 0) {
        manager.LoadFromMc(row);
    }
    Say("row: loaded tick=" + std::to_string(tick) + " ok=" + (row >= 0 && manager.error.code == 0 ? "1" : "0") + PartyText());
}

// LOCAL, lifetime: process. The weapon sheet's 32x32 cell of one weapon (the "wepicon" sheet of allitem.json), read for the
// row's check: the game holds the sheets only while it fills the panels, so the reader enters them itself, once per weapon.
struct WeaponCell {
    int           item = 0;
    bool          read = false;
    unsigned char pixels[32 * 32 * 4]{};
};
WeaponCell g_weapon_cell;

// The weapon sheet's cell of weapon item as the game's fill copies it (CopyActiveIconTexture: icon GetItemIconNo(item), eight
// to a row), into g_weapon_cell; false when there is none. The sheets are entered in the game's fill block and deleted at once.
bool ReadWeaponCell(int item) {
    if (g_weapon_cell.item == item) {
        return g_weapon_cell.read;
    }
    g_weapon_cell = {.item = item};
    const int  icon = item > 0 ? GetItemIconNo(item) : -1;
    const auto file = dc2::io::ReadFile("textures/img/allitem.json");
    if (icon < 0 || !file) {
        return false;
    }
    constexpr int kBlock = 0x50;
    coop::BeginOwnTextures(); // (the row's reader: none of the world's slots)
    mgTexManager.EnterIMGFile(file.Bytes().data(), kBlock, nullptr, nullptr);
    char              name[] = "wepicon";
    const mgCTexture *sheet = mgTexManager.GetTexture(name, -1);
    const int         x = (icon % 8) * 32, y = (icon / 8) * 32;
    if (sheet != nullptr && sheet->image[0] != nullptr && sheet->bpp == 32 && x + 32 <= sheet->width && y + 32 <= sheet->height) {
        const auto *from = reinterpret_cast<const unsigned char *>(sheet->image[0]);
        for (int row = 0; row < 32; ++row) {
            std::memcpy(g_weapon_cell.pixels + row * 32 * 4, from + ((y + row) * sheet->width + x) * 4, 32 * 4);
        }
        g_weapon_cell.read = true;
    }
    mgTexManager.DeleteBlock(kBlock);
    coop::EndOwnTextures();
    return g_weapon_cell.read;
}

// The weapon panel's first icon as this copy holds it now (TEX_DummyIcon2's first 32x32 cell, the status board's weapon) against
// the weapon sheet's icon of the equipped weapon of the view's player's hero: "row: hudicons <n> tick=<t> hero=<chr>
// weapon=<item> match=<1: the same pixels; -1: no cell to compare>".
void WeaponIconLine(coop::PlayerNo view, long long tick) {
    CUserDataManager *user = GetUserDataMan();
    const auto        hero = coop::roster::PersonOf(view);
    const mgCTexture *panel = TEX_DummyIcon2;
    int               item = -1, match = -1;
    if (user != nullptr && hero) {
        const CHARA_DATA *chara = user->GetCharaDataPtr(hero->chr_no());
        item = chara != nullptr ? chara->equip[0].item_no : -1;
    }
    if (item > 0 && panel != nullptr && panel->image[0] != nullptr && panel->bpp == 32 && panel->width >= 32 &&
        panel->height >= 32 && ReadWeaponCell(item)) {
        const auto *at = reinterpret_cast<const unsigned char *>(panel->image[0]);
        match = 1;
        for (int row = 0; row < 32 && match == 1; ++row) {
            match = std::memcmp(at + row * panel->width * 4, g_weapon_cell.pixels + row * 32 * 4, 32 * 4) == 0 ? 1 : 0;
        }
    }
    char line[160];
    std::snprintf(line, sizeof line, "row: hudicons %d tick=%lld hero=%d weapon=%d match=%d", view.number(), tick,
                  hero ? hero->chr_no() : -1, item, match);
    Say(line);
}

// The HUD this copy drew last (the view's PlayerHud) and, on a floor, the floor map's revealed cells.
void HudLines(long long tick, bool floor) {
    if (const auto view = coop::ViewPlayer()) {
        const coop::PlayerHud &hud = coop::OwnRow(*view).hud;
        char                   line[320];
        std::snprintf(line, sizeof line, "row: hud %d tick=%lld hero=%d hp=%d/%d draws=%ld notice=\"%s\"", view->number(), tick,
                      hud.hero, hud.hp, hud.hp_max, hud.draws, hud.notice);
        Say(line);
        if (floor) {
            // The floor's status bar: whether the view's last HUD showed it, and the world's (shown, shown before, how far in).
            std::snprintf(line, sizeof line, "row: bar %d tick=%lld drawn=%d world=%d/%d/%.2f", view->number(), tick, hud.bar ? 1 : 0,
                          BattleAreaScene->statusbar_show, BattleAreaScene->statusbar_show_old, static_cast<double>(BattleAreaScene->statusbar_rate));
            Say(line);
            WeaponIconLine(*view, tick);
        }
    }
    if (floor) {
        int revealed = 0;
        for (const CAutoMapParts &cell : AutoMapGen.GridCells()) {
            revealed += cell.visible ? 1 : 0;
        }
        Say("row: map tick=" + std::to_string(tick) + " revealed=" + std::to_string(revealed));
    }
}

// What the last frame drew of the party rows and the map arrows (view's PartyShown).
void PartyLines(long long tick, bool floor) {
    const coop::PartyShown &shown = coop::PartyRowsShown();
    bool                    any = false;
    const auto              box = [](const coop::PartyBox &b) {
        char text[64];
        std::snprintf(text, sizeof text, "@%.1f,%.1f,%.1f,%.1f", b.x, b.y, b.w, b.h);
        return std::string(text);
    };
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const coop::PartyRowShown &row = shown.rows[static_cast<std::size_t>(player.row())];
        if (!row.drawn) {
            continue;
        }
        any = true;
        Say("row: party view=" + std::to_string(shown.view ? shown.view->number() : 0) + " player=" + std::to_string(player.number()) +
            " tick=" + std::to_string(tick) + " frames=" + std::to_string(shown.frames) + " face=" + std::to_string(row.face_chr) +
            box(row.face) + " name=\"" + row.name_text + "\"" + box(row.name) + " life=" + std::to_string(row.hp) + "/" +
            std::to_string(row.hp_max) + box(row.life) + " place=\"" + row.place_text + "\"" + box(row.place) + " ring" + box(row.ring));
    }
    if (!any && shown.asked > 0) { // the game's HUD asked, and there was no other player to show
        Say("row: party-none tick=" + std::to_string(tick) + " asked=" + std::to_string(shown.asked));
    }
    if (floor && shown.arrow_frames > 0) {
        std::string line = "row: arrows view=" + std::to_string(shown.view ? shown.view->number() : 0) + " tick=" + std::to_string(tick) +
                           " frames=" + std::to_string(shown.arrow_frames) + " players=";
        bool        first = true;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            if (shown.arrow[static_cast<std::size_t>(player.row())]) {
                line += (first ? "" : ",") + std::to_string(player.number());
                first = false;
            }
        }
        Say(line);
    }
}

// With DC2_ROW_LOADOUT or DC2_ROW_DROP_ITEM: the weapon each player with a body here holds (also one the link put in a new place, which
// the row itself never joined there).
void WeaponLines(long long tick) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || (g_row.loadouts.empty() && g_row.items.empty())) {
        return;
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (coop::BodyOf(player) == nullptr) {
            continue;
        }
        const int        chr = coop::BodyChrOf(player);
        const CHARA_DATA *data = chr == USER_CHARA_MAX || chr == USER_CHARA_MONICA ? user->GetCharaDataPtr(chr) : nullptr;
        char              line[120];
        std::snprintf(line, sizeof line, "row: weapon %d tick=%lld chr=%d item=%d", player.number(), tick, chr,
                      data != nullptr ? static_cast<int>(data->equip[CHARA_EQUIP_MELEE].item_no) : -1);
        Say(line);
    }
}

// With DC2_ROW_PLACE_CHEST, every 10th tick: "row: chests tick=<t> closed=<i>,<i>,..." (the floor's boxes not opened yet).
void ChestLine(long long tick) {
    if (g_row.chests.empty() || TreasureBoxMan == nullptr) {
        return;
    }
    std::string line = "row: chests tick=" + std::to_string(tick) + " closed=";
    for (int i = 0; i < TREASURE_BOX_MAX; ++i) {
        line += TreasureBoxMan->box[i].state == TREASURE_BOX_STATE_UNOPENED ? std::to_string(i) + "," : "";
    }
    Say(line);
}

void MonsterLines(long long tick) {
    for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
        CActiveMonster *monster = LiveMonster(i);
        if (monster == nullptr) {
            continue;
        }
        float pos[4]{};
        monster->GetPosition(pos);
        const auto  target = coop::PlayerAtSlot(monster->target_no);
        std::string line = "row: monster " + std::to_string(i) + " tick=" + std::to_string(tick);
        char        text[96];
        std::snprintf(text, sizeof text, " at %.1f %.1f target=%d dist=", pos[0], pos[2], target ? target->number() : 0);
        line += text;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            float         at[4]{};
            CActionChara *body = coop::BodyOf(player);
            if (body != nullptr) {
                body->GetPosition(at);
            }
            std::snprintf(text, sizeof text, "%s%.1f", player.row() > 0 ? "," : "", body != nullptr ? GroundDistance(at, pos) : -1.0f);
            line += text;
        }
        std::snprintf(text, sizeof text, " life=%d/%d", static_cast<int>(monster->life), static_cast<int>(monster->max_life));
        line += text;
        Say(line);
    }
}

// With DC2_ROW_EDITOR (s9-georama-walkers-hands): the parts in hand this copy's last town draw drew, as it changes ("row: hands tick=<t>
// <player>:<part>@<x>,<z>:<own|beside> ..."; "none").
void SayHands(long long tick) {
    if (g_row.editor_part == 0) {
        return;
    }
    std::string said;
    char        one[64];
    for (const coop::HandDrawn &hand : coop::HandsDrawn()) {
        std::snprintf(one, sizeof one, " %d:%d@%.1f,%.1f:%s", hand.player.number(), hand.part, hand.x, hand.z, hand.own ? "own" : "beside");
        said += one;
    }
    if (said.empty()) {
        said = " none";
    }
    if (said != g_row.hands_said) {
        g_row.hands_said = said;
        Say("row: hands tick=" + std::to_string(tick) + said);
    }
}

// DC2_ROW_EDITOR with <held> 0.5 (s9-build-told-at-leave): the town one tree short of a request met, and from there on the town's requests that
// are met and the place's event that runs, as they change.
void NearRequest(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    g_row.editor_part = coop::sync::RowNearRequest();
    g_row.editor_requests = true;
    Say("row: editor near part=" + std::to_string(g_row.editor_part) + " player " + std::to_string(setup.player) + " tick=" + std::to_string(tick));
}

void SayRequests(long long tick) {
    const CScene *scene = GetMainScene();
    if (!g_row.editor_requests || scene == nullptr) {
        return;
    }
    const std::string told = "met=" + coop::sync::RowRequests() + " event=" + std::to_string(scene->event_run != 0 ? scene->event_no : 0);
    if (told != g_row.editor_told) {
        g_row.editor_told = told;
        Say("row: editor requests " + told + " tick=" + std::to_string(tick));
    }
}

// DC2_ROW_TOWN_PARTS=1: the parts of the town played now, as they change and every 50 ticks; before the first, where the town mode's own memory is (the
// arena a refused state names by its address: arena_leases.cpp).
void SayTownParts(long long tick) {
    static const bool asked = std::getenv("DC2_ROW_TOWN_PARTS") != nullptr;
    if (!asked) {
        return;
    }
    const std::string said = coop::sync::RowParts();
    if (!said.empty() && (said != g_row.parts_said || tick / 50 != g_row.parts_tick / 50)) {
        if (g_row.parts_said.empty()) {
            char line[60];
            std::snprintf(line, sizeof line, "row: town memory arena=0x%llx", static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(&TotalDataBuff)));
            Say(line);
        }
        Say("row: town parts " + said + " tick=" + std::to_string(tick));
        g_row.parts_tick = tick;
    }
    g_row.parts_said = said;
}

// DC2_ROW_TOWNSFOLK: the game's own schedule asked of each Georama town (maps 0 to 4) at every progress, by day and by night: the most who stand
// there at once, and the most of them with a walk in their route.
void SayTownsfolk(long long tick) {
    CScene *scene = GetMainScene();
    for (int town = 0; scene != nullptr && town < 5; ++town) { // (the game's literal: TownEditSwitch, main_map_no >= 5 cannot be built)
        int most = 0, walk = 0;
        for (int at = 0; at < 2 * GetGameProgressNum(); ++at) {
            int                 people[64]{}, walkers = 0;
            CVillagerPlaceInfo *places[64]{};
            const int           count = scene->villager_mngr.GetAppearVlgr(at / 2, at % 2, town, people, places);
            for (int i = 0; i < count; ++i) {
                const CVillagerPlaceInfo::Node *const first = places[i]->route;
                const CVillagerPlaceInfo::Node       *node = first;
                for (int steps = 0; node != nullptr && node->type != VLGR_ROUTE_MOVE && steps < 64; ++steps) {
                    node = node->next != first ? node->next : nullptr;
                }
                walkers += node != nullptr && node->type == VLGR_ROUTE_MOVE ? 1 : 0;
            }
            most = std::max(most, count);
            walk = std::max(walk, walkers);
        }
        Say("row: townsfolk town=" + std::to_string(town) + " most=" + std::to_string(most) + " walkers=" + std::to_string(walk) + " tick=" + std::to_string(tick));
    }
}

// With DC2_ROW_EYES=1, for each player's body here, each texture animation that plays in its block and has more than one record (the
// blink), as its record changes: "row: eyes p<n> tick=<t> block=<b> group=<g> record=<i> shut=<0|1> wait=<w> from=<block> to=<block>"
// (the record the next draw copies onto the face: from the face itself, open, or from the sheet of eyes, shut; the blocks of the two).
void EyeLines(long long tick) {
    static const char *const asked = std::getenv("DC2_ROW_EYES");
    if (asked == nullptr || std::string(asked) != "1") {
        return;
    }
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const std::optional<coop::MenuStorage> storage = g_row.joined[player.row()] ? coop::BodyStorage(player) : std::nullopt;
        mgCTextureAnime *const                 anime = storage ? mgTexManager.GetTexAnime(storage->texb) : nullptr;
        for (int group = 0; anime != nullptr && group < anime->group_num; ++group) {
            const CList<mgCTexAnimeData> *now = anime->now[group];
            if (anime->enable[group] == 0 || now == nullptr || anime->list[group]->next == nullptr || now == g_row.eyes_said[player.row()][group] ||
                now->data.src_tex == nullptr || now->data.dest_tex == nullptr) {
                continue;
            }
            g_row.eyes_said[player.row()][group] = now;
            int record = 0;
            for (const CList<mgCTexAnimeData> *node = anime->list[group]; node != nullptr && node != now; node = node->next) {
                ++record;
            }
            char line[200];
            std::snprintf(line, sizeof line, "row: eyes p%d tick=%lld block=%d group=%d record=%d shut=%d wait=%d from=%d to=%d", player.number(), tick,
                          storage->texb, group, record, now->data.src_tex != now->data.dest_tex ? 1 : 0, static_cast<int>(now->data.wait),
                          static_cast<int>(now->data.src_tex->block), static_cast<int>(now->data.dest_tex->block));
            Say(line);
        }
    }
}
