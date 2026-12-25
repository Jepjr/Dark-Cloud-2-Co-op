// players_bags.ipp: the bags file beside a save, read, and written as older builds wrote it (part of players_row.cpp, included in place: no unit of its own). Jep, 2026-12-23.
std::filesystem::path BagsFile(const std::filesystem::path &save) {
    std::filesystem::path path = save;
    path += ".coop-bags";
    return path;
}

// " counter=<c> size=<n>" of a bags file as it is on the disk (-1: none, or too short for its counter).
std::string BagsFileText(const std::filesystem::path &path) {
    std::error_code    error;
    const auto         size = std::filesystem::file_size(path, error);
    std::ifstream      file(path, std::ios::binary);
    char               magic[8]{};
    unsigned long long counter = 0;
    const bool         read = !error && file.read(magic, sizeof magic) && file.read(reinterpret_cast<char *>(&counter), sizeof counter);
    return " counter=" + (read ? std::to_string(counter) : std::string("-1")) + " size=" + (error ? std::string("-1") : std::to_string(size));
}

// A bags file (players bags.cpp TakeBags) as builds before this one wrote it.
constexpr std::size_t kBagsHead = 8 + 8 + coop::PlayerUserData::kProfileBytes, kBagHead = coop::PlayerUserData::kProfileBytes + 4;
constexpr std::size_t kBagBoard = static_cast<std::size_t>(coop::PlayerUserData::kPlaces) * sizeof(CGameDataUsed);
constexpr std::size_t kBagAquarium = coop::PlayerUserData::kAquariumBytes;
// The end of the part at `at`: its number, of four bytes, then that many of `size` bytes each; 0: past the file's end.
std::size_t PartEnd(const std::string &bytes, std::size_t at, std::size_t size) {
    std::uint32_t count = 0;
    if (at + sizeof count > bytes.size()) {
        return 0;
    }
    std::memcpy(&count, bytes.data() + at, sizeof count);
    return count <= (bytes.size() - at - sizeof count) / size ? at + sizeof count + count * size : 0;
}
// A bags file's head and its bags with what stands past `keep_head` and `keep_bag` in each left out, `head` and `bag` long as it is; at: past the last bag.
bool Shorter(const std::string &bytes, std::size_t head, std::size_t keep_head, std::size_t bag, std::size_t keep_bag, std::string &out, std::size_t &at) {
    std::uint32_t bags = 0;
    if (bytes.size() < head) {
        return false;
    }
    std::memcpy(&bags, bytes.data() + kBagsHead, sizeof bags);
    if ((bytes.size() - head) / bag < bags) {
        return false;
    }
    out = bytes.substr(0, keep_head);
    at = head;
    for (std::uint32_t i = 0; i < bags; ++i, at += bag) {
        out += bytes.substr(at, keep_bag);
    }
    return true;
}
constexpr std::size_t kHeadOfFour = kBagsHead + 12 + 5 + kBagAquarium, kBagOfFour = kBagHead + kBagBoard + kBagAquarium;
// A bags file of 6 made one of 5, as a build before the hero each profile played last wrote it (s10-items-away): that byte left out, the record's
// profile's after the aquarium beside it, each bag's after its own, and the items on their way, last. False: not a whole file of 6.
bool BagsOfFive(std::string &bytes) {
    std::string five;
    std::size_t at = 0;
    if (bytes.compare(0, 8, "DC2BAGS6") != 0 || !Shorter(bytes, kHeadOfFour + 1, kHeadOfFour, kBagOfFour + 1, kBagOfFour, five, at)) {
        return false;
    }
    const std::size_t keys = PartEnd(bytes, at, sizeof(std::int16_t)), paid = keys != 0 ? PartEnd(bytes, keys, 1) : 0;
    if (paid == 0) {
        return false;
    }
    bytes = "DC2BAGS5" + five.substr(8) + bytes.substr(at, paid - at); // (the world's key items, what was paid)
    return true;
}
// One of 5 (or this build's) made one of 4, as a build before what was paid (s10-unique-made-apart): that left out. False: not a whole file of 5.
bool BagsOfFour(std::string &bytes) {
    BagsOfFive(bytes); // (this build's file: that first)
    std::string four;
    std::size_t at = 0;
    if (bytes.compare(0, 8, "DC2BAGS5") != 0 || !Shorter(bytes, kHeadOfFour, kHeadOfFour, kBagOfFour, kBagOfFour, four, at)) {
        return false;
    }
    const std::size_t keys = PartEnd(bytes, at, sizeof(std::int16_t));
    if (keys == 0) {
        return false;
    }
    bytes = "DC2BAGS4" + four.substr(8) + bytes.substr(at, keys - at);
    return true;
}
// One of 4 (or this build's) made one of 3, as a build before each profile's own aquarium wrote it: the aquarium beside the record's (after the
// header) and each bag's own (after its board) left out. False: not a whole file of 4.
bool BagsOfThree(std::string &bytes) {
    BagsOfFour(bytes); // (this build's file: that first)
    std::string three;
    std::size_t at = 0;
    if (bytes.compare(0, 8, "DC2BAGS4") != 0 || !Shorter(bytes, kHeadOfFour, kBagsHead + 12, kBagOfFour, kBagHead + kBagBoard, three, at)) {
        return false;
    }
    bytes = "DC2BAGS3" + three.substr(8) + bytes.substr(at); // (the world's key items)
    return true;
}

std::string ReadWhole(const std::filesystem::path &path) {
    std::ifstream   file(path, std::ios::binary);
    std::error_code none;
    std::string     bytes(file ? static_cast<std::size_t>(std::filesystem::file_size(path, none)) : 0, '\0');
    file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

// DC2_ROW_SAVES kind 19: the autosave's bags file as a build before the own aquariums wrote it (s10-aquarium-setting).
void BagsAsThree(const std::filesystem::path &path) {
    std::string bytes = ReadWhole(path);
    if (!BagsOfThree(bytes)) {
        Say("row: bags of three: not a whole file of this build's");
        return;
    }
    FilesWrite(path, bytes.data(), bytes.size(), true);
    Say("row: bags of three" + BagsFileText(path));
}

// DC2_ROW_SAVES kinds 26 and 21: ... as a build before the hero each profile played last wrote it (5), and before what was paid (4).
void BagsBefore(const std::filesystem::path &path, bool four) {
    std::string       bytes = ReadWhole(path);
    const std::string name = four ? "four" : "five";
    if (!(four ? BagsOfFour(bytes) : BagsOfFive(bytes))) {
        Say("row: bags of " + name + ": not a whole file of this build's");
        return;
    }
    FilesWrite(path, bytes.data(), bytes.size(), true);
    Say("row: bags of " + name + BagsFileText(path));
}

// The autosave's bags file as one from before the key items' list (players bags.cpp TakeBags: its header, its bags, the list), with more
// items in its first bag: DC2_ROW_OLD_BAG.
void OlderBags(const std::filesystem::path &path) {
    constexpr std::size_t kHead = kBagsHead;
    constexpr std::size_t kBoard = kBagBoard;
    std::string           bytes = ReadWhole(path);
    if (bytes.compare(0, 8, "DC2BAGS6") == 0 && !BagsOfThree(bytes)) { // (this build's file: its aquariums out first)
        Say("row: bags older: no bag in the file");
        return;
    }
    std::uint32_t bags = 0;
    if (bytes.size() >= kHead + 12) {
        std::memcpy(&bags, bytes.data() + kHead, sizeof bags);
    }
    const std::size_t end = kHead + 12 + bags * (kBagHead + kBoard);
    if (bags == 0 || bytes.size() < end) {
        Say("row: bags older: no bag in the file");
        return;
    }
    bytes.resize(end);
    std::memcpy(bytes.data(), "DC2BAGS2", 8);
    std::vector<CGameDataUsed> board(coop::PlayerUserData::kPlaces);
    char *const                at = bytes.data() + kHead + 12 + kBagHead;
    std::memcpy(static_cast<void *>(board.data()), at, kBoard);
    for (const char *text = std::getenv("DC2_ROW_OLD_BAG"); text != nullptr && *text;) {
        int item_no = 0, count = 0;
        std::sscanf(text, "%d:%d", &item_no, &count);
        for (CGameDataUsed &place : board) {
            while (count > 0 && (place.item_no <= 0 || (place.item_no == item_no && place.CheckStackRemain() > 0)) &&
                   GetUserDataMan()->CopyGameData(&place, item_no) != 0) {
                --count;
            }
        }
        text = std::strchr(text, ';');
        text = text != nullptr ? text + 1 : nullptr;
    }
    std::memcpy(at, static_cast<const void *>(board.data()), kBoard);
    FilesWrite(path, bytes.data(), bytes.size(), true);
    Say("row: bags older" + BagsFileText(path));
}

// What each player's own menu has off its bag, as every copy's step has it: the hand's item, one on its way, the one Spectrumise set aside (0: none).
int ItemIn(const std::array<unsigned char, coop::PlayerUserData::kPlaceBytes> &place) {
    CGameDataUsed item;
    std::memcpy(static_cast<void *>(&item), place.data(), sizeof item);
    return item.item_no;
}

bool AnyAside() {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (ItemIn(coop::SessionRow(player).user.aside) > 0) {
            return true;
        }
    }
    return false;
}

// DC2_ROW_BAG_ORDER=<n>: how player n's bag stands on this copy, by its item numbers place by place, when it changes (over a link by its frame: a copy with its own menu open has more ticks than frames).
void BagOrderLine(long long tick) {
    const auto player = coop::PlayerNo::FromNumber(g_row.bag_order);
    if (!player || coop::BodyOf(*player) == nullptr) {
        return;
    }
    std::string now;
    coop::WithBagInGame(*player, [](void *arg) {
        CUserDataManager *user = GetUserDataMan();
        std::string      &text = *static_cast<std::string *>(arg);
        unsigned          all = 2166136261u;
        for (int i = 0; i < user->GetItemBoardMaxNum(ITEM_BOARD_MAIN); ++i) {
            const int item = user->used_data[i].item_no;
            all = (all ^ static_cast<unsigned>(item)) * 16777619u;
            text += i < 8 ? (i > 0 ? "," : "") + std::to_string(item) : "";
        }
        text += " all=" + std::to_string(all);
    }, &now);
    if (std::exchange(g_row.bag_order_said, now) != now) {
        const coop::link::Now link_now = coop::link::Status();
        Say("row: bag order " + std::to_string(player->number()) + " frame=" + std::to_string(link_now.linked && link_now.ran ? static_cast<long long>(link_now.next) : tick) + " first=" + now);
    }
}

void MenuHoldsLines(long long tick) {
    for (coop::PlayerNo player : coop::AllPlayers()) {
        const coop::PlayerUserData &user = coop::SessionRow(player).user;
        int                         way = 0;
        for (const coop::PlayerUserData::Flight &flight : user.flights) {
            way = flight.active != 0 ? ItemIn(flight.item) : way;
        }
        const std::string now = "hand=" + std::to_string(ItemIn(user.hand)) + " way=" + std::to_string(way) + " aside=" + std::to_string(ItemIn(user.aside));
        std::string      &said = g_row.menu_holds[player.row()];
        if (now != said && !(said.empty() && now == "hand=0 way=0 aside=0")) {
            said = now;
            Say("row: menu holds " + std::to_string(player.number()) + " " + now + " tick=" + std::to_string(tick));
        }
    }
}
