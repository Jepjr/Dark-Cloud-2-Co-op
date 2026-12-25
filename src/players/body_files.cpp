// players/body_files.cpp: see body_files.hpp. Jep, 2026-12-16.
#include "coop/players/body_files.hpp"

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bags.hpp"
#include "coop/players/bodies.hpp"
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
};
// LOCAL, lifetime: process. What two threads look at: the lock, held for a look in or an entry to the port's table of read
// documents or to what is here (never while a file is read), and, by model path, the gameplay files of the models asked for and
// the memory the port counted for them. All of it goes as the port empties its own tables (CoopSeamDocumentsCleared).
struct ReadFiles {
    std::mutex                                               lock;
    std::condition_variable_any                              asked_one;
    std::deque<std::filesystem::path>                        asked; // not yet begun
    std::map<std::string, Sidecar>                           sidecars;
    std::map<std::pair<std::string, std::string>, std::size_t> memory; // ... and by profile
    unsigned                                                 clears = 0; // how often the port emptied its tables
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

// LOCAL, lifetime: process. The one reader, from the first file asked for to the process's end. Nothing waits for it before that.
std::jthread g_reader;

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
    while (g_files.asked_one.wait(held, stop, [] { return !g_files.asked.empty(); }) && !stop.stop_requested()) {
        const std::filesystem::path file = std::move(g_files.asked.front());
        g_files.asked.pop_front();
        g_began = g_files.clears;
        held.unlock();
        std::string no_profile;
        // (the port's one public call that reads a document and enters nothing in the game: no profile has this name, so it
        // ends at the read)
        model_assets::EstimateCharacterMemory(file, "(read ahead)", no_profile);
        // (and its memory counted, as the frame that enters it would: kept by CoopSeamModelMemory)
        if (!SwitchOn(TestSwitch::kWeaponSwitchInFrame) && CountsAlone(file)) {
            model_assets::EstimateCharacterMemory(file, "info", no_profile);
        }
        if (!SwitchOn(TestSwitch::kMenuPicturesInFrame)) {
            pictures += CoopReadPictures(file);
        }
        held.lock();
        if (g_files.asked.empty()) {
            held.unlock();
            SayKept(pictures);
            held.lock();
        }
    }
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
    if (!g_reader.joinable()) {
        // (asked for while the game runs, so it runs before the port's table, made before main, goes at the process's end)
        static const int at_end = std::atexit([] { g_reader = std::jthread(); });
        static_cast<void>(at_end);
        g_reader = std::jthread(ReadAsked);
    }
    g_files.asked_one.notify_one();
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
            if (chr == carried.person.chr_no() && row == CHARA_EQUIP_MELEE && !SwitchOn(TestSwitch::kMenuPicturesInFrame)) {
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

// The heroes' sound bundles as they are equipped now (the port's own path of each), and, while an event runs on the floor, its own.
std::vector<std::string> HeroBundles(CUserDataManager &user) {
    std::vector<std::string> bundles;
    for (PlayerNo player : AllPlayers()) {
        const std::optional<HeroId> hero = InPlace(player) ? roster::PersonOf(player) : std::nullopt; // (a badge's own files: not read ahead yet)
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
    if (event_runs && SwitchOn(TestSwitch::kEventSoundInFrame)) {
        DropBanksReadAhead(); // (no thread reads now: the caller asked HeroBanksWanted)
    } else if (event_runs) {
        bundles.emplace_back(kEventSoundEffects);
        LogLine("players: the floor events' sound bundle asked for ahead\n");
    }
    return bundles;
}

} // namespace

void ReadPlayedFilesAhead(unsigned long step) {
    CUserDataManager *user = GetUserDataMan();
    if (user == nullptr || PortLoopNo != LOOP_DUNGEON || SwitchOn(TestSwitch::kWeaponSwitchInFrame)) {
        return;
    }
    // (the place's first step runs before its players join it: the heroes and their banks are asked again as they come, with their files)
    const std::uint64_t now = PlayedAndCarried();
    const bool          looked = step == 1 || now != g_looked;
    if (looked) {
        g_looked = now;
        std::vector<std::filesystem::path> files;
        for (PlayerNo player : AllPlayers()) {
            const std::optional<HeroId> hero = InPlace(player) ? roster::PersonOf(player) : std::nullopt; // (a badge's own files: not read ahead yet)
            if (!hero) {
                continue;
            }
            Carried carried{{}, *hero};
            AddFiles(files, carried.person, false, *user);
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
    if (HeroBanksWanted(SwitchOn(TestSwitch::kHeroBanksAtStart) ? step == 1 : looked)) {
        ReadHeroBanksAhead(HeroBundles(*user));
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
    if (found == coop::g_files.sidecars.end() || found->second.parsed == nullptr) {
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
        found->second = {identity, std::move(parsed)};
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
    coop::g_selections.clear();
}

bool CoopSeamSelectionKnown(const std::shared_ptr<const void> &source, const std::filesystem::path &gltf, std::optional<std::size_t> index) {
    if (coop::g_own_selection || gltf.empty() || coop::SwitchOn(coop::TestSwitch::kWeaponSwitchInFrame)) {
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
    if (std::exchange(coop::g_own_selection, false) || gltf.empty() || coop::SwitchOn(coop::TestSwitch::kWeaponSwitchInFrame)) {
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

void CoopSeamModelAsked(const char *file) {
    if (file != nullptr && *file != '\0' && !coop::SwitchOn(coop::TestSwitch::kMenuModelsReread)) {
        coop::Ask({std::filesystem::path(file)});
    }
}

void CoopSeamEventFileAsked(const char *file) {
    coop::NoteEventFileAsked();
    if (file != nullptr && std::string_view(file).ends_with(".gltf") && !coop::SwitchOn(coop::TestSwitch::kEventFilesInFrame)) {
        coop::Ask({std::filesystem::path(file)});
    }
}
