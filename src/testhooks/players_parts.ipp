// players_parts.ipp: walks to the outer parts of Palm Brinks and what is there (part of players_row.cpp, included in place: no unit of its own;
// s10-part-each). Steps are the world's since the row's start, one count on every copy.
// DC2_ROW_PART_WALK="<step>:<player>:<x>,<y>,<z>:<pace>;..."  pace 0: the player stands there, on the ground nearest to y. Over 0: from that
//   step on it is taken towards x, z by so much a step, on every copy; the game's own step finds its height and its ground, and the town's
//   own walk reads the part. Under 0: the player stands before the character of the scene slot x, the way that one looks.
// DC2_ROW_PART_SHOTS="<step>;..."  this copy's picture at that step, part-<step>.png beside its row log.
// Every 10th step: "row: parts step=<s> player=<n> at=<x>,<y>,<z> foot=<y|none> slot=<the map slot of that ground|-1>", for each player, and
// "row: parts step=<s> maps=<slot>:<name>:<drawn 0|1>,... now=<sub map> load=<step of the background load> memory=<used>/<size>".
struct PartWalks {
    struct Walk {
        long long step = 0;
        int       player = 0;
        float     to[3]{};
        float     pace = 0.0f;
        bool      done = false;
    };
    std::vector<Walk>      walks;
    std::vector<long long> shots;
    long long              from = -1, last = -1;
    bool                   read = false;
};
// LOCAL, lifetime: process. The test's walks, as read from its words.
PartWalks g_part_walks;

void PartWalksRead() {
    if (std::exchange(g_part_walks.read, true)) {
        return;
    }
    const auto each = [](const char *name, auto take) {
        const char        *text = std::getenv(name);
        std::istringstream all(text != nullptr ? text : "");
        for (std::string one; std::getline(all, one, ';');) {
            take(one);
        }
    };
    each("DC2_ROW_PART_WALK", [](const std::string &one) {
        PartWalks::Walk walk;
        if (std::sscanf(one.c_str(), "%lld:%d:%f,%f,%f:%f", &walk.step, &walk.player, &walk.to[0], &walk.to[1], &walk.to[2], &walk.pace) == 6) {
            g_part_walks.walks.push_back(walk);
        }
    });
    each("DC2_ROW_PART_SHOTS", [](const std::string &one) { g_part_walks.shots.push_back(std::atoll(one.c_str())); });
}

// The ground nearest to a height at x, z among the maps drawn, and the slot of the map it is of (none: no ground there).
std::optional<std::pair<float, int>> PartGround(CScene &scene, float x, float y, float z) {
    std::vector<CCPoly>                  polys(2048);
    std::optional<std::pair<float, int>> best;
    for (int slot = 0; slot < 4; ++slot) {
        CMap *map = scene.GetMap(slot);
        if (map == nullptr || scene.IsActive(SCENE_DATA_MAP, slot) == 0) {
            continue;
        }
        for (float up = -600.0f; up <= 600.0f; up += 30.0f) {
            mgVu0FBOX box{};
            const float at[3] = {x, y + up, z};
            for (int i = 0; i < 3; ++i) {
                box.max[i] = at[i] + 40.0f;
                box.min[i] = at[i] - 40.0f;
            }
            box.max[3] = box.min[3] = 1.0f;
            const int     count = map->GetColPoly(polys.data(), box, 2048);
            CCPoly        found;
            sceVu0FVECTOR from = {x, y + up + 15.0f, z, 1.0f}, ground{};
            if (count > 0 && GetFootPoly(from, 30.0f, &found, ground, polys.data(), count, 0) != 0 &&
                (!best || std::fabs(ground[1] - y) < std::fabs(best->first - y))) {
                best = {ground[1], slot};
            }
        }
    }
    return best;
}

void PartShot(long long step) {
    std::vector<std::uint8_t>   pixels;
    std::uint32_t               width = 0, height = 0;
    const char                 *log = std::getenv("DC2_ROW_LOG");
    const std::filesystem::path path = std::filesystem::path(log != nullptr ? log : "").parent_path() / ("part-" + std::to_string(step) + ".png");
    const bool ok = (gfx::ReadbackTexture(gfx::kPreviousFrame, pixels, width, height) || gfx::ReadbackFrame(pixels, width, height)) &&
                    gfx::WritePng(path, pixels.data(), width, height);
    Say("row: parts shot step=" + std::to_string(step) + " ok=" + std::to_string(ok ? 1 : 0));
}

void PartWalkStep(CScene &scene, PartWalks::Walk &walk) {
    const auto    player = coop::PlayerNo::FromNumber(walk.player);
    CActionChara *body = player ? coop::BodyOf(*player) : nullptr;
    if (body == nullptr) {
        return;
    }
    sceVu0FVECTOR at{};
    body->GetPosition(at);
    if (CCharacter2 *folk = walk.pace < 0.0f ? scene.GetCharacter(static_cast<int>(walk.to[0])) : nullptr; folk != nullptr) {
        sceVu0FVECTOR there{}, turn{};
        folk->GetPosition(there);
        folk->GetRotation(turn);
        walk.to[0] = there[0] + 45.0f * std::sin(turn[1]);
        walk.to[1] = there[1];
        walk.to[2] = there[2] + 45.0f * std::cos(turn[1]);
    }
    if (walk.pace <= 0.0f) {
        const auto ground = PartGround(scene, walk.to[0], walk.to[1], walk.to[2]);
        body->SetPosition(walk.to[0], ground ? ground->first : walk.to[1], walk.to[2]);
        Say("row: parts stood player=" + std::to_string(walk.player) + " ground=" + (ground ? std::to_string(ground->first) : std::string("none")));
        walk.done = true;
        return;
    }
    const float dx = walk.to[0] - at[0], dz = walk.to[2] - at[2], far = std::sqrt(dx * dx + dz * dz);
    walk.done = far <= walk.pace;
    const float part = walk.done ? 1.0f : walk.pace / far;
    body->SetPosition(at[0] + dx * part, at[1], at[2] + dz * part);
}

void SayParts(CScene &scene, long long step) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        CActionChara *body = coop::BodyOf(player);
        if (body == nullptr) {
            continue;
        }
        sceVu0FVECTOR at{};
        body->GetPosition(at);
        const auto ground = PartGround(scene, at[0], at[1], at[2]);
        char       line[200];
        std::snprintf(line, sizeof line, "row: parts step=%lld player=%d at=%.1f,%.1f,%.1f foot=%s slot=%d", step, player.number(), at[0], at[1], at[2],
                      ground ? std::to_string(ground->first).c_str() : "none", ground ? ground->second : -1);
        Say(line);
    }
    std::string maps;
    for (int slot = 0; slot < 4; ++slot) {
        const char *name = scene.GetMap(slot) != nullptr ? scene.GetMapName(slot) : nullptr;
        maps += (slot != 0 ? "," : "") + std::to_string(slot) + ":" + (name != nullptr ? name : "-") + ":" +
                (scene.IsActive(SCENE_DATA_MAP, slot) != 0 ? "1" : "0");
    }
    mgCMemory *memory = scene.GetStack(3); // (the part's own: editloop.cpp SubDataBuff)
    Say("row: parts step=" + std::to_string(step) + " maps=" + maps + " now=" + std::to_string(scene.now_sub_map_no) + " load=" +
        std::to_string(scene.bg_load_step) + " memory=" + (memory != nullptr ? std::to_string(memory->stack_used) + "/" + std::to_string(memory->stack_size) : "none"));
}

// Each frame in a town, once the row has begun (tick 0): what is due by the world's steps, once a step.
void PartWalksFrame() {
    PartWalksRead();
    CScene *scene = GetMainScene();
    if ((g_part_walks.walks.empty() && g_part_walks.shots.empty()) || scene == nullptr) {
        return;
    }
    if (g_part_walks.from < 0) {
        g_part_walks.from = static_cast<long long>(coop::WorldSteps());
    }
    const long long step = static_cast<long long>(coop::WorldSteps()) - g_part_walks.from;
    if (step == g_part_walks.last) {
        return;
    }
    g_part_walks.last = step;
    if (step % 10 == 0) { // (before the push: where the step left them, not where this puts them)
        SayParts(*scene, step);
    }
    for (PartWalks::Walk &walk : g_part_walks.walks) {
        if (!walk.done && step >= walk.step) {
            PartWalkStep(*scene, walk);
        }
    }
    for (long long &shot : g_part_walks.shots) {
        if (shot >= 0 && step >= shot) {
            PartShot(std::exchange(shot, -1));
        }
    }
}
