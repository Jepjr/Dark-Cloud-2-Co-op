// scene_hero.ipp: a scene's own switch of the one hero body, and each player's own hero back after it (part of bodies.cpp, included in place).
// Jep, 2026-12-26; DCO2-NEW-coop-s11-scene-hero-back. DC1's: DCO-777 (a floor event that changes the game's player arms the same return, at the
// first tick of play after it).
// A script's switch (_DNG_SETUP_MAIN_UNIT) loads the hero it names into the game's own body's storage and lets the eight texture blocks from 0x10
// go: the plain game has one body and nothing else there. Here a further body lies in a room of its own with one of those blocks, so the switch
// loads where the body of the player it runs for lies, and lets that one's block go alone. The scene plays with the hero it was written for; as
// the place is in its field again, whoever's body is not their own person's becomes their own again, by the game's own load. Where the script shut
// the player's own hero out of the change, a fight written for the scene's hero comes next (d03b02): where nobody has that one the player is it
// till the next place starts, and then who they picked again (trade GoesBackTo).
// A scene written before there was a choice switches nobody: it means Max by "the player", and on another's body its motions do not load, the scene drops
// that body, and a wait for its motion's end never ends (event_func.cpp CheckMotionEnd answers "not yet" for a character that is gone; d01.luau's
// first arrival). So where nobody plays its hero, the scene's hero is put into the body of the player it runs as before it begins (SceneHeroIn), and that
// player watches (Jep, 12-28: she "should just be watching the cutscene without" her model in it). Towns and floors alike.

namespace {

// Whose body a script's switch loads: the player whose values the globals hold (the one the scene runs as; a scene of nobody's: the holder).
std::optional<PlayerNo> SwitchedPlayer() {
    if (!SessionOpen() || g_place.place != Place::kDungeon) {
        return std::nullopt;
    }
    const std::optional<HolderNo> holder = swap::Holder();
    const std::optional<PlayerNo> player = InPass() ? PassingPlayer() : holder ? std::optional<PlayerNo>(holder->player()) : std::nullopt;
    return player && InPlace(*player) ? player : std::nullopt;
}

std::optional<MenuStorage> SwitchedStorage() {
    const std::optional<PlayerNo> player = SwitchedPlayer();
    return player ? BodyStorage(*player) : std::nullopt;
}

// Whether the script shut that body's hero out of the change (SET_CHARA_CHANGE_MASK; every place starts with all of them in).
bool ShutOut(const CUserDataManager &user, int chr) {
    return (user.chara_change_mask >> chr & 1) == 0;
}

// By the load a place begins with (LoadAs), not the menu's hero change: that one refuses a hero the script shut out of the change (d03b02's event 510
// shuts out the hero it takes away) and then waits for a button. A load that fails is asked again (scene_fails.hpp).
void HeroesBack(const HeroChange &game) {
    const CUserDataManager *const user = GetUserDataMan();
    for (PlayerNo player : AllPlayers()) {
        if (user == nullptr || !InPlace(player) || !FloorRow(player).scene_hero.Now(WorldSteps())) {
            continue;
        }
        HeroBack &due = FloorRow(player).scene_hero;
        Body                          &body = BodyRow(player);
        const std::optional<Character> own = roster::CharacterOf(player);
        const std::optional<HeroId>    scenes = HeroId::FromChrNo(body.chr);
        if (!own || !scenes || (due.failed == 0 && roster::WhoseBody(player, *scenes) == *own)) { // (a load that failed left its hero's number and no hero)
            due = {};
            continue; // (their own person, in the form the script left it)
        }
        if (const Character now = roster::WhoseBody(player, *scenes); ShutOut(*user, own->OwnBody().chr_no()) && roster::CharacterFree(now, player)) {
            due = {};
            const roster::Refusal refusal = trade::BecomesHere(player, now); // (told to the groups elsewhere)
            FollowLeader(); // (it may be the story's person now, who leads: before a pass asks who does, as after a trade)
            Say("players: scene: over: player %d is hero %d in this place, their own shut out (refusal %d)", player.number(), now.number(), static_cast<int>(refusal));
            continue;
        }
        Worn worn = WornNow(*user, own->OwnBody().chr_no());
        worn.monster = OwnMonster(player, *user);
        Stood      stood;
        const bool back = LoadAs(player, worn, true, Way::kAreaStart, nullptr, stood, game);
        due.Tried(back, WorldSteps());
        if (back) {
            body.object->ResetDAPosition(); // (its hair and cloth hang where it stands, not where the load put it)
            if (g_place.place == Place::kDungeon) { // (a town's bodies have no banks)
                LoadBank(player, body);
            }
        }
        Say("players: scene: over: player %d is hero %d again, not the scene's %d (%s)", player.number(), body.chr, scenes->chr_no(), back ? "loaded" : "NOT loaded");
    }
}

} // namespace

bool BodyShown(PlayerNo player) {
    const unsigned char *const entry = EntryOf(player, 0);
    return entry != nullptr && (reinterpret_cast<const CSceneCharacter *>(entry)->status & SCENE_DATA_ACTIVE) != 0;
}

std::optional<HeroId> NobodysHero(unsigned persons) {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<HeroId> hero = roster::PersonOf(player);
        if (hero && (persons & (1u << hero->chr_no())) != 0) {
            return std::nullopt; // (theirs, wherever they are)
        }
    }
    return persons != 0 ? HeroId::FromChrNo(std::countr_zero(persons)) : std::nullopt;
}

bool SceneHeroIn(PlayerNo player, HeroId hero) {
    const CUserDataManager *const user = GetUserDataMan();
    if (InPass() || user == nullptr || g_place.scene == nullptr || !InPlace(player) || BodyRow(player).chr == hero.chr_no()) {
        return true; // (in already: the scene goes on in another script)
    }
    Body &body = BodyRow(player);
    Worn  worn = WornNow(*user, hero.chr_no());
    worn.monster = OwnMonster(player, *user);
    FloorRow(player).scene_hero.Asked();
    Stood      stood;
    const bool in = LoadAs(player, worn, true, Way::kAreaStart, nullptr, stood, HeroChange{});
    if (in && g_place.place == Place::kDungeon) {
        LoadBank(player, body);
    }
    Say("players: scene: it is hero %d's, whom no player here plays: player %d watches (%s)", hero.chr_no(), player.number(), in ? "loaded" : "NOT loaded: it ends");
    return in;
}

bool SceneSwitchFailed() {
    return g_place.scene != nullptr && std::exchange(g_switch_loads, false);
}

bool HeroBackDue() {
    bool due = false;
    for (PlayerNo player : AllPlayers()) {
        due = due || (InPlace(player) && FloorRow(player).scene_hero.Now(WorldSteps()));
    }
    return due && WorldInField();
}

// The pictures a player's body is drawn with, by its models' materials: how many, how many lie in a block that is not the body's (each named once),
// and one number over all their names. Outlines are left out: the game numbers each it ever makes.
static std::string PicturesWorn(PlayerNo player, int block) {
    std::vector<std::string> names, elsewhere;
    std::vector<mgCFrame *>  frames;
    for (int i = 0; i < kParts; ++i) {
        const unsigned char *const entry = EntryOf(player, i);
        CCharacter2 *const         part = entry != nullptr ? reinterpret_cast<const CSceneCharacter *>(entry)->Resource().Get() : nullptr;
        if (part != nullptr) {
            frames.push_back(part->GetFrame());
        }
    }
    while (!frames.empty()) {
        mgCFrame *const frame = frames.back();
        frames.pop_back();
        if (frame == nullptr) {
            continue;
        }
        frames.push_back(frame->child);
        frames.push_back(frame->brother);
        for (int i = 0; frame->visual != nullptr && i < frame->visual->GetMaterialNum(); ++i) {
            const mgMaterial *const material = frame->visual->GetMaterial(i);
            if (material == nullptr || material->texture == nullptr || std::string_view(material->texture->name).starts_with("out_line")) {
                continue;
            }
            names.emplace_back(material->texture->name);
            if (material->texture->block != block) {
                elsewhere.push_back(names.back() + "@" + std::to_string(material->texture->block));
            }
        }
    }
    const std::size_t strays = elsewhere.size();
    std::ranges::sort(names);
    std::ranges::sort(elsewhere);
    elsewhere.erase(std::ranges::unique(elsewhere).begin(), elsewhere.end());
    std::uint32_t sum = 2166136261U;
    for (const std::string &name : names) {
        for (const char c : name + "/") {
            sum = (sum ^ static_cast<unsigned char>(c)) * 16777619U;
        }
    }
    std::string out = " worn=" + std::to_string(names.size()) + " look=" + std::to_string(sum) + " elsewhere=" + std::to_string(strays);
    for (const std::string &name : elsewhere) {
        out += ":" + name;
    }
    return out;
}

std::string BodyMade(PlayerNo player) {
    const Body                      &body = BodyRow(player);
    const std::optional<MenuStorage> storage = body.loaded ? BodyStorage(player) : std::nullopt;
    const CUserDataManager *const    user = GetUserDataMan();
    if (!storage || user == nullptr) {
        return "none";
    }
    int         pictures = 0;
    std::string first = "-";
    for (const mgCTexture *texture = mgTexManager.blocks[storage->texb].texture; texture != nullptr; texture = texture->next) {
        first = pictures++ == 0 ? texture->name : first;
    }
    const int weapon = body.chr == USER_CHARA_MAX || body.chr == USER_CHARA_MONICA ? static_cast<int>(user->chara_data[body.chr].equip[CHARA_EQUIP_MELEE].item_no) : -1;
    return "chr=" + std::to_string(body.chr) + " room=" + std::to_string(body.game_body ? -1 : body.room) + " block=" + std::to_string(storage->texb) +
           " pictures=" + std::to_string(pictures) + " first=" + first + " weapon=" + std::to_string(weapon) + " memory=" + std::to_string(storage->buffer->stGetUsed()) +
           PicturesWorn(player, storage->texb);
}
