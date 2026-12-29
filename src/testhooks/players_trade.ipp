// players_trade.ipp: the hero trade's lines (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-15.
// The hero trade's lines (test_hero_trade.py), each when what it says changed: a player's Roster hero, the hero its body
// was last loaded as, its ask, the ask to it, and its counts; and what this copy drew of the boxes.
// LOCAL, lifetime: process. The trade's lines last said (each is said again when it changes): the test's own.
struct TradeSaid {
    std::string player[coop::kMaxPlayers];
    std::string made[coop::kMaxPlayers]; // what each body is made of (BodyMade)
    std::string box;
    long        flash[coop::kMaxPlayers]{}; // ticks the player's body showed the hero change's white pulse
};
// Whether a body shows the hero change's white pulse (PortStepQuickChangeEffect: the last flash slot, white, 48 frames).
bool ChangeFlashOn(const CActionChara *body) {
    const CPalletAnime &fade = body->pallet[ACTION_PALLET_MAX - 1];
    return fade.duration == 48 && fade.red == 0xFF && fade.green == 0xFF && fade.blue == 0xFF && fade.elapsed < fade.duration;
}
TradeSaid g_trade_said;

// Each hero's record has the next outfit of its kind on: the step loads the body from it.
void OutfitsOn(long long tick) {
    for (const int hero : {USER_CHARA_MAX, USER_CHARA_MONICA}) {
        CGameDataUsed &worn = GetUserDataMan()->chara_data[hero].equip[CHARA_EQUIP_CLOTHES];
        const int      was = worn.item_no, kind = GetItemDataType(was);
        for (int item = was + 1; item < was + 100; ++item) {
            if (GetItemDataType(item) == kind && ItemFilePath(item, 0)) {
                worn.item_no = static_cast<decltype(worn.item_no)>(item);
                break;
            }
        }
        Say("row: outfit hero=" + std::to_string(hero) + " tick=" + std::to_string(tick) + " was=" + std::to_string(was) + " now=" + std::to_string(static_cast<int>(worn.item_no)));
    }
}

// ... at that tick (DC2_ROW_OUTFITS=<tick>; test_trade_colours.py).
void NextOutfits(long long tick) {
    if (const char *const at = std::getenv("DC2_ROW_OUTFITS"); at != nullptr && std::atoll(at) == tick) {
        OutfitsOn(tick);
    }
}

void TradeLines(long long tick) {
    NextOutfits(tick);
    std::string *said = g_trade_said.player;
    std::string &box_said = g_trade_said.box;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (!coop::roster::In(player)) {
            continue;
        }
        const auto character = coop::roster::CharacterOf(player);
        const auto own = coop::trade::AskOf(player);
        const auto to = coop::trade::AskTo(player);
        const auto counts = coop::trade::CountsOf(player);
        const CActionChara *body = coop::BodyOf(player);
        if (body != nullptr && ChangeFlashOn(body)) {
            ++g_trade_said.flash[player.row()];
        }
        char line[240];
        std::snprintf(line, sizeof line, " hero=%d body=%d asks=%d asked_by=%d made=%u refused=%u cancelled=%u traded=%u due=%d flash=%ld bank=%08x",
                      character ? character->number() : -1, coop::BodyChrOf(player), own ? own->asked.number() : 0, to ? to->asker.number() : 0,
                      counts.asked, counts.refused, counts.cancelled, counts.traded, coop::trade::DueNow() ? 1 : 0,
                      g_trade_said.flash[player.row()], body != nullptr ? static_cast<unsigned>(body->sound_info.se_bank) : 0xFFFFFFFFu);
        if (said[player.row()] != line) {
            said[player.row()] = line;
            Say("row: trade " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + line);
        }
        if (const std::string made = std::getenv("DC2_ROW_MADE") != nullptr ? coop::BodyMade(player) : ""; made != g_trade_said.made[player.row()]) {
            g_trade_said.made[player.row()] = made; // (DC2_ROW_MADE=1: test_trade_colours.py)
            Say("row: made " + std::to_string(player.number()) + " tick=" + std::to_string(tick) + " " + made);
        }
    }
    const coop::TradeShown &shown = coop::TradeBoxesShown();
    const auto              view = coop::ViewPlayer();
    std::string             text = shown.text;
    for (char &c : text) {
        c = c == '\n' ? '/' : c;
    }
    char line[320];
    std::snprintf(line, sizeof line, " view=%d waiting=%d question=%d choice=%d box=%.0f,%.0f,%.0f,%.0f banners=%ld banner=%d refused_sounds=%ld text=%s",
                  view ? view->number() : 0, shown.waiting ? 1 : 0, shown.question ? 1 : 0, shown.choice, shown.x, shown.y, shown.w,
                  shown.h, shown.banners, shown.banner_chr, shown.refused_sounds, text.c_str());
    if (box_said != line) {
        box_said = line;
        Say("row: tradebox tick=" + std::to_string(tick) + line);
    }
}
