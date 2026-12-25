// players_works.ipp: what a menu writes into an item in place, a spectrum put into a weapon, a new name, a boiled fish (part of players_row.cpp,
// included in place: no unit of its own; test_menu_writes.py). Jep, 2026-12-25.
// The game's record as player `number`'s bag lies in it; number 0: a copy that plays alone, the record as it is.
void InBagOf(int number, void (*act)(void *), void *arg) {
    if (const auto player = coop::PlayerNo::FromNumber(number)) {
        coop::WithBagInGame(*player, act, arg);
    } else if (GetUserDataMan() != nullptr) {
        act(arg);
    }
}

// DC2_ROW_SPECTRUM: the item in that place of the bag becomes the spectrum the game makes of it (ToSpectolTrans), and the weapon in the place before
// it gets 100 synthesis points, so that it can take one.
void MakeSpectrum(LocalRow::Setup &setup, long long tick) {
    setup.done = true;
    int place = static_cast<int>(setup.value);
    if (place < 1 || place >= GetNowBagMax(ITEM_BOARD_ALL)) {
        return;
    }
    InBagOf(setup.player, [](void *arg) {
        const int         at = *static_cast<int *>(arg);
        CUserDataManager *user = GetUserDataMan();
        CGameDataUsed     from;
        from.CopyGameData(&user->used_data[at]);
        from.ToSpectolTrans(&user->used_data[at], -1);
        user->used_data[at - 1].AddFusionPoint(100);
    }, &place);
    Say("row: spectrum player " + std::to_string(setup.player) + " place=" + std::to_string(place) + " tick=" + std::to_string(tick));
}

std::string NameSaid(const char *name, std::size_t size) {
    std::string said;
    for (std::size_t i = 0; i < size && name[i] != 0; ++i) {
        said += name[i] > ' ' && name[i] < 0x7F && name[i] != ';' && name[i] != ':' && name[i] != '/' ? name[i] : '_';
    }
    return said.empty() ? "-" : said;
}

// "<item>/<points or, of a spectrum, what it takes>/<its ten values>/<its own name>" of a weapon, a spectrum, a Ridepod part or a boiled fish; else nothing.
std::string WorkOf(const CGameDataUsed &item) {
    const auto values = [](const s16 *two, const s16 *eight) {
        std::string said;
        for (int i = 0; i < 10; ++i) {
            said += (i > 0 ? "," : "") + std::to_string(i < 2 ? two[i] : eight[i - 2]);
        }
        return said;
    };
    const std::string no = std::to_string(item.item_no) + "/";
    switch (item.used_type) {
        case USED_ITEM_TYPE_WEAPON: {
            const WEAPON_USED &weapon = item.data.weapon;
            return no + std::to_string(weapon.fusion_point) + "/" + values(weapon.status, weapon.attribute) + "/" + NameSaid(weapon.name, sizeof weapon.name);
        }
        case USED_ITEM_TYPE_ATTACH: {
            const ATTACH_USED &attach = item.data.attach;
            return item.item_no != ITEM_ID_SPECTOL ? "" : no + std::to_string(attach.spectol_value) + "/" + values(attach.status, attach.attribute) + "/" + NameSaid(attach.name, sizeof attach.name);
        }
        case USED_ITEM_TYPE_ROBO_PART: return no + "0/0/" + NameSaid(item.data.robopart.name, sizeof item.data.robopart.name);
        case USED_ITEM_TYPE_BOILED: return no + "0/" + std::to_string(item.data.boiled.value) + "/" + NameSaid(item.data.boiled.name, sizeof item.data.boiled.name);
        default: return "";
    }
}

// The commands an item's list offers, while it is up, by number (ITEM_MENU_COMMAND), one that cannot be chosen with an x.
std::string CommandsOf(const CMenuItemInfo &page) {
    std::string said;
    for (int i = 0; page.mode == MENU_ASK_MODE_ITEM_COMMAND && page.step == 0 && i < page.ask_para.cmd_num && i < 8; ++i) {
        said += (i > 0 ? "," : " cmds=") + std::to_string(page.ask_para.cmd_msg[i] - ITEM_MENU_COMMAND_MSG_BASE) + (page.ask_para.cmd_color[i] == 0x80202020 ? "x" : "");
    }
    return said;
}

// The name's page while it is up: " entry=<its mode>/<0 its buttons, 1 its letters>/<the button>/<its message>/<the name as typed>".
std::string EntryOf() {
    if (NameRegiMenuPtr == nullptr) {
        return "";
    }
    const CNameRegiMenu &entry = *NameRegiMenuPtr;
    return " entry=" + std::to_string(entry.mode) + "/" + std::to_string(entry.key_arg_no) + "/" + std::to_string(entry.command_pos) + "/" + std::to_string(entry.message_type) + "/" +
           NameSaid(entry.name, sizeof entry.name);
}

// ... and as they change: "row: works <player> tick=<t> hand=<item the player's record holds in the menu's hand> robo=<the Ridepod's name>
// bag=<place>:<WorkOf>;..."; and this copy's own item page, "row: works page tick=<t> open=<its question's mode>/<step> hand=<item> cmds=<CommandsOf> entry=<EntryOf>".
void SayWorks(int number, long long tick) {
    CUserDataManager *const user = GetUserDataMan();
    if (std::getenv("DC2_ROW_WORKS") == nullptr || user == nullptr || coop::InPass()) {
        return;
    }
    std::string now;
    InBagOf(number, [](void *arg) {
        for (int i = 0; i < GetNowBagMax(ITEM_BOARD_ALL); ++i) {
            const std::string work = WorkOf(GetUserDataMan()->used_data[i]);
            *static_cast<std::string *>(arg) += work.empty() ? "" : std::to_string(i) + ":" + work + ";";
        }
    }, &now);
    CGameDataUsed hand;
    if (const auto player = coop::PlayerNo::FromNumber(number)) {
        std::memcpy(static_cast<void *>(&hand), coop::SessionRow(*player).user.hand.data(), sizeof hand);
    }
    now = "hand=" + std::to_string(hand.item_no) + " robo=" + NameSaid(user->robo_data.name, sizeof user->robo_data.name) + " bag=" + (now.empty() ? "-" : now);
    if (now != g_row.works_said[number]) {
        g_row.works_said[number] = now;
        Say("row: works " + std::to_string(number) + " tick=" + std::to_string(tick) + " " + now);
    }
    const std::string page = "open=" + std::to_string(class_menu_item_info.mode) + "/" + std::to_string(class_menu_item_info.step) +
                             " hand=" + std::to_string(MenuCommonInfo != nullptr ? MenuCommonInfo->have_item.item_no : -1) + CommandsOf(class_menu_item_info) + EntryOf();
    if (page != g_row.works_page_said) {
        g_row.works_page_said = page;
        Say("row: works page tick=" + std::to_string(tick) + " " + page);
    }
}

void WorksRows(long long at, long long tick) {
    for (LocalRow::Setup &setup : g_row.spectrums) {
        if (!setup.done && at >= setup.tick) {
            MakeSpectrum(setup, tick);
        }
    }
    if (g_row.seated == 0) {
        SayWorks(0, tick);
    }
    for (int number = 1; number <= g_row.seated; ++number) {
        SayWorks(number, tick);
    }
}
