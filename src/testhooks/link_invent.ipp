// link_invent.ipp: the inventions page's rows (part of link_row.cpp, included in place: no unit of its own; s10-inventions). Jep, 2026-12-21.
// It sets the world up by the frame alone, on every copy alike, and says what the world has and what this copy's open page is at. The page
// itself is driven by the row's pads: every act a row judges is the game's own.
namespace {
// LOCAL, lifetime: process. What DC2_ROW_INVENT asks and what was last said.
struct InventRow {
    struct Setup {
        long long   frame = 0;
        std::string what;
        int         a = 0, b = 0, c = 0;
        std::string rest; // an asked act's numbers, after its player's
    };
    bool               read = false;
    std::vector<Setup> setups;
    std::vector<int>   watched; // the items the lines count
    long long          next = -1;
    std::string        world_said;
    std::string        page_said;
    std::string        worn_said;
    std::string        waits_said;
    bool               recipes_said = false;
};
InventRow g_invent_row;

void ReadInvent() {
    InventRow &row = g_invent_row;
    if (std::exchange(row.read, true)) {
        return;
    }
    const char        *text = std::getenv("DC2_ROW_INVENT");
    std::istringstream words(text != nullptr ? text : "");
    for (std::string word; words >> word;) {
        InventRow::Setup setup;
        char             what[16]{};
        if (std::sscanf(word.c_str(), "%lld:%15[a-z]:%d:%d:%d", &setup.frame, what, &setup.a, &setup.b, &setup.c) < 3) {
            Say("row: invent setup unread " + word);
            continue;
        }
        setup.what = what;
        if (const std::size_t at = word.find(':', word.find(':', word.find(':') + 1) + 1); at != std::string::npos) {
            setup.rest = word.substr(at + 1);
        }
        const int item = setup.what == "give" ? setup.b : setup.what == "made" || setup.what == "watch" ? setup.a : 0;
        if (item > 0 && std::find(row.watched.begin(), row.watched.end(), item) == row.watched.end()) {
            row.watched.push_back(item);
        }
        row.setups.push_back(setup);
    }
}

// An act of the page, asked by the copy its player plays on, as the page's seams ask it (view AskAct): the step's side alone.
void InventAsk(const InventRow::Setup &setup) {
    const auto player = coop::PlayerNo::FromNumber(setup.a);
    if (!player || !coop::testhooks::PlaysHere(*player)) {
        return;
    }
    std::vector<std::int16_t> numbers;
    std::string               text = setup.rest;
    std::replace_if(text.begin(), text.end(), [](char c) { return c == ':' || c == ',' || c == 'x'; }, ' ');
    std::istringstream in(text);
    for (int n = 0; in >> n;) {
        numbers.push_back(static_cast<std::int16_t>(n));
    }
    numbers.resize(20);
    if (setup.what == "askidea") {
        for (const std::int16_t idea : numbers) {
            if (idea > 0) {
                coop::AskIdea(*player, idea);
            }
        }
    } else if (setup.what == "askinvent") {
        coop::AskInvention(*player, numbers[1], numbers[0]);
    } else if (setup.what == "askmake") {
        coop::MakeNote note;
        note.item = numbers[0];
        note.count = numbers[1];
        for (std::size_t i = 0; i < note.material.size(); ++i) {
            note.material[i] = {numbers[2 + 2 * i], numbers[3 + 2 * i]};
        }
        coop::AskMaking(*player, note);
    } else if (setup.what == "askfeed") { // (the first tank's first fish)
        coop::FishNote note;
        note.id = coop::TheFishTable().id_of(GetUserDataMan()->aquarium.GetAquariumFishTop(AQUARIUM_TANK_FIRST));
        note.value = numbers[0];
        coop::AskAct(*player, coop::FishAct(coop::ActKind::kFishFed, note));
    }
    Say("row: invent asked " + setup.what + " " + std::to_string(setup.a) + ":" + setup.rest);
}

void InventSetUp(InventRow::Setup setup) {
    CInventUserData &invent = GetUserDataMan()->invent_data;
    if (setup.what == "photo") {
        int                place = 0;
        USER_PICTURE_INFO *photo = invent.IsPhotoSpace(&place);
        if (photo != nullptr) {
            photo->used = 1;
            photo->is_new = 1;
            photo->neta_id = static_cast<short>(setup.a);
            photo->map_no = photo->npc_no = photo->monster_no = -1;
            std::memset(photo->image, 0, 0x2000);
        }
    } else if (setup.what == "made") {
        invent.SetCreateItemFlag(0, setup.a);
    } else if (setup.what == "give") {
        if (const auto player = coop::PlayerNo::FromNumber(setup.a)) {
            coop::WithBagInGame(*player, [](void *at) {
                const auto &give = *static_cast<const InventRow::Setup *>(at);
                GetUserDataMan()->GetItem(give.b, give.c);
            }, &setup);
        }
    } else if (setup.what == "worn") { // (a hero's first active place: whoever plays the hero wears it)
        CGameDataUsed &place = GetUserDataMan()->chara_data[setup.a].active_item[0];
        place.Init();
        GetUserDataMan()->CopyGameData(&place, setup.b);
    }
    if (setup.what == "fill") { // (every free place of the player's board takes one of the item)
        if (const auto player = coop::PlayerNo::FromNumber(setup.a)) {
            coop::WithBagInGame(*player, [](void *at) {
                while (CGameDataUsed *place = GetUserDataMan()->SearchSpaceUsedDataPtr()) {
                    if (GetUserDataMan()->CopyGameData(place, *static_cast<const int *>(at)) == 0 || place->item_no <= 0) {
                        break;
                    }
                }
            }, &setup.b);
        }
    }
    if (setup.what == "fish") { // (in the first tank, on every copy alike)
        CGameDataUsed fish;
        GetUserDataMan()->CopyGameData(&fish, setup.a);
        GetUserDataMan()->FishInAquarium(&fish, AQUARIUM_TANK_FIRST);
    }
    if (setup.what.starts_with("ask")) {
        InventAsk(setup);
    }
    if (setup.what != "watch") {
        Say("row: invent set frame=" + std::to_string(setup.frame) + " " + setup.what + " " + std::to_string(setup.a) + " " +
            std::to_string(setup.b) + " " + std::to_string(setup.c));
    }
}

std::string InventWorld() {
    CUserDataManager &user = *GetUserDataMan();
    std::string       ideas, made, bags;
    for (const short idea : user.invent_data.neta_id) {
        ideas += idea > 0 ? (ideas.empty() ? "" : ",") + std::to_string(idea) : "";
    }
    for (const INVENT_CREATED_ITEM &item : user.invent_data.created_item) {
        made += item.item_id > 0 ? (made.empty() ? "" : ",") + std::to_string(item.item_id) : "";
    }
    int photos = 0, marked = 0;
    for (const USER_PICTURE_INFO &photo : user.invent_data.photo) {
        photos += photo.used != 0 ? 1 : 0;
        marked += photo.used != 0 && photo.is_new != 0 ? 1 : 0;
    }
    for (const int item : g_invent_row.watched) {
        bags += " item" + std::to_string(item) + "=" + AllHold(item);
    }
    char line[160];
    std::snprintf(line, sizeof line, " level=%d photos=%d new=%d pack=%d rod=%d costumes=%llx", static_cast<int>(user.invent_data.level), photos, marked,
                  GetSaveData()->GetBitFlag(13) != 0 ? 1 : 0, GetSaveData()->GetBitFlag(SAVE_FLAG_LURE_ROD) != 0 ? 1 : 0,
                  static_cast<unsigned long long>(user.GetCostumeBit()));
    return " ideas=" + (ideas.empty() ? "-" : ideas) + " made=" + (made.empty() ? "-" : made) + line + bags;
}

// Every recipe of the disc, once, from the first page this copy has open: the item, its three ideas, what it is made of.
void SayRecipes() {
    if (g_invent_row.recipes_said || InventManagePt == nullptr || InventManagePt->num <= 0 || InventManagePt->table == nullptr) {
        return;
    }
    g_invent_row.recipes_said = true;
    for (int i = 0; i < InventManagePt->num; ++i) {
        const INVENT_DATA_INFO &one = InventManagePt->table[i];
        std::string             of;
        for (int m = 0; m < one.materials.num; ++m) {
            of += (m == 0 ? "" : ",") + std::to_string(one.materials.material[m].item_id) + "x" + std::to_string(one.materials.material[m].num);
        }
        const CDataCommon *common = GetCommonItemData(one.item_id);
        const char        *name = GetItemMessage(one.item_id);
        Say("row: recipe " + std::to_string(one.item_id) + " kind=" + std::to_string(GetItemDataType(one.item_id)) + " most=" +
            std::to_string(common != nullptr ? common->max_num : -1) + " stack=" + std::to_string(common != nullptr ? common->stack_num : -1) + " ideas=" +
            std::to_string(one.neta_id[0]) + "," + std::to_string(one.neta_id[1]) + "," + std::to_string(one.neta_id[2]) + " of=" + of +
            " name=" + (name != nullptr ? name : "-"));
    }
}

// The set-ups at their frames, each frame once; the world's side as it changes; this copy's own page as it changes (a menu runs frames of
// its own between two of the group's): what it asks (mode, step), where its cursor is (key), the card's item it draws, its memo's first ideas.
void InventFrame(const coop::link::Now &now) {
    InventRow &row = g_invent_row;
    ReadInvent();
    if (row.setups.empty() || GetUserDataMan() == nullptr || GetSaveData() == nullptr || coop::InPass()) {
        return;
    }
    const long long frame = static_cast<long long>(now.next) - 1;
    if (std::exchange(row.next, static_cast<long long>(now.next)) != static_cast<long long>(now.next)) {
        for (const InventRow::Setup &setup : row.setups) {
            if (setup.frame == frame) {
                InventSetUp(setup);
            }
        }
        if (const std::string said = InventWorld(); said != row.world_said) {
            row.world_said = said;
            Say("row: invent world frame=" + std::to_string(frame) + said);
        }
        std::string worn;
        for (CHARA_DATA &hero : GetUserDataMan()->chara_data) {
            worn += (worn.empty() ? "" : "/") + std::to_string(hero.active_item[0].item_no) + "x" + std::to_string(hero.active_item[0].item_no > 0 ? hero.active_item[0].GetNum() : 0);
        }
        std::string waits;
        for (coop::PlayerNo player : coop::AllPlayers()) {
            waits += coop::ActsPending(player) ? std::to_string(player.number()) : "";
        }
        if (waits != row.waits_said) {
            row.waits_said = waits;
            Say("row: invent waits frame=" + std::to_string(frame) + " " + (waits.empty() ? "-" : waits));
        }
        if (worn != row.worn_said) {
            row.worn_said = worn;
            Say("row: invent worn frame=" + std::to_string(frame) + " " + worn);
        }
    }
    std::string page = " shut";
    if (CMenuInventPt != nullptr && CMenuInventPt->opened) {
        SayRecipes();
        const CMenuInvent &at = *CMenuInventPt;
        page = " mode=" + std::to_string(at.mode) + " step=" + std::to_string(at.step) + " key=" + std::to_string(at.key_arg_no) + " photo=" +
               std::to_string(at.photo_cursor) + " chosen=" + std::to_string(at.neta_select_num) + " card=" + std::to_string(at.card_cursor) + ":" +
               std::to_string(at.create_item.item_no) + " make=" + std::to_string(at.make_item_no) + "x" + std::to_string(at.make_num) + ":" +
               std::to_string(at.make_cursor) + " most=" + std::to_string(at.make_num_max) + " creates=" + std::to_string(at.create_item_id) + " memo=" + std::to_string(NetaMemoID[0]) + "," +
               std::to_string(NetaMemoID[1]) + "," + std::to_string(NetaMemoID[2]);
    }
    if (page != row.page_said) {
        row.page_said = page;
        Say("row: invent page frame=" + std::to_string(frame) + page);
    }
}
} // namespace
