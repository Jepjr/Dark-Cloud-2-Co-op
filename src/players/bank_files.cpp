// players/bank_files.cpp: the fishing's sound banks, and a Spheda shot's one, read ahead on a thread. Jep, 2026-12-19.
// The fishing's load enters three sound banks in two frames, three and four frames after its start: its music, the fish's sounds
// and the sub game's. Reading and parsing them was 20 to 28 ms of the first of those frames, which made it 54 to 62 ms long, in
// single player too. So the thread reads and parses them from the start on, by the game's own routines, into what is here, and the
// frame takes them where it would have read them (DC1: DataReadPrefetch, its recipe 0024). Only time hangs on it: nothing waits
// for the thread, and what it has not finished the frame reads itself, as before; what is entered, and when, is the same.
// A shot's script enters its bank in one tick with its models, five ticks after its start (s10-spheda).
// A keeper's page enters its sounds and its music in the frame that opens it (12 to 14 ms of it): read as its player's talk begins.
#include "coop/players/body_files.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/player_table.hpp"
#include "coop/seam/coop_seam.hpp"

namespace coop {
namespace {

using Reader = std::string (*)(const std::string &uri, std::string_view kind);

// LOCAL, lifetime: process. What the thread made, each taken once by the game's thread, which alone takes and clears; the lock is
// held for a look in or an entry, never while a file is read. An entry nobody took goes at the next start.
struct BankFiles {
    std::mutex                                                     lock;
    std::map<std::pair<std::string, std::string>, std::string>     texts; // by uri and kind: a document the game's reader passed
    std::map<std::string, std::shared_ptr<audio::Bank>, std::less<>>   banks; // by the bank document's text
    std::map<std::string, std::shared_ptr<audio::SqFile>, std::less<>> sequences; // ... and the sequence's
};
BankFiles g_files;

// LOCAL, lifetime: process. The game's own reader of a bundle's document (it keeps nothing), as a bundle's load last handed it
// over.
Reader g_read = nullptr;

// LOCAL, lifetime: process. Whether the thread still reads.
std::atomic<bool> g_reading{false};

// What to read after what the thread reads now: a start's banks asked for meanwhile.
struct NextBanks {
    std::vector<std::string> bundles;
    const char              *whose = nullptr;
};
// LOCAL, lifetime: process. Under BankFiles::lock, as g_reading's turn to false is: an asking finds the thread busy and is read, or finds it done.
std::deque<NextBanks> g_next;

// LOCAL, lifetime: process. The one thread.
std::jthread g_reader;

// LOCAL, lifetime: process. Set on that thread: it runs the same routines, whose seams ask here first, and takes nothing.
thread_local bool g_is_reader = false;

// The three ways in, each map by its member: the thread's entry, and the game's thread's question and its one taking of it.
template <class Map, class Key, class Value> void Put(Map BankFiles::*map, const Key &key, Value value) {
    const std::lock_guard<std::mutex> held(g_files.lock);
    (g_files.*map).insert_or_assign(key, std::move(value));
}

template <class Map, class Key> bool Has(Map BankFiles::*map, const Key &key) {
    if (g_is_reader) {
        return false;
    }
    const std::lock_guard<std::mutex> held(g_files.lock);
    const bool                        has = (g_files.*map).contains(key);
    if (!has && g_reading) {
        LogLine("players: a sound file asked for while others are still read ahead: the frame reads it itself\n");
        CoopSeamFramePart("late: a sound file");
    }
    return has;
}

template <class Map, class Key> auto Take(Map BankFiles::*map, const Key &key) {
    const std::lock_guard<std::mutex> held(g_files.lock);
    return std::move((g_files.*map).extract((g_files.*map).find(key)).mapped());
}

std::pair<std::string, std::string> TextKey(const std::string &uri, std::string_view kind) {
    return {uri, std::string(kind)};
}

std::string ReadText(Reader read, const std::string &uri, const char *kind) {
    std::string text = read(uri, kind);
    Put(&BankFiles::texts, TextKey(uri, kind), text);
    return text;
}

// One bundle, in the order SoundLoadBundleData reads it. A document it cannot use ends it: the game's own load says why.
bool ReadBundle(Reader read, const std::string &path) {
    for (const std::string &document : AudioDocuments(path)) {
        const nlohmann::json root = nlohmann::json::parse(document);
        ReadText(read, root.at("config").get<std::string>(), "sound_config");
        ReadText(read, root.at("volume").get<std::string>(), "sound_volume");
        for (const auto &uri : root.at("sequences")) {
            const std::string text = ReadText(read, uri.get<std::string>(), "sequence");
            if (auto sequence = audio::SqFile::CreateFromJson(text)) {
                Put(&BankFiles::sequences, text, std::move(sequence));
            }
        }
        for (const auto &uri : root.at("effect_sequences")) {
            ReadText(read, uri.get<std::string>(), "effect_sequence");
        }
        if (root.at("bank").is_null()) {
            return false;
        }
        for (const std::string &text : AudioDocuments(root.at("bank").get<std::string>())) {
            if (auto bank = audio::Bank::CreateFromJsonCandidates(text, datapacks::Candidates)) {
                Put(&BankFiles::banks, text, std::move(bank));
                return true;
            }
        }
        return false;
    }
    return false;
}

void ReadThese(Reader read, const std::vector<std::string> &bundles, const char *whose) {
    const auto began = std::chrono::steady_clock::now();
    int        banks = 0;
    for (const std::string &bundle : bundles) {
        try {
            banks += ReadBundle(read, bundle) ? 1 : 0;
        } catch (const std::exception &error) {
            LogLine("players: the sound bundle %s not read ahead: %s\n", bundle.c_str(), error.what());
        }
    }
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began);
    LogLine("players: %s %d sound banks read ahead in %lld ms; %d banks put\n", whose, static_cast<int>(bundles.size()), static_cast<long long>(took.count()),
            banks);
}

void ReadAll(Reader read, NextBanks these) {
    g_is_reader = true;
    for (;;) {
        ReadThese(read, these.bundles, these.whose);
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (g_next.empty()) {
            g_reading = false;
            return;
        }
        these = std::move(g_next.front());
        g_next.pop_front();
    }
}

// LOCAL, lifetime: process. The heroes' banks are to be read: a floor began, or the game's thread asked for a bank since.
bool g_heroes_wanted = false;

// LOCAL, lifetime: process. A keeper's page's banks are here and nothing took or dropped one since: the next talk reads none again.
bool g_keeper_kept = false;

std::string FishingPack() {
    return LanguageCode >= 2 ? "sg/fish/fishing2_" + std::to_string(LanguageCode) + ".pak" : "sg/fish/fishing2.pak";
}

// The bundles the fishing is about to load (fishing.cpp StepDataLoading): a name wrong here only reads for nothing.
std::vector<std::string> FishingBundles(CScene &scene) {
    std::vector<std::string> bundles;
    const int                music = scene.GetDefBgmNo(0x205);
    if (scene.CheckLoadBGM(music) != 0) { // (its music is in the fishing's own pack)
        const std::string file = scene.GetBgmFile(music);
        if (const auto path = dc2::assets::ResolveDirectoryMember(dc2::io::ReadResourceFile(FishingPack()), dc2::assets::MemberName(file))) {
            bundles.push_back(*path);
        }
    }
    bundles.emplace_back("snd2/mon/EN_901.sound.json");
    bundles.emplace_back("snd2/sp/SP_006.sound.json");
    return bundles;
}

// The models the fishing's load enters from its pack in the frame after its banks (fishing.cpp StepDataLoading): the rod, the cursor,
// the float and the hook, and last the lure's rod (which of the two rods is not said here). A bait or a lure is not asked for. As above: a name wrong here only reads for nothing.
std::vector<std::string> FishingModels() {
    const dc2::io::FileRead  pack = dc2::io::ReadResourceFile(FishingPack());
    std::vector<std::string> models;
    for (const char *name : {"f_rod.gltf", "c_point.gltf", "uki.gltf", "hari.gltf", "f_rod2.gltf"}) {
        if (const auto path = dc2::assets::ResolveDirectoryMember(pack, name)) {
            models.push_back(*path);
        }
    }
    return models;
}

// The one thread, on the bundles. (Asked for while the game runs, so it runs before the port's tables, made before main, go at the
// process's end.)
void StartReader(std::vector<std::string> bundles, const char *whose) {
    static const int at_end = std::atexit([] { g_reader = std::jthread(); });
    static_cast<void>(at_end);
    g_reading = true;
    g_reader = std::jthread([read = g_read, bundles = std::move(bundles), whose] { ReadAll(read, NextBanks{bundles, whose}); });
}

} // namespace

bool HeroBanksWanted(bool starts) {
    g_heroes_wanted = g_heroes_wanted || starts;
    return g_heroes_wanted && !g_reading && g_read != nullptr;
}

// (what is here stays: another's banks read ahead are not the heroes' to clear)
void ReadHeroBanksAhead(std::vector<std::string> bundles) {
    g_heroes_wanted = false;
    StartReader(std::move(bundles), "the heroes'");
}

void ReadBanksAhead(std::vector<std::string> bundles, const char *whose) {
    if (g_read == nullptr) {
        return;
    }
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (g_reading) { // (others are still read: nothing waits for them, these come next)
            g_next.push_back(NextBanks{std::move(bundles), whose});
            return;
        }
        if (!g_keeper_kept) { // (a talk may be about to take its page's)
            g_files.texts.clear();
            g_files.banks.clear();
            g_files.sequences.clear();
        }
    }
    StartReader(std::move(bundles), whose);
}

// (who is no keeper reads them for the next talk: what a villager is, its script alone says, as it asks for the page)
void ReadKeeperBanksAhead(PlayerNo player, CScene &scene) {
    constexpr int kMusic = 0x32; // (CShopMenu::InitEnd's, as the sounds)
    if (g_read == nullptr || !OwnRow(player).PlaysNow() || g_keeper_kept || SwitchOn(TestSwitch::kShopBanksInFrame)) {
        return;
    }
    std::vector<std::string> bundles{"snd2/sp/SP_042.sound.json"};
    if (scene.CheckLoadBGM(kMusic) != 0) {
        bundles.push_back(scene.GetBgmFile(kMusic));
    }
    g_keeper_kept = bundles.size() == 2; // (with this music on already, it is looked at again as the next talk begins)
    constexpr const char *kWhose = "a keeper's page's";
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        if (g_reading) {
            g_next.push_back(NextBanks{std::move(bundles), kWhose});
            return;
        }
    }
    StartReader(std::move(bundles), kWhose); // (what is here stays, as the heroes': another player's fishing may be about to take its own)
}

} // namespace coop

void CoopSeamFishingBanks(CScene *scene) {
    if (scene != nullptr && !coop::SwitchOn(coop::TestSwitch::kFishingStartLate)) {
        coop::ReadBanksAhead(coop::FishingBundles(*scene), "the fishing's");
    }
    if (scene != nullptr && !coop::SwitchOn(coop::TestSwitch::kFishingModelsInFrame)) {
        coop::ReadModelsAhead(coop::FishingModels(), "the fishing's");
    }
}

void CoopSeamSoundReader(std::string (*read)(const std::string &uri, std::string_view kind)) {
    coop::g_read = read;
}

bool CoopSeamSoundTextReady(const std::string &uri, std::string_view kind) {
    return coop::Has(&coop::BankFiles::texts, coop::TextKey(uri, kind));
}

std::string CoopSeamSoundText(const std::string &uri, std::string_view kind) {
    return coop::Take(&coop::BankFiles::texts, coop::TextKey(uri, kind));
}

bool CoopSeamSoundBankReady(std::string_view document) {
    coop::g_heroes_wanted = coop::g_heroes_wanted || !coop::g_is_reader;
    return coop::Has(&coop::BankFiles::banks, document);
}

std::shared_ptr<audio::Bank> CoopSeamSoundBank(std::string_view document) {
    coop::g_keeper_kept = false;
    CoopSeamFramePart("sounds: a bank entered as read ahead");
    return coop::Take(&coop::BankFiles::banks, document);
}

bool CoopSeamSoundSequence(std::string_view document, int port, const char *name, audio::Mixer &mixer,
                           void (*enter)(int, const std::shared_ptr<audio::SqFile> &, const char *, audio::Mixer &)) {
    if (!coop::Has(&coop::BankFiles::sequences, document)) {
        return false;
    }
    enter(port, coop::Take(&coop::BankFiles::sequences, document), name, mixer);
    return true;
}

void coop::EventBankWanted() {
    g_heroes_wanted = true;
}

void coop::DropBanksReadAhead() {
    const std::lock_guard<std::mutex> held(g_files.lock);
    g_keeper_kept = false;
    LogLine("players: %d sound banks read ahead dropped\n", static_cast<int>(g_files.banks.size()));
    g_files.texts.clear();
    g_files.banks.clear();
    g_files.sequences.clear();
}
