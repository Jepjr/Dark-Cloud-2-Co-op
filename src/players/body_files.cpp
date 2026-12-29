// players/body_files.cpp: see body_files.hpp. Jep, 2026-12-16.
#include "coop/players/body_files.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/event_loads.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

// One gameplay file the port parsed (model_assets.cpp ParseGameplay), as it gave it: read only from then on.
struct Sidecar {
    std::string                 identity;
    std::shared_ptr<const void> parsed; // nothing until it is read
    bool                        done = false; // the reader has all of it: this, the document, its pictures
    bool                        late = false; // the frame came for it before that, and the log says so
};
// A menu's file, a directory of documents, and the names of the picture documents in it to be read; and one of those as read.
struct PicturePack {
    dc2::io::FileRead         file;
    std::vector<const char *> pictures;
};
struct PictureDocument {
    std::shared_ptr<const texture_catalog::Source> source;
    bool                                           done = false; // its pictures too
};
// The three packs, by a name of ours that is asked of the reader as a file's is.
constexpr const char *kMenusPack = "menus.pac";
constexpr const char *kPagesPack = "mb2.pac";
constexpr const char *kKeepersPack = "shop.pac";
// LOCAL, lifetime: process. What two threads look at: the lock, held for a look in or an entry to the port's table of read
// documents or to what is here (never while a file is read), and, by model path, the gameplay files of the models asked for and
// the memory the port counted for them. All of it goes as the port empties its own tables (CoopSeamDocumentsCleared).
struct ReadFiles {
    std::mutex                                               lock;
    std::condition_variable_any                              asked_one;
    std::deque<std::filesystem::path>                        asked; // not yet begun
    bool                                                     icons = false; // the icon sheets asked for: made once nothing of the above is left
    std::map<std::string, Sidecar>                           sidecars;
    std::map<std::pair<std::string, std::string>, std::size_t> memory; // ... and by profile
    std::set<std::string>                                    done; // read, with its pictures (or it cannot be: the frame that enters it says why)
    unsigned                                                 clears = 0; // how often the port emptied its tables
    std::map<std::string, PicturePack>                       packs;     // the menus' main file and a keeper's page's, once asked for
    std::map<std::string, PictureDocument>                   documents; // their picture documents as read, by path: the frame that enters one copies it
};
ReadFiles g_files;

// A model's description as the port's SelectModel makes it (model_assets.cpp): a copy of the document's, made anew at each call, two
// or more for each model of a load. Who shares a kept one reads it only, but for what the port fills in itself on the game's
// thread and is the same whoever fills it: scaled_nodes, texture_sets and embedded_keys. BuildActions writes node_offset for an
// animation with variants, so that call has one of its own (CoopSeamSelectionOwn).
struct Selection {
    std::weak_ptr<const void> source; // the document it is of: another one may come to stand at its address
    std::shared_ptr<void>     selected;
};
// LOCAL, lifetime: process. By document and model (none: -1), under ReadFiles::lock; kept for the models read ahead alone.
std::map<std::pair<const void *, long long>, Selection> g_selections;
// LOCAL, lifetime: process. The next selection on this thread is the caller's own: neither a kept one nor kept.
thread_local bool g_own_selection = false;

std::pair<const void *, long long> SelectionKey(const std::shared_ptr<const void> &source, std::optional<std::size_t> index) {
    return {source.get(), index ? static_cast<long long>(*index) : -1};
}

#include "coop/players/icon_sheets.ipp"

// LOCAL, lifetime: process. The one reader, from the first file asked for to the process's end. Nothing waits for it before that.
std::jthread g_reader;

// A document the game's thread enters before the reader is done with it, and since when.
struct LateDocument {
    std::string                           path;
    std::chrono::steady_clock::time_point since;
};
// LOCAL, lifetime: process. The one entered now, for the log's line alone.
std::optional<LateDocument> g_late_document;

// LOCAL, lifetime: process. On the reader: the count of clears as its read began. What it began before a clear is entered nowhere
// after it: each entry compares the two under the lock the clear holds. The game's thread clears, so it is never late itself.
thread_local std::optional<unsigned> g_began;

bool Late() {
    return g_began && *g_began != g_files.clears;
}

// A model by its path, as the game's names are: in any case.
std::string Key(const std::filesystem::path &gltf) {
    std::string key = gltf.generic_string();
    std::ranges::transform(key, key.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return key;
}

// About how much memory a parsed file holds: its values, a map's nodes (three pointers and a colour each) and the longer texts.
std::size_t Bytes(const nlohmann::json &value) {
    constexpr std::size_t kNode = 4 * sizeof(void *);
    std::size_t           bytes = 0;
    if (value.is_object()) {
        bytes = sizeof(nlohmann::json::object_t);
        for (const auto &[name, item] : value.items()) {
            bytes += kNode + sizeof(nlohmann::json::object_t::value_type) + (name.capacity() >= sizeof(std::string) ? name.capacity() : 0) + Bytes(item);
        }
    } else if (value.is_array()) {
        const auto &items = value.get_ref<const nlohmann::json::array_t &>();
        bytes = sizeof items + items.capacity() * sizeof(nlohmann::json);
        for (const nlohmann::json &item : items) {
            bytes += Bytes(item);
        }
    } else if (value.is_string()) {
        bytes = sizeof(std::string) + value.get_ref<const std::string &>().capacity();
    }
    return bytes;
}

// LOCAL, lifetime: process. The port's own reader of a picture document, as its data's load last handed it over (texture_catalog.cpp
// ParseDocument): it enters nothing. The port's table of them has no lock, so only the game's thread, in Find, looks in it.
void (*g_parse)(const std::string &path, const vfs::Ref &file, texture_catalog::Source &source) = nullptr;

// The document as the port's Find would have it: the first of its files that parses.
std::shared_ptr<const texture_catalog::Source> Parse(const std::string &path) {
    for (const vfs::Ref &file : datapacks::Candidates(path)) {
        try {
            auto source = std::make_shared<texture_catalog::Source>();
            g_parse(path, file, *source);
            return source;
        } catch (const std::exception &) { // (a pack's file the port cannot use: the next, as there)
        }
    }
    return nullptr;
}

// A menu's picture document, found by its name in the menu's file (GetMenuMainIMGPtr's; its members may be of another folder's name:
// the first look into a directory lists the port's whole archive, some 40 ms once a process). Read with its pictures' sizes, handed over,
// then its pictures one at a time into the port's own cache of decoded ones, so that one thread reads and not eight. The frame that enters
// it takes what is there and reads the rest itself.
void ReadPictureDocument(const dc2::io::FileRead &file, const char *name) {
    const std::string path = dc2::assets::ResolveDirectoryMember(file, name).value_or(std::string());
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (g_files.documents.contains(path)) { // (another menu's too)
            return;
        }
    }
    const std::shared_ptr<const texture_catalog::Source> source = Parse(path);
    if (source == nullptr) {
        LogLine("players: the picture document %s (%s) not read ahead\n", path.c_str(), name);
        return;
    }
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (Late()) {
            return;
        }
        g_files.documents.insert_or_assign(path, PictureDocument{source, false});
    }
    std::size_t bytes = 0;
    for (const texture_catalog::Entry &entry : source->entries) {
        const texture_catalog::Entry *const one = &entry;
        datapacks::PrefetchEntries({&one, 1});
        IconSheetRead(entry);
        for (const texture_catalog::Entry::Variant &variant : entry.variants) {
            bytes += variant.levels.empty() ? 0 : static_cast<std::size_t>(entry.width) * static_cast<std::size_t>(entry.height) * 4;
        }
    }
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (const auto found = g_files.documents.find(path); found != g_files.documents.end()) {
            found->second.done = true;
        }
    }
    LogLine("players: the picture document %s read ahead: %d entries, about %d KB of pictures as the disc has them\n", path.c_str(), static_cast<int>(source->entries.size()),
            static_cast<int>(bytes / 1024));
}

void ReadPicturePack(const std::string &name) {
    PicturePack pack;
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (const auto found = g_files.packs.find(name); found != g_files.packs.end()) {
            pack = found->second;
        }
    }
    for (const char *picture : pack.pictures) {
        ReadPictureDocument(pack.file, picture);
    }
}

// The list is read: what is kept now, in the log, and how many of the models' picture files the reader had the port read so far.
void SayKept(int pictures) {
    std::vector<std::shared_ptr<const void>> kept;
    std::size_t                              counted = 0;
    std::size_t                              selected = 0;
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        counted = g_files.memory.size();
        selected = g_selections.size();
        for (const auto &[path, sidecar] : g_files.sidecars) {
            if (sidecar.parsed != nullptr) {
                kept.push_back(sidecar.parsed);
            }
        }
    }
    std::size_t bytes = 0;
    for (const std::shared_ptr<const void> &parsed : kept) {
        bytes += Bytes(*std::static_pointer_cast<const nlohmann::json>(parsed));
    }
    std::size_t described = 0; // (a description is a copy of its part of the file: all of them, were each model's kept)
    for (const std::shared_ptr<const void> &parsed : kept) {
        const auto &game = *std::static_pointer_cast<const nlohmann::json>(parsed);
        described += game.contains("models") ? Bytes(game.at("models")) : 0;
    }
    LogLine("players: %d model files' gameplay files kept, about %d KB; %d counted, %d descriptions kept, at most %d KB more; %d pictures read ahead\n", static_cast<int>(kept.size()),
            static_cast<int>(bytes / 1024), static_cast<int>(counted), static_cast<int>(selected), static_cast<int>(described / 1024), pictures);
}

// Whether the profile the menu's load uses ("info", menuchr.cpp menu_infocfgname) runs an effect's script: the port counts its memory by
// the game's own effect manager, so that count is left to the game's thread.
bool CountsAlone(const std::filesystem::path &file) {
    std::shared_ptr<const void> parsed;
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (const auto found = g_files.sidecars.find(Key(file)); found != g_files.sidecars.end()) {
            parsed = found->second.parsed;
        }
    }
    if (parsed == nullptr) {
        return false;
    }
    // (a file of a datapack may be anything, and nothing catches on this thread: one not as the port wants it is left to the frame)
    const nlohmann::json::json_pointer at("/profiles/info/commands");
    const auto                        &game = *std::static_pointer_cast<const nlohmann::json>(parsed);
    if (!game.contains(at) || !game.at(at).is_array()) {
        return false;
    }
    return std::ranges::none_of(game.at(at), [](const nlohmann::json &command) { return !command.is_object() || !command.contains("command") || command.at("command") == "EFFECT"; });
}

void ReadAsked(const std::stop_token &stop) {
    int                          pictures = 0;
    std::unique_lock<std::mutex> held(g_files.lock);
    while (g_files.asked_one.wait(held, stop, [] { return !g_files.asked.empty() || g_files.icons; }) && !stop.stop_requested()) {
        if (g_files.asked.empty()) {
            g_files.icons = false;
            held.unlock();
            MakeIconSheets();
            held.lock();
            continue;
        }
        const std::filesystem::path file = std::move(g_files.asked.front());
        g_files.asked.pop_front();
        g_began = g_files.clears;
        held.unlock();
        if (file.extension() == ".pac") { // (a menu's file: the directories asked for)
            ReadPicturePack(file.generic_string());
        } else {
            std::string no_profile;
            // (the port's one public call that reads a document and enters nothing in the game: no profile has this name, so it
            // ends at the read)
            model_assets::EstimateCharacterMemory(file, "(read ahead)", no_profile);
            // (and its memory counted, as the frame that enters it would: kept by CoopSeamModelMemory)
            if (CountsAlone(file)) {
                model_assets::EstimateCharacterMemory(file, "info", no_profile);
            }
            pictures += CoopReadPictures(file);
        }
        held.lock();
        if (const auto found = g_files.sidecars.find(Key(file)); !Late() && found != g_files.sidecars.end()) {
            found->second.done = true;
        }
        if (!Late()) {
            g_files.done.insert(Key(file));
        }
        if (g_files.asked.empty()) {
            held.unlock();
            SayKept(pictures);
            held.lock();
        }
    }
}

// The reader looks at what is asked for: started, the first time.
void WakeReader() {
    if (!g_reader.joinable()) {
        // (asked for while the game runs, so it runs before the port's table, made before main, goes at the process's end)
        static const int at_end = std::atexit([] { g_reader = std::jthread(); });
        static_cast<void>(at_end);
        g_reader = std::jthread(ReadAsked);
    }
    g_files.asked_one.notify_one();
}

// Has the reader read each that is not kept yet, and says how many those are. From here on its gameplay file stays.
int Ask(const std::vector<std::filesystem::path> &files) {
    int fresh = 0;
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        for (const std::filesystem::path &file : files) {
            if (g_files.sidecars.try_emplace(Key(file)).second) {
                g_files.asked.push_back(file);
                ++fresh;
            }
        }
        if (g_files.asked.empty()) {
            return 0;
        }
    }
    WakeReader();
    return fresh;
}

void AddFile(std::vector<std::filesystem::path> &files, int item_no) {
    if (const auto path = item_no > 0 ? ItemFilePath(item_no, 0) : std::nullopt) {
        files.emplace_back(*path);
    }
}

// The files the game's SetupMainUnit (charasetup.cpp:173) reads a person from, as they are equipped now.
void AddFiles(std::vector<std::filesystem::path> &files, HeroId person, bool town, CUserDataManager &user) {
    if (const auto model = MainCharaModelName(person.chr_no(), town ? 1 : 0); model && !model->empty()) {
        files.emplace_back(dc2::character::ModelAssetPath(town ? "chara" : "mainchr", *model, false));
    }
    const CHARA_DATA *data = user.GetCharaDataPtr(person.chr_no());
    for (const CGameDataUsed &item : data->equip) {
        AddFile(files, item.item_no);
    }
}

// LOCAL, lifetime: process. Who played here and the items in their bags, as a number, when the files were last looked for.
std::uint64_t g_looked = 0;

// The heroes played here and the items of their bags as one number: while it stays, there is no file to look for.
std::uint64_t PlayedAndCarried() {
    std::uint64_t mark = 14695981039346656037ull; // (FNV-1a)
    const auto    add = [&mark](int value) { mark = (mark ^ static_cast<std::uint32_t>(value)) * 1099511628211ull; };
    for (PlayerNo player : AllPlayers()) {
        const std::optional<Character> character = InPlace(player) ? roster::CharacterOf(player) : std::nullopt;
        add(character ? character->number() : -1);
        if (character) {
            AddBagItems(player, add);
        }
    }
    return mark;
}

// The weapons a player carries for its hero, and a Max's for the Ridepod (the port's own answer to whose an item is).
struct Carried {
    std::vector<std::filesystem::path> files;
    HeroId                             person;
};

// The hero's body as this weapon would have it: a hero has a body file for each class of melee weapon, and equipping one of another class
// enters it whole (menusys.cpp LEAVE_PAGE; c02_base0 to 3). The game's own name of it, asked with the weapon in the hand, which is put back.
void AddBodyFor(std::vector<std::filesystem::path> &files, HeroId person, const CGameDataUsed &weapon) {
    CGameDataUsed &hand = GetUserDataMan()->GetCharaDataPtr(person.chr_no())->equip[CHARA_EQUIP_MELEE];
    unsigned char  held[sizeof(CGameDataUsed)];
    std::memcpy(held, static_cast<const void *>(&hand), sizeof held);
    std::memcpy(static_cast<void *>(&hand), static_cast<const void *>(&weapon), sizeof held);
    const auto model = MainCharaModelName(person.chr_no(), 0);
    std::memcpy(static_cast<void *>(&hand), held, sizeof held);
    if (model && !model->empty()) {
        files.emplace_back(dc2::character::ModelAssetPath("mainchr", *model, false));
    }
}

void AddCarried(void *arg) { // (the player's bag is in the game's record: WithBagInGame)
    Carried &carried = *static_cast<Carried *>(arg);
    for (const CGameDataUsed &item : GetUserDataMan()->used_data) {
        int chr = -1;
        int row = -1;
        if (PortQuickLoadoutTarget(&item, &chr, &row) && (chr == carried.person.chr_no() || (chr == USER_CHARA_ROBO && carried.person.chr_no() == USER_CHARA_MAX))) {
            AddFile(carried.files, item.item_no);
            if (chr == carried.person.chr_no() && row == CHARA_EQUIP_MELEE) {
                AddBodyFor(carried.files, carried.person, item);
            }
        }
    }
}

// The bundle every event on a floor gives the event port back as it ends: the floor scripts' events end with the library's
// load_event_sound_effects (port/src/luau/lib/event/sound.luau:29), which loads it by this name in the event's last frame (its
// documents checked, its sequences and bank parsed: 20 of that frame's 52 ms, single player too; s12-event-end-frame, DC1 DCO-718:
// what an event loads by a constant name is read as it begins). Read while an event runs: its start asks (EventBankWanted).
constexpr const char *kEventSoundEffects = "snd2/event/ev_200_000.sound.json";

// One of the files of the monster a player is played as, by the game's own names of them (charasetup.cpp, menuchr.cpp MenuCharaSoundLoad).
std::optional<std::string> MonsterFile(PlayerNo player, MONSTER_FILE_KIND kind) {
    const std::optional<Character> character = InPlace(player) ? roster::CharacterOf(player) : std::nullopt;
    return character && !character->Person() ? GetMonsterModelFile(MonsterToLoad(player, *GetUserDataMan()), kind) : std::nullopt;
}

// The players' sound bundles as they are equipped now (the port's own path of each), and, while an event runs on the floor, its own.
std::vector<std::string> HeroBundles(CUserDataManager &user) {
    std::vector<std::string> bundles;
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<std::string> own = MonsterFile(player, MONSTER_FILE_SOUND)) {
            bundles.push_back(*own);
        }
        const std::optional<HeroId> hero = InPlace(player) ? roster::PersonOf(player) : std::nullopt;
        if (!hero) {
            continue;
        }
        bundles.push_back(dc2::character::SoundAssetPath(&user, hero->chr_no()));
        if (hero->chr_no() == USER_CHARA_MAX) {
            bundles.push_back(dc2::character::SoundAssetPath(&user, USER_CHARA_ROBO));
        }
    }
    std::erase(bundles, std::string());
    const bool event_runs = AnyEvent() || DngStatus.mode == DNG_STATUS_EVENT || DngStatus.mode == DNG_STATUS_EVENT_MENU;
    if (event_runs) {
        bundles.emplace_back(kEventSoundEffects);
        LogLine("players: the floor events' sound bundle asked for ahead\n");
    }
    return bundles;
}

// Whether that is one of the documents asked for and the reader has not done with it (its name there may have a hash behind it). The lock held.
bool StillRead(const std::string &path) {
    if (const auto found = g_files.documents.find(path); found != g_files.documents.end()) {
        return !found->second.done;
    }
    const std::string name = std::filesystem::path(path).stem().string();
    return std::ranges::any_of(g_files.packs, [&name](const auto &pack) {
        const auto asked = g_files.sidecars.find(pack.first);
        return asked != g_files.sidecars.end() && !asked->second.done &&
               std::ranges::any_of(pack.second.pictures, [&name](const char *picture) { return name.starts_with(std::filesystem::path(picture).stem().string()); });
    });
}

// Whether that menu's pictures are to be asked for now: once a process.
bool PackWanted(const char *name) {
    const std::lock_guard<std::mutex> held(g_files.lock);
    return !g_files.packs.contains(name);
}

void AskPack(const char *name, const char *whose, std::vector<const char *> pictures, dc2::io::FileRead (*read)()) {
    const auto        began = std::chrono::steady_clock::now();
    dc2::io::FileRead file = read();
    if (!file) {
        return;
    }
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        g_files.packs.insert_or_assign(name, PicturePack{std::move(file), std::move(pictures)});
    }
    const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began);
    LogLine("players: %s pictures asked for ahead, by %s, in %lld us\n", whose, name, static_cast<long long>(took.count()));
    Ask({std::filesystem::path(name)});
}

} // namespace

void ReadModelAhead(const std::string &path) {
    Ask({std::filesystem::path(path)});
}

bool ModelReadAhead(const std::string &path) {
    const std::lock_guard<std::mutex> held(g_files.lock);
    return g_files.done.contains(Key(std::filesystem::path(path)));
}

void ReadPlayedFilesAhead(unsigned long step) {
    CUserDataManager *user = GetUserDataMan();
    const bool        town = PortLoopNo == LOOP_EDIT;
    if (user == nullptr || (!town && PortLoopNo != LOOP_DUNGEON)) {
        return;
    }
    // (the place's first step runs before its players join it: the heroes and their banks are asked again as they come, with their files)
    const std::uint64_t now = PlayedAndCarried();
    const bool          looked = step == 1 || now != g_looked;
    if (looked) {
        g_looked = now;
        std::vector<std::filesystem::path> files;
        for (PlayerNo player : AllPlayers()) {
            if (const std::optional<std::string> own = MonsterFile(player, MONSTER_FILE_MODEL)) {
                files.emplace_back("dungeon/monster/" + *own);
            }
            const std::optional<HeroId> hero = InPlace(player) ? roster::PersonOf(player) : std::nullopt;
            if (!hero) {
                continue;
            }
            Carried carried{{}, *hero};
            AddFiles(files, carried.person, town, *user);
            if (town) { // (a trade enters the body and what it wears; no weapon is switched there, and nobody gets into the Ridepod)
                continue;
            }
            if (carried.person.chr_no() == USER_CHARA_MAX) {
                for (const CGameDataUsed &part : user->robo_data.parts) {
                    AddFile(files, part.item_no);
                }
                // (and the Max who sits in it: menuchr.cpp, the Ridepod's fourth model)
                if (const ROBO_INFO_DATA *robo = GetRoboPartsInfo(user); robo != nullptr && robo->model_name[ROBO_MODEL_MINTS] != nullptr) {
                    files.emplace_back(std::string("dungeon/robo/") + robo->model_name[ROBO_MODEL_MINTS]);
                }
            }
            WithBagInGame(player, AddCarried, &carried);
            files.insert(files.end(), carried.files.begin(), carried.files.end());
        }
        if (const int fresh = Ask(files); fresh > 0) {
            LogLine("players: %d of %d model files of the heroes played here and their weapons read ahead\n", fresh, static_cast<int>(files.size()));
        }
    }
    if (!town && HeroBanksWanted(looked)) { // (a town's banks are its keepers' and its fishing's to read ahead)
        ReadHeroBanksAhead(HeroBundles(*user));
    }
}

void ReadModelsAhead(const std::vector<std::string> &models, const char *whose) {
    const int fresh = Ask(std::vector<std::filesystem::path>(models.begin(), models.end()));
    LogLine("players: %s %d models asked for ahead, %d of them not read yet\n", whose, static_cast<int>(models.size()), fresh);
}

WornItems HeroItemsNow(Character character) {
    CUserDataManager *const user = GetUserDataMan();
    const CHARA_DATA *const record = user != nullptr && character.Person() ? user->GetCharaDataPtr(character.Person()->chr_no()) : nullptr;
    WornItems               worn = kWornUnknown;
    for (std::size_t slot = 0; record != nullptr && slot < worn.size(); ++slot) {
        worn[slot] = record->equip[slot].item_no;
    }
    return worn;
}

std::vector<std::string> ModelsOfBody(HeroId hero, bool town) {
    std::vector<std::filesystem::path> files;
    CUserDataManager *const            user = GetUserDataMan();
    if (user != nullptr && hero.chr_no() == USER_CHARA_ROBO) {
        if (const ROBO_INFO_DATA *robo = GetRoboPartsInfo(user); robo != nullptr) {
            for (int i = 0; i < ROBO_MODEL_NUM; ++i) {
                if (robo->model_name[i] != nullptr) {
                    files.emplace_back(dc2::character::ModelAssetPath("dungeon/robo", robo->model_name[i], i != ROBO_MODEL_MINTS));
                }
            }
            if (robo->hat_file != nullptr) {
                files.emplace_back(robo->hat_file);
            }
        }
    } else if (user != nullptr && hero.chr_no() == USER_CHARA_MONSTER) {
        if (const auto model = GetMonsterModelFile(user->monster_id, MONSTER_FILE_MODEL)) {
            files.emplace_back("dungeon/monster/" + *model);
        }
    } else if (user != nullptr) {
        AddFiles(files, hero, town, *user);
    }
    std::vector<std::string> models;
    std::ranges::transform(files, std::back_inserter(models), [](const std::filesystem::path &file) { return file.generic_string(); });
    return models;
}

bool ModelsRead(const std::vector<std::string> &models) {
    const std::lock_guard<std::mutex> held(g_files.lock);
    return std::ranges::all_of(models, [](const std::string &model) {
        const auto found = g_files.sidecars.find(Key(model));
        return found == g_files.sidecars.end() || found->second.done;
    });
}

void ReadMenuPicturesAhead() {
    if (g_parse == nullptr) {
        return;
    }
    // (the file is the place's own load's: its few hundred bytes read once more, for the reader to keep. The port's index of files is this thread's)
    if (MenuArg.pack != nullptr && PackWanted(kMenusPack)) {
        AskPack(kMenusPack, "the menus' main", {"frametex.json"}, [] {
            const std::optional<std::string> path = DataReadBufferPath(MenuArg.pack);
            return path ? dc2::io::ReadResourceFile("/" + *path) : dc2::io::FileRead{};
        });
    }
    // (the pages of a player's own menu: menumain.cpp RetainCommonTextures' list, whose allitem and spectre a keeper's page may share)
    if (PackWanted(kPagesPack)) {
        AskPack(kPagesPack, "the menus' pages'", {"edmenu.json", "allitem.json", "spectre.json"}, [] { return dc2::menu::ReadMenuFile("mb2.pac"); });
    }
    // (a keeper's page, by CShopMenu::InitEnd's list: from a town's first step on, behind the menus' own)
    if (PortLoopNo == LOOP_EDIT && PackWanted(kKeepersPack)) {
        AskPack(kKeepersPack, "a keeper's page's", {"allitem.json", "spectre.json", "img.json"}, [] { return dc2::menu::ReadMenuFile("shop.pac"); });
    }
    if (IconSheetsWanted()) {
        {
            const std::lock_guard<std::mutex> held(g_files.lock);
            g_files.icons = true;
        }
        WakeReader();
    }
}

void ReadBodyFilesAhead(bool town) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr) {
        return;
    }
    std::vector<std::filesystem::path> files;
    for (int chr = 0; chr < HeroId::kCount; ++chr) {
        const std::optional<HeroId> hero = HeroId::FromChrNo(chr);
        bool                        played = false;
        for (PlayerNo player : AllPlayers()) {
            played = played || roster::PersonOf(player) == hero;
        }
        if (hero && !hero->IsForm() && !played) {
            AddFiles(files, *hero, town, *user);
        }
    }
    if (files.empty()) {
        return;
    }
    LogLine("players: %d model files of the heroes nobody plays read ahead\n", static_cast<int>(files.size()));
    Ask(files);
}

} // namespace coop

void CoopSeamDocuments(int held) {
    if (held != 0) {
        coop::g_files.lock.lock();
    } else {
        coop::g_files.lock.unlock();
    }
}

bool CoopSeamSidecarKnown(const std::filesystem::path &gltf, std::string &error, std::string &identity) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    const auto                        found = coop::g_files.sidecars.find(coop::Key(gltf));
    if (found == coop::g_files.sidecars.end()) {
        return false;
    }
    if (!coop::g_began && !found->second.done && !std::exchange(found->second.late, true)) { // (not the reader itself)
        coop::LogLine("players: %s asked for ahead and not all read yet: the frame reads the rest itself\n", found->first.c_str());
    }
    if (found->second.parsed == nullptr) {
        return false;
    }
    error.clear();
    identity = found->second.identity;
    return true;
}

std::shared_ptr<const void> CoopSeamSidecar(const std::filesystem::path &gltf) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    return coop::g_files.sidecars.at(coop::Key(gltf)).parsed;
}

void CoopSeamSidecarRead(const std::filesystem::path &gltf, const std::string &identity, std::shared_ptr<const void> parsed) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    if (const auto found = coop::g_files.sidecars.find(coop::Key(gltf)); !coop::Late() && found != coop::g_files.sidecars.end()) {
        found->second.identity = identity;
        found->second.parsed = std::move(parsed);
    }
}

bool CoopSeamDocumentsLate() {
    if (!coop::Late()) {
        return false;
    }
    coop::g_files.lock.unlock();
    return true;
}

void CoopSeamDocumentsCleared() {
    ++coop::g_files.clears;
    coop::g_files.asked.clear();
    coop::g_files.sidecars.clear();
    coop::g_files.memory.clear();
    coop::g_files.packs.clear();
    coop::g_files.documents.clear();
    coop::g_files.done.clear();
    coop::g_selections.clear();
}

bool CoopSeamSelectionKnown(const std::shared_ptr<const void> &source, const std::filesystem::path &gltf, std::optional<std::size_t> index) {
    if (coop::g_own_selection || gltf.empty()) {
        return false;
    }
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    const auto                        found = coop::g_selections.find(coop::SelectionKey(source, index));
    return found != coop::g_selections.end() && found->second.source.lock() == source;
}

std::shared_ptr<void> CoopSeamSelection(const std::shared_ptr<const void> &source, std::optional<std::size_t> index) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    return coop::g_selections.at(coop::SelectionKey(source, index)).selected;
}

void CoopSeamSelectionMade(const std::shared_ptr<const void> &source, const std::filesystem::path &gltf, std::optional<std::size_t> index, std::shared_ptr<void> selected) {
    if (std::exchange(coop::g_own_selection, false) || gltf.empty()) {
        return;
    }
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    if (!coop::Late() && coop::g_files.sidecars.contains(coop::Key(gltf))) {
        coop::g_selections.insert_or_assign(coop::SelectionKey(source, index), coop::Selection{source, std::move(selected)});
    }
}

void CoopSeamSelectionOwn(bool own) {
    coop::g_own_selection = own;
}

bool CoopSeamModelMemoryKnown(const std::filesystem::path &gltf, std::string_view profile, std::string &error) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    if (!coop::g_files.memory.contains({coop::Key(gltf), std::string(profile)})) {
        return false;
    }
    error.clear();
    return true;
}

std::size_t CoopSeamModelMemoryKept(const std::filesystem::path &gltf, std::string_view profile) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    return coop::g_files.memory.at({coop::Key(gltf), std::string(profile)});
}

void CoopSeamModelMemory(const std::filesystem::path &gltf, std::string_view profile, std::size_t bytes) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    if (std::string key = coop::Key(gltf); !coop::Late() && coop::g_files.sidecars.contains(key)) {
        coop::g_files.memory.insert_or_assign({std::move(key), std::string(profile)}, bytes);
    }
}

void CoopSeamTextureReader(void (*parse)(const std::string &path, const vfs::Ref &file, texture_catalog::Source &source)) {
    coop::g_parse = parse;
}

bool CoopSeamTextureDocumentKnown(const std::string &path) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    coop::g_late_document.reset();
    if (coop::StillRead(path)) {
        coop::g_late_document = coop::LateDocument{path, std::chrono::steady_clock::now()};
    }
    return coop::g_files.documents.contains(path);
}

void CoopSeamDocumentEntered() {
    if (const auto late = std::exchange(coop::g_late_document, std::nullopt)) {
        const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - late->since);
        coop::LogLine("players: the picture document %s was not all read ahead yet: the frame read the rest itself, %.1f ms\n", late->path.c_str(), static_cast<double>(took.count()) / 1000);
        CoopSeamFramePart("late: a picture document", late->path.c_str());
    }
}

// (asked for only after Known said so, on the one thread that ever lets it go)
texture_catalog::Source CoopSeamTextureDocument(const std::string &path) {
    const std::lock_guard<std::mutex> held(coop::g_files.lock);
    return *coop::g_files.documents.at(path).source;
}

void CoopSeamModelAsked(const char *file) {
    if (file != nullptr && *file != '\0') {
        coop::Ask({std::filesystem::path(file)});
    }
}

void CoopSeamEventFileAsked(const char *file) {
    coop::NoteEventFileAsked();
    if (file != nullptr && std::string_view(file).contains("dungeon/image/gameover")) { // (gameover.json, gameover/gameover_1.json)
        coop::DefeatPictureAsked();
    }
    if (file != nullptr && std::string_view(file).ends_with(".gltf")) {
        coop::Ask({std::filesystem::path(file)});
    }
}

bool CoopSeamRecoloured(const mgCTexture *sheet, int mode, const std::vector<std::vector<std::uint8_t>> *now, std::uint32_t now_width, std::uint32_t now_height,
                        std::vector<std::vector<std::uint8_t>> &levels, std::uint32_t &width, std::uint32_t &height,
                        std::vector<std::vector<std::uint8_t>> &logical, std::vector<std::vector<std::uint8_t>> &baseline) {
    coop::g_pixels_handed = {};
    if (mode < 0 || mode >= coop::kIconColours) {
        return false;
    }
    std::optional<coop::SheetPixels> kept;
    if (now != nullptr && coop::IsIconSheet(sheet->name)) {
        kept = coop::TakeIconSheet(*sheet, mode, *now, now_width, now_height);
    }
    if (!kept) {
        CoopSeamFramePart("icons: up to a sheet recoloured in the frame", sheet->name);
        return false;
    }
    levels = std::move(kept->levels);
    logical = std::move(kept->logical);
    baseline = std::move(kept->baseline);
    width = now_width;
    height = now_height;
    coop::g_pixels_handed = {&logical, logical.empty() ? nullptr : logical.front().data()};
    return true;
}

bool CoopSeamLogicalPixelsMade(const std::vector<std::vector<std::uint8_t>> &logical) {
    if (const auto late = std::exchange(coop::g_late_sheet, std::nullopt)) {
        const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - *late);
        coop::LogLine("players: a recoloured icon sheet was not made yet: the frame recoloured it itself, %.1f ms of it the colours\n", static_cast<double>(took.count()) / 1000);
        CoopSeamFramePart("late: a recoloured icon sheet");
    }
    const coop::HandedOver handed = std::exchange(coop::g_pixels_handed, {});
    return handed.where == &logical && handed.pixels != nullptr && !logical.empty() && logical.front().data() == handed.pixels;
}
