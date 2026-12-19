// players/bank_files.cpp: the fishing's sound banks, and a Spheda shot's one, read ahead on a thread. Jep, 2026-12-19.
// The fishing's load enters three sound banks in two frames, three and four frames after its start: its music, the fish's sounds
// and the sub game's. Reading and parsing them was 20 to 28 ms of the first of those frames, which made it 54 to 62 ms long, in
// single player too. So the thread reads and parses them from the start on, by the game's own routines, into what is here, and the
// frame takes them where it would have read them (DC1: DataReadPrefetch, its recipe 0024). Only time hangs on it: nothing waits
// for the thread, and what it has not finished the frame reads itself, as before; what is entered, and when, is the same.
// A shot's script enters its bank in one tick with its models, five ticks after its start (s10-spheda).
#include "coop/players/body_files.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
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

void ReadAll(Reader read, const std::vector<std::string> &bundles, const char *whose) {
    const auto began = std::chrono::steady_clock::now();
    int        banks = 0;
    g_is_reader = true;
    for (const std::string &bundle : bundles) {
        try {
            banks += ReadBundle(read, bundle) ? 1 : 0;
        } catch (const std::exception &error) {
            LogLine("players: the sound bundle %s not read ahead: %s\n", bundle.c_str(), error.what());
        }
    }
    g_reading = false;
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began);
    LogLine("players: %s %d sound banks read ahead in %lld ms; %d banks put\n", whose, static_cast<int>(bundles.size()), static_cast<long long>(took.count()),
            banks);
}

// LOCAL, lifetime: process. The heroes' banks are to be read: a floor began, or the game's thread asked for a bank since.
bool g_heroes_wanted = false;

// The bundles the fishing is about to load (fishing.cpp StepDataLoading): a name wrong here only reads for nothing.
std::vector<std::string> FishingBundles(CScene &scene) {
    std::vector<std::string> bundles;
    const int                music = scene.GetDefBgmNo(0x205);
    if (scene.CheckLoadBGM(music) != 0) { // (its music is in the fishing's own pack)
        const std::string pack = LanguageCode >= 2 ? "sg/fish/fishing2_" + std::to_string(LanguageCode) + ".pak" : "sg/fish/fishing2.pak";
        const std::string file = scene.GetBgmFile(music);
        if (const auto path = dc2::assets::ResolveDirectoryMember(dc2::io::ReadResourceFile(pack), dc2::assets::MemberName(file))) {
            bundles.push_back(*path);
        }
    }
    bundles.emplace_back("snd2/mon/EN_901.sound.json");
    bundles.emplace_back("snd2/sp/SP_006.sound.json");
    return bundles;
}

// The one thread, on the bundles. (Asked for while the game runs, so it runs before the port's tables, made before main, go at the
// process's end.)
void StartReader(std::vector<std::string> bundles, const char *whose) {
    static const int at_end = std::atexit([] { g_reader = std::jthread(); });
    static_cast<void>(at_end);
    g_reading = true;
    g_reader = std::jthread([read = g_read, bundles = std::move(bundles), whose] { ReadAll(read, bundles, whose); });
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
    if (g_reading) { // (the last start's are still read: nothing waits for them, this one's frame reads its own)
        LogLine("players: %s sound banks not read ahead: the last start's still are\n", whose);
        return;
    }
    {
        const std::lock_guard<std::mutex> held(g_files.lock);
        g_files.texts.clear();
        g_files.banks.clear();
        g_files.sequences.clear();
    }
    StartReader(std::move(bundles), whose);
}

} // namespace coop

void CoopSeamFishingBanks(CScene *scene) {
    if (scene != nullptr && !coop::SwitchOn(coop::TestSwitch::kFishingStartLate)) {
        coop::ReadBanksAhead(coop::FishingBundles(*scene), "the fishing's");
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
    LogLine("players: %d sound banks read ahead dropped\n", static_cast<int>(g_files.banks.size()));
    g_files.texts.clear();
    g_files.banks.clear();
    g_files.sequences.clear();
}
