// own_words.cpp: see own_words.hpp. Jep, 2026-12-15.
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/snapshot.hpp"

using coop::state::KeptWord;
using coop::state::SetRanges;
using coop::state::SideReader;
using coop::state::SideWriter;

namespace {

enum Own : std::uint32_t { kTexture = 1, kMessages = 2, kSoundBank = 3, kRooms = 4, kLedger = 5, kMotion = 6 };

struct Word {
    std::uint64_t at, mask;
};
struct Thing {
    std::uint32_t     kind;
    std::uint64_t     at;
    std::string       key;
    std::vector<Word> words; // the same count for a kind
    bool              stand_in = false; // a texture without its pixels here (own_textures.hpp): none of its words is another copy's
};

constexpr std::uint32_t kStandIn = 1u << 31; // in a thing's own words: the giver's is a stand-in
constexpr std::uint64_t kWhole = ~std::uint64_t{0};
// A texture's TEX0: TBP0 (bits 0 to 13) and CBP (37 to 50) hold the key this copy's texture registry gave it (mg_texture.cpp Register).
constexpr std::uint64_t kTex0Key = 0x3FFFull | (0x3FFFull << 37);

// LOCAL, lifetime: process. Where a window's message table was put (its own two fields), and each table's key, made once.
[[clang::no_destroy]] std::vector<const dc2::text::MessageTable *> g_holders; // (never destroyed, this and the next: a static arena's end asks MainStackBegun)
[[clang::no_destroy]] std::map<std::uint64_t, std::string> g_tables; // LOCAL, lifetime: process. By the table's address, which the game never frees.
// A motion set by its anchor, and its key as made for the registration of that stamp (character_motion.cpp Register gives each its own, and
// its actions never change after).
struct MotionSet {
    const Mot_List *anchor;
    std::uint32_t   stamp = 0;
    std::string     key;
};
std::vector<MotionSet> g_motions; // LOCAL, lifetime: process. Every motion set registered here (a live one: MotionKeys).

std::uint64_t At(const void *address) {
    return reinterpret_cast<std::uintptr_t>(address);
}

std::uint64_t Read(std::uint64_t at) {
    std::uint64_t value = 0;
    std::memcpy(&value, reinterpret_cast<const void *>(at), sizeof value);
    return value;
}

std::uint64_t Mix(std::uint64_t hash, std::uint64_t value) {
    return (hash ^ value) * 0x100000001b3ull;
}

template <typename... T>
std::string Said(const char *format, T... values) {
    char line[200];
    std::snprintf(line, sizeof line, format, values...);
    return line;
}

// A table's file whatever its language: the numbers of the messages it has.
std::string TableKey(const dc2::text::MessageTable &table) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    int           count = 0;
    for (int id = 0; id < 0x10000; ++id) {
        if (!table.Line(id).empty()) {
            hash = Mix(hash, static_cast<std::uint64_t>(id));
            count++;
        }
    }
    return Said("messages %d:%016llx", count, static_cast<unsigned long long>(hash));
}

// This copy's tables of the files every place has loaded (the system's, the sentences', the menu's), by their keys: what a menu opened
// on the giver's copy alone named, its windows lying on after it.
std::map<std::string, std::uint64_t> PlaceTables() {
    std::map<std::string, std::uint64_t> out;
    for (const dc2::text::MessageTable &table : {GetSystemMesBuffer(), GetSysMesBuffer(), GetMenuMainMessageBuffer()}) {
        if (table != nullptr) {
            out.emplace(TableKey(table), Read(At(&table)));
        }
    }
    return out;
}

// The words of an object equal to value (a private field whose value a public one shares).
std::vector<Word> WordsOf(const void *object, std::size_t size, std::uint64_t value) {
    std::vector<Word> out;
    for (std::size_t at = 0; at + 8 <= size; at += 8) {
        if (Read(At(object) + at) == value) {
            out.push_back({At(object) + at, kWhole});
        }
    }
    return out;
}

template <typename Fn>
void EachMap(Fn fn) {
    CScene *scene = GetMainScene();
    for (std::size_t i = 0; scene != nullptr && i < std::size(scene->map); ++i) {
        CMap *map = scene->map[i].map;
        if (map != nullptr && map->resource_dependencies != nullptr) {
            fn(scene->map[i], *map);
        }
    }
}

// A motion set registered here and live, by its actions (names and lengths, in order); none: empty. The registration's stamp lies in
// the anchor (character_motion.cpp Register, unk_1C), a number of this process's count of registrations, and a pose finds no set whose
// stamp is another (Lookup: it forgets the set), so the body stops where the put left it. Read while every anchor carries this copy's stamp.
std::string MotionKey(const Mot_List *anchor) {
    tagMOTION_TYPE motion{};
    motion.motion_list = const_cast<Mot_List *>(anchor);
    const std::span<const character_motion::Action> actions = character_motion::Actions(motion);
    if (actions.empty()) {
        return {};
    }
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (const character_motion::Action &action : actions) {
        for (const char c : action.name) {
            hash = Mix(hash, static_cast<unsigned char>(c));
        }
        hash = Mix(Mix(hash, static_cast<std::uint32_t>(action.base)), static_cast<std::uint64_t>(action.duration * 1000.0f));
    }
    return Said("motion set %zu:%016llx", actions.size(), static_cast<unsigned long long>(hash));
}

// The word that holds an anchor's stamp, and the stamp's bits in it.
Word StampWord(const Mot_List *anchor) {
    const std::uint64_t at = At(anchor->unk_1C);
    return {at & ~std::uint64_t{7}, std::uint64_t{0xFFFFFFFFu} << ((at & 7) * 8)};
}

// Every live motion set with its key; those forgotten, their arena handed out again, go. How many keys were made now.
std::size_t MotionKeys(bool afresh) {
    std::size_t made = 0;
    std::erase_if(g_motions, [&](MotionSet &set) {
        tagMOTION_TYPE motion{};
        motion.motion_list = const_cast<Mot_List *>(set.anchor);
        if (character_motion::Actions(motion).empty()) { // (asked first: it reads the anchor only while that memory is its own)
            return true;
        }
        std::uint32_t stamp = 0;
        std::memcpy(&stamp, set.anchor->unk_1C, sizeof stamp);
        if (afresh || set.key.empty() || set.stamp != stamp) {
            set.stamp = stamp;
            set.key = MotionKey(set.anchor);
            made++;
        }
        return false;
    });
    return made;
}

// A texture's words, in the order a set's own bits count them.
std::vector<Word> TextureWords(const mgCTexture &texture) {
    std::vector<Word> out{{At(&texture.tex0_bits), kTex0Key}};
    for (const auto &image : texture.image) {
        out.push_back({At(&image), kWhole});
    }
    out.push_back({At(&texture.clut), kWhole});
    return out;
}

// One thing of a giver's own words, as OwnWordsTake writes it: a texture has where it came from after its key (an empty source: none).
struct Told {
    std::uint64_t                           kind = 0, at = 0, own = 0;
    std::string                             key;
    std::optional<coop::state::PictureFrom> from;
};
Told ReadTold(SideReader &in) {
    Told out;
    out.kind = in.Word();
    out.at = in.Word();
    out.own = in.Word();
    out.key = in.Text();
    if (out.kind == kTexture) {
        coop::state::PictureFrom from;
        from.source = in.Text();
        if (!from.source.empty()) {
            from.name = in.Text();
            from.picture = static_cast<std::int32_t>(in.Word());
            from.group = static_cast<std::int32_t>(in.Word());
            out.from = std::move(from);
        }
    }
    return out;
}

std::vector<Thing> Things(const SetRanges &set, coop::state::WordsTook *took = nullptr, bool afresh = false) {
    std::vector<Thing> out;
    const std::size_t  made = MotionKeys(afresh);
    if (took != nullptr) {
        *took = {g_motions.size(), made};
    }
    for (const MotionSet &motion : g_motions) {
        if (set.Holds(motion.anchor)) {
            out.push_back({kMotion, At(motion.anchor), motion.key, {StampWord(motion.anchor)}});
        }
    }
    for (int i = 0; mgTexManager.texture_buf != nullptr && i < mgTexManager.texture_max; ++i) {
        const mgCTexture &texture = mgTexManager.texture_buf[i];
        if (texture.block < 0 || texture.name[0] == '\0' || coop::state::OwnTexture(&texture)) { // (an own menu's: in no state)
            continue;
        }
        Thing thing{kTexture, At(&texture), coop::state::TextureKey(texture), TextureWords(texture)};
        thing.stand_in = coop::state::StandIn(texture);
        out.push_back(std::move(thing));
    }
    for (const dc2::text::MessageTable *holder : g_holders) { // (a window gone, its memory another's: no table's address there)
        const auto table = set.Holds(holder) ? g_tables.find(Read(At(holder))) : g_tables.end();
        if (table != g_tables.end()) {
            out.push_back({kMessages, At(holder), table->second, {{At(holder), kWhole}}});
        }
    }
    if (CharaSndBuffer != nullptr) { // (a bank's file begins with its name)
        out.push_back({kSoundBank, At(&CharaSndBuffer), Said("sound bank %.60s", reinterpret_cast<const char *>(CharaSndBuffer)), {{At(&CharaSndBuffer), kWhole}}});
    }
    if (AutoMapGen.room_info != nullptr) {
        std::uint64_t hash = 0xcbf29ce484222325ull;
        for (int i = 0; i < AutoMapGen.room_info_num; ++i) {
            const AUTOMAP_ROOM_INFO &room = AutoMapGen.room_info[i];
            for (const int value : {room.id, room.w, room.h, room.fixed, room.rate}) {
                hash = Mix(hash, static_cast<std::uint32_t>(value));
            }
        }
        out.push_back({kRooms, At(&AutoMapGen), Said("rooms %d:%016llx", AutoMapGen.room_info_num, static_cast<unsigned long long>(hash)),
                       WordsOf(&AutoMapGen, sizeof AutoMapGen, At(AutoMapGen.room_info))});
    }
    EachMap([&](const CSceneMap &slot, const CMap &map) {
        Thing thing{kLedger, At(&map), "map ledger", WordsOf(&slot, sizeof slot, At(map.resource_dependencies))};
        thing.words.push_back({At(&map.resource_dependencies), kWhole});
        out.push_back(std::move(thing));
    });
    return out;
}

// Which of a thing's words are this copy's own now: a key always, a pointer when it leads out of the set.
std::uint32_t OwnOf(const SetRanges &set, const Thing &thing) {
    std::uint32_t own = 0;
    for (std::size_t i = 0; i < thing.words.size(); ++i) {
        const std::uint64_t value = Read(thing.words[i].at);
        if (thing.words[i].mask != kWhole || (value != 0 && !set.Holds(value))) {
            own |= 1u << i;
        }
    }
    return own;
}

} // namespace

coop::state::SetRanges::SetRanges(const std::vector<Region> &regions) {
    for (const Region &region : regions) {
        ranges_.emplace_back(At(region.start), At(region.start) + region.size);
    }
    std::sort(ranges_.begin(), ranges_.end());
}

bool coop::state::SetRanges::Holds(std::uint64_t address) const {
    const auto next = std::upper_bound(ranges_.begin(), ranges_.end(), std::pair<std::uint64_t, std::uint64_t>(address, UINT64_MAX));
    return next != ranges_.begin() && address < std::prev(next)->second;
}

void coop::state::OwnWordsAhead() {
    MotionKeys(false);
}

coop::state::WordsTook coop::state::OwnWordsTake(const SetRanges &set, SideWriter &out, bool afresh) {
    WordsTook                took;
    const std::vector<Thing> things = Things(set, &took, afresh);
    out.Word(things.size());
    for (const Thing &thing : things) {
        out.Word(thing.kind);
        out.Word(thing.at);
        out.Word(OwnOf(set, thing) | (thing.stand_in ? kStandIn : 0));
        out.Text(thing.key);
        if (thing.kind == kTexture) {
            const auto from = coop::state::PictureFromOf(reinterpret_cast<const mgCTexture *>(static_cast<std::uintptr_t>(thing.at)));
            out.Text(from ? from->source : std::string());
            if (from) {
                out.Text(from->name);
                out.Word(static_cast<std::uint32_t>(from->picture));
                out.Word(static_cast<std::uint32_t>(from->group));
            }
        }
    }
    using Entry = dc2::world::MapResourceDependency;
    static_assert(std::is_trivially_copyable_v<Entry>);
    std::size_t maps = 0;
    EachMap([&](const CSceneMap &, const CMap &) { maps++; });
    out.Word(maps);
    EachMap([&](const CSceneMap &, const CMap &map) {
        out.Word(At(&map));
        out.Word(map.resource_dependencies->size());
        out.Bytes(map.resource_dependencies->data(), map.resource_dependencies->size() * sizeof(Entry));
    });
    return took;
}

std::vector<coop::state::GiverTexture> coop::state::TexturesOf(SideReader in) {
    std::vector<GiverTexture> out;
    for (std::size_t left = in.Count(32); left > 0 && in.ok; --left) {
        Told one = ReadTold(in);
        if (one.kind == kTexture) {
            out.push_back({one.at, std::move(one.key), (one.own & kStandIn) != 0, std::move(one.from)});
        }
    }
    return out;
}

void coop::state::OwnWordsCheck(const SetRanges &set, SideReader &in, LeftOut &left_out, std::vector<KeptWord> &kept, std::vector<std::string> &refused,
                                PicturesMade &pictures, const PicturesAhead *ahead) {
    const SideReader start = in;
    bool             asked = false;
    std::map<std::pair<std::uint64_t, std::uint64_t>, Thing> here;
    for (Thing &thing : Things(set)) {
        const std::pair<std::uint64_t, std::uint64_t> at{thing.kind, thing.at};
        here.insert_or_assign(at, std::move(thing));
    }
    // The file the last character's sounds were read from: asked for by the Enter that follows its Load and by nothing later, so each copy's
    // is its own last one, whatever it is (by reading: a giver between the two would leave this copy without that bank).
    kept.push_back({At(&CharaSndBuffer), kWhole, At(CharaSndBuffer)});
    std::map<std::string, std::uint64_t> tables; // (made at the first window asked for)
    for (std::size_t left = in.Count(32); left > 0 && in.ok; --left) {
        const Told          told = ReadTold(in);
        const std::uint64_t kind = told.kind, at = told.at, own = told.own;
        const std::string  &key = told.key;
        if (own == 0 || kind == kSoundBank) {
            continue;
        }
        const auto found = here.find({kind, at});
        if (kind == kMessages && (found == here.end() || found->second.key != key)) { // (a window made on the giver's copy alone)
            if (tables.empty()) {
                tables = PlaceTables();
            }
            const auto table = tables.find(key);
            if (table != tables.end() && at % 8 == 0 && set.Holds(at)) {
                kept.push_back({at, kWhole, table->second});
                continue;
            }
        }
        if (found == here.end() || found->second.key != key) {
            if (kind == kTexture && !std::exchange(asked, true)) { // (all of them at once, at the first: they are in each other's way)
                pictures.due = PicturesCheck(TexturesOf(start), ahead);
            }
            if (kind == kTexture && std::any_of(pictures.due.begin(), pictures.due.end(), [&](const PictureDue &due) { return due.at == at; })) {
                pictures.own.emplace_back(at, own);
                continue;
            }
            if (kind == kMotion && coop::state::Holds(left_out.idle, at)) { // (a finished event's: no pose asks for it)
                continue;
            }
            left_out.made_in_play += kind == kMotion && coop::state::Holds(left_out.played, at) ? 1 : 0;
            refused.push_back(key + (found == here.end() ? ": this copy has nothing there" : ": this copy has " + found->second.key));
            continue;
        }
        const Thing &thing = found->second;
        const bool whole = thing.stand_in || (own & kStandIn) != 0;
        if (!whole && (own & ~std::uint64_t{OwnOf(set, thing)}) != 0) {
            refused.push_back(key + ": not loaded on this copy");
            continue;
        }
        for (std::size_t i = 0; i < thing.words.size(); ++i) {
            if (whole || (own >> i & 1) != 0) {
                kept.push_back({thing.words[i].at, thing.words[i].mask, Read(thing.words[i].at)});
            }
        }
    }
    for (std::size_t left = in.Count(16); left > 0 && in.ok; --left) {
        in.Word();
        in.Bytes(in.Count(sizeof(dc2::world::MapResourceDependency)) * sizeof(dc2::world::MapResourceDependency));
    }
}

void coop::state::OwnWordsMade(const PicturesMade &pictures, std::vector<KeptWord> &kept) {
    PicturesPut(pictures.due);
    for (const auto &[at, own] : pictures.own) {
        const std::vector<Word> words = TextureWords(*reinterpret_cast<const mgCTexture *>(static_cast<std::uintptr_t>(at)));
        for (std::size_t i = 0; i < words.size(); ++i) {
            if ((own >> i & 1) != 0) {
                kept.push_back({words[i].at, words[i].mask, Read(words[i].at)});
            }
        }
    }
}

int coop::state::OwnWordsBack(const std::vector<KeptWord> &kept, SideReader &in) {
    int changed = 0;
    for (const KeptWord &word : kept) {
        const std::uint64_t put = Read(word.at);
        const std::uint64_t value = (put & ~word.mask) | (word.value & word.mask);
        changed += value != put ? 1 : 0;
        std::memcpy(reinterpret_cast<void *>(word.at), &value, sizeof value);
    }
    for (std::size_t left = in.Count(32); left > 0; --left) {
        const Told told = ReadTold(in);
        if (told.kind == kMessages && told.own != 0) { // (its word is this copy's table now: known here as a window's from now on)
            CoopSeamMesTable(reinterpret_cast<const dc2::text::MessageTable *>(static_cast<std::uintptr_t>(told.at)));
        }
    }
    using Entry = dc2::world::MapResourceDependency;
    for (std::size_t left = in.Count(16); left > 0 && in.ok; --left) {
        const std::uint64_t  at = in.Word();
        const std::size_t    count = in.Count(sizeof(Entry));
        const unsigned char *from = in.Bytes(count * sizeof(Entry));
        EachMap([&](const CSceneMap &, const CMap &map) {
            if (At(&map) == at && from != nullptr) {
                map.resource_dependencies->resize(count);
                std::memcpy(static_cast<void *>(map.resource_dependencies->data()), from, count * sizeof(Entry));
            }
        });
    }
    return changed;
}

std::vector<std::uint64_t> coop::state::OwnWordAddresses(const SetRanges &set) {
    std::vector<std::uint64_t> out;
    for (const Thing &thing : Things(set)) {
        for (const Word &word : thing.words) {
            out.push_back(word.at);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

void CoopSeamMotionSet(const Mot_List *anchor) {
    if (anchor != nullptr && std::none_of(g_motions.begin(), g_motions.end(), [&](const MotionSet &set) { return set.anchor == anchor; })) {
        g_motions.push_back({.anchor = anchor});
    }
}

namespace {

// The windows that lie in memory the game gives back hold no table any more; how many held one. The world's bytes carry that memory on
// after its place or menu, and a window left holding a table there was an own thing of this copy for ever: no copy that had not loaded
// that file could take this one's state in.
int WindowsOver(const mgCMemory &memory) {
    if (memory.stack == nullptr || memory.stack_size <= 0) {
        return 0;
    }
    const std::uint64_t start = At(memory.stack), end = start + static_cast<std::uint64_t>(memory.stack_size) * sizeof(*memory.stack);
    int                 held = 0;
    std::erase_if(g_holders, [&](const dc2::text::MessageTable *holder) {
        if (At(holder) < start || At(holder) >= end) {
            return false;
        }
        if (g_tables.contains(Read(At(holder)))) { // (a window gone earlier, its memory another's: no table's address there)
            const std::uint64_t none = 0;
            std::memcpy(reinterpret_cast<void *>(At(holder)), &none, sizeof none);
            held++;
        }
        return true;
    });
    return held;
}

} // namespace

// A menu that ended (the floor list's file is loaded by its opening alone: s10-limited-floor).
void CoopSeamMenuMemoryOver(const mgCMemory &memory) {
    WindowsOver(memory);
}

// A place that ended: every mode of the game starts the main stack over (dng_main.cpp, editloop.cpp, title.cpp), and in it lay all that
// the one before had made. A floor's event window (dng_main.cpp EventMess) held the dungeon's messages on in the town, so a host who had
// been on a floor gave no world a friend's copy could take (s10-held-table). The main stack alone: another arena may be begun as it is
// bound elsewhere, and the memory it names till then can be a living place's.
void coop::state::MainStackBegun(const void *arena) {
    if (arena != GetMainStack()) {
        return;
    }
    if (const int held = WindowsOver(*GetMainStack()); held > 0) {
        LogLine("state: %d message tables let go with the windows of the place before\n", held);
    }
}

void CoopSeamClothLoaded(CDynamicAnime **cloth, mgCFrame **top) {
    *cloth = nullptr;
    *top = nullptr;
}

void CoopSeamMesTable(const dc2::text::MessageTable *holder) {
    if (std::find(g_holders.begin(), g_holders.end(), holder) == g_holders.end()) {
        g_holders.push_back(holder);
    }
    if (*holder != nullptr && !g_tables.contains(Read(At(holder)))) {
        g_tables[Read(At(holder))] = TableKey(*holder);
    }
}
