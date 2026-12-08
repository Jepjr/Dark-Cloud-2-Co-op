// views_carried.ipp: every player's battle view as an anchor carries it, included in bodies.cpp (and in mod-selftest.cpp, on a stand-in of the game's).
// Jep, 2026-12-24.
//
// Every field goes as the giver has it (the poison and regeneration counts and the sword's charges are the step's own); the four addresses go as
// whether each is none. One that is not is this copy's record's, by the game's own SetChrNo. A player who left has a view of zeros, its hit points
// at no address, until a body of its stands here (swap ResetPlayer): in again by a town, it is summed so, and a comer must have it so.

constexpr unsigned    kViewBound = 1, kNoData = 2, kNoItem = 4, kNoEquip = 8, kNoHp = 16; // (bound: a routine of the giver's has it; else no more is read)
constexpr std::size_t kCarriedView = 1 + sizeof(CBattleCharaInfo);
constexpr std::size_t kViewsCarried = kMaxPlayers * kCarriedView;

void PutAddresses(CBattleCharaInfo &into, const CBattleCharaInfo &from, unsigned none) {
    into.chara_data = from.chara_data;
    if ((none & kNoData) != 0) {
        into.chara_data.any = nullptr;
    }
    into.active_item = (none & kNoItem) != 0 ? nullptr : from.active_item;
    into.equip = (none & kNoEquip) != 0 ? nullptr : from.equip;
    into.hp = (none & kNoHp) != 0 ? nullptr : from.hp;
}

struct CarriedView {
    unsigned         marks = 0;
    CBattleCharaInfo view;
};
CarriedView ViewIn(const unsigned char *views, PlayerNo player) {
    CarriedView          carried;
    const unsigned char *at = views + static_cast<std::size_t>(player.row()) * kCarriedView;
    carried.marks = at[0];
    std::memcpy(static_cast<void *>(&carried.view), at + 1, sizeof carried.view);
    return carried;
}

std::vector<unsigned char> ViewsCarried() {
    std::vector<unsigned char> bytes;
    for (PlayerNo player : AllPlayers()) {
        CBattleCharaInfo view;
        unsigned         marks = 0;
        if (const auto *now = swap::ValueAt(player, &BattleParamater)) {
            std::memcpy(static_cast<void *>(&view), now, sizeof view);
            marks = kViewBound | (view.chara_data.any == nullptr ? kNoData : 0) | (view.active_item == nullptr ? kNoItem : 0) | (view.equip == nullptr ? kNoEquip : 0) |
                    (view.hp == nullptr ? kNoHp : 0);
        }
        PutAddresses(view, view, kNoData | kNoItem | kNoEquip | kNoHp); // (no address of this process goes to another)
        const auto *at = reinterpret_cast<const unsigned char *>(&view);
        bytes.push_back(static_cast<unsigned char>(marks));
        bytes.insert(bytes.end(), at, at + sizeof view);
    }
    return bytes;
}

bool ViewsFit(const unsigned char *views) {
    for (PlayerNo player : AllPlayers()) {
        const CarriedView carried = ViewIn(views, player);
        const bool        bound = (carried.marks & kViewBound) != 0;
        if (carried.marks > (kViewBound | kNoData | kNoItem | kNoEquip | kNoHp) || (!bound && carried.marks != 0) ||
            (bound && (carried.view.chr_no < USER_CHARA_MAX || carried.view.chr_no > USER_CHARA_MONSTER))) {
            return false;
        }
    }
    return true;
}

// Into every player's view, one who is out too, after its values (swap TakeValues): the two time statics SetChrNo clears stay as given.
// The twin anchor-view-built: a view as SetChrNo makes it alone, its counts and charges none, every address found.
void TakeViews(const unsigned char *views) {
    constexpr const char *kTimes[] = {"BattleParamater_Time", "BattleParamater_TimeBand"};
    for (PlayerNo player : AllPlayers()) {
        const CarriedView carried = ViewIn(views, player);
        if ((carried.marks & kViewBound) == 0) {
            continue;
        }
        const bool holds = swap::Holds(player);
        if (!holds) {
            swap::EnterView(player);
        }
        unsigned char kept[std::size(kTimes)][4] = {}; // (a float and an int)
        for (std::size_t i = 0; i < std::size(kTimes); ++i) {
            if (const unsigned char *time = swap::LiveNamed(player, kTimes[i])) {
                std::memcpy(kept[i], time, sizeof kept[i]);
            }
        }
        BattleParamater.Initialize();
        BattleParamater.SetChrNo(carried.view.chr_no);
        if (const CBattleCharaInfo made = BattleParamater; !SwitchOn(TestSwitch::kAnchorViewBuilt)) {
            BattleParamater = carried.view;
            PutAddresses(BattleParamater, made, carried.marks);
        }
        for (std::size_t i = 0; i < std::size(kTimes); ++i) {
            if (unsigned char *time = swap::LiveNamed(player, kTimes[i])) {
                std::memcpy(time, kept[i], sizeof kept[i]);
            }
        }
        if (!holds) {
            swap::Leave(player, false);
        }
        swap::OwnAs(player, "BattleParamater", "active_chr_no");
    }
}
