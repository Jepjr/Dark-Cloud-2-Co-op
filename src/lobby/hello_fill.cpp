// hello_fill.cpp: this copy's Hello from the game (lobby.hpp OwnHello), and the datapack and script seams. Jep, 2026-12-09.
#include "coop/lobby/lobby.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "coop/core/build_id.hpp"
#include "coop/core/sha256.hpp"
#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/core/log_line.hpp"

namespace {

namespace fs = std::filesystem;
using coop::Sha256;
using coop::Sha256Digest;
using coop::session::Region;

// LOCAL, lifetime: process. What was read of data.json (once: the data does not change under a running copy).
struct Loaded {
    bool         data_read = false;
    Sha256Digest data{};
    Region       region = Region::kUnknown;
};
Loaded g_loaded;

#include "coop/lobby/hello_packs.ipp"

// LOCAL, lifetime: process. The packs the game loads (CoopSeamDataPack, in load order) and what of them counts, read once by a thread of
// its own (a mod's models may be hundreds of MB: never on a frame), which holds the mounts it reads. The game thread's but for `set`.
struct Packs {
    std::vector<Pack> told;
    bool              begun = false;
    bool              said = false; // the log's line of the mods run
    PackSet           set;          // the reader's until done
    std::atomic<bool> done{false};
    std::jthread      reader;       // (last: the first to end)
};
Packs g_packs;

// LOCAL, lifetime: process. The scripts this copy's game runs (CoopSeamScripts: the game's own index of them, whatever folder it
// takes them from) and their digest, read once by a thread of its own (38 MB: never on a frame).
struct Scripts {
    std::mutex                              lock;         // files, told
    std::vector<coop::ScriptFile>  files;
    bool                                    told = false; // the game made its index, or has none
    bool                                    begun = false;
    coop::ScriptSet                set;          // the reader's until done
    std::atomic<bool>                       done{false};
    bool                                    held_for_test = false;
    std::jthread                            reader;       // (last: the first to end, asked to and waited for, as the process ends)
};
Scripts g_scripts;

// The disc images install.ps1 accepts (debug\build\disc.sha256), as Kazarov fingerprints them into data.json's source_sha256
// ("kazarov-source-file-v1", the size, the bytes; read from the install's data.json of each, 12-09).
struct Disc {
    const char *source_sha256;
    Region      region;
};
constexpr Disc kDiscs[] = {
    {"77e2e541bd3236b2a9c159492c7da0d7dff6789cdb110076af18db4e7c3e40c1", Region::kPal}, // Dark Chronicle (Europe) (En,Fr,De,Es,It)
    {"1f9954d14484108c69f3cb6c07af8f45b8fab2a8bcc673b270b4cac34331165a", Region::kUsa}, // Dark Cloud 2 (USA) (v2.00)
};

#ifdef COOP_MOONFACTORY
// A file's bytes into `sha`; false when it cannot be read whole.
bool AddFile(Sha256 &sha, const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::vector<char> chunk(1 << 20);
    while (in) {
        in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        sha.Add(chunk.data(), static_cast<std::size_t>(in.gcount()));
    }
    return in.eof();
}

// A mod's folder as one digest (hello_mods.ipp): an archive by its bytes; a folder by each file's path (from the folder, '/' between parts), size and digest,
// in path order. Nothing readable: all zero, said.
Sha256Digest PackDigest(const fs::path &pack) {
    std::error_code error;
    Sha256          sha;
    if (fs::is_regular_file(pack, error)) {
        if (!AddFile(sha, pack)) {
            coop::LogLine("hello: the pack %s cannot be read\n", pack.string().c_str());
            return Sha256Digest{};
        }
        return sha.Done();
    }
    std::vector<std::pair<std::string, fs::path>> files;
    for (auto it = fs::recursive_directory_iterator(pack, error); !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (it->is_regular_file(error)) {
            const std::u8string name = it->path().lexically_relative(pack).generic_u8string();
            files.emplace_back(std::string(name.begin(), name.end()), it->path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const auto &[name, path] : files) {
        Sha256 file;
        AddFile(file, path);
        const Sha256Digest  digest = file.Done();
        const std::uint64_t size = fs::file_size(path, error);
        sha.Add(name.data(), name.size() + 1); // (with its terminating zero: one name never runs into the next)
        sha.Add(&size, sizeof size);
        sha.Add(digest.data(), digest.size());
    }
    return sha.Done();
}
#endif

#include "coop/lobby/hello_mods.ipp"

void ReadData() {
    if (g_loaded.data_read) {
        return;
    }
    g_loaded.data_read = true;
    const fs::path path = datapacks::Root().parent_path() / "data.json";
    std::ifstream  in(path, std::ios::binary);
    const auto     doc = nlohmann::json::parse(in, nullptr, false);
    const auto     text = [&](const char *key) {
        return doc.is_object() && doc.contains(key) && doc[key].is_string() ? doc[key].get<std::string>() : std::string();
    };
    if (!coop::FromHex(text("output_sha256").c_str(), &g_loaded.data)) {
        coop::LogLine("hello: %s says no output_sha256: the data is unknown\n", path.string().c_str());
    }
    const std::string source = text("source_sha256");
    for (const Disc &disc : kDiscs) {
        g_loaded.region = source == disc.source_sha256 ? disc.region : g_loaded.region;
    }
}

void ReadPacks(const std::stop_token &stop, const std::vector<Pack> &packs, const std::shared_ptr<const vfs::Mount> &disc, bool by_bytes) {
    const auto                   began = std::chrono::steady_clock::now();
    const std::optional<PackSet> set = ReadPackSet(packs, disc, by_bytes, stop);
    if (!set) {
        return; // (the process ends, or the game's packs changed: read anew)
    }
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    for (const coop::session::HelloPack &pack : set->packs) {
        coop::LogLine("hello: pack %s %016llx%s\n", pack.name.c_str(), static_cast<unsigned long long>(pack.hash), pack.unread ? ", could not be read" : "");
    }
    coop::LogLine("hello: packs %d, %d of %d files count, %s, %d KB read in %lld ms\n", static_cast<int>(packs.size()), set->counted, set->files,
                  coop::HexOf(set->digest).substr(0, 16).c_str(), static_cast<int>(set->bytes / 1024), ms);
    g_packs.set = *set;
    g_packs.done.store(true, std::memory_order_release);
}

// Whether what counts of the packs is there; the first call begins its read.
bool PacksRead() {
    if (!g_packs.begun) {
        g_packs.begun = true;
        g_packs.reader = std::jthread(); // (one of the packs before: ended first)
        g_packs.set = PackSet{};
        g_packs.done.store(g_packs.told.empty(), std::memory_order_relaxed);
        if (!g_packs.told.empty()) {
            g_packs.reader = std::jthread(ReadPacks, g_packs.told, datapacks::Base(), coop::SwitchOn(coop::TestSwitch::kPacksByBytes));
        }
    }
    return g_packs.done.load(std::memory_order_acquire);
}

// (twin hello-copy-own: a copy's own thing in the Hello, here its own folder, which every copy of a row has apart)
Sha256Digest PacksDigest() {
    if (!coop::SwitchOn(coop::TestSwitch::kHelloCopyOwn)) {
        return g_packs.set.digest;
    }
    const std::u8string own = fs::current_path().generic_u8string();
    Sha256              sha;
    sha.Add(g_packs.set.digest.data(), g_packs.set.digest.size());
    sha.Add(own.data(), own.size());
    return sha.Done();
}

void SayMods() {
    if (g_packs.said) {
        return;
    }
    g_packs.said = true;
#ifdef COOP_MOONFACTORY
    const int mods_run = GameModsNow().count;
#else
    constexpr int mods_run = 0;
#endif
    coop::LogLine("hello: %s\n", mods_run == 0 ? "no mods" : (std::to_string(mods_run) + " mods").c_str());
}

// The folder a script's name is counted from, as the log may say it.
std::string FolderOf(const coop::ScriptFile &script) {
    fs::path folder = script.file.parent_path();
    for (std::ptrdiff_t up = std::count(script.name.begin(), script.name.end(), '/'); up > 0; --up) {
        folder = folder.parent_path();
    }
    return PathsDisplay(folder);
}

void ReadScripts(const std::stop_token &stop, std::vector<coop::ScriptFile> files) {
    const auto        began = std::chrono::steady_clock::now();
    const std::string folder = files.empty() ? "no folder" : FolderOf(files.front());
    const std::optional<coop::ScriptSet> set = coop::ReadScriptSet(std::move(files), stop);
    if (!set) {
        return; // (the process ends, or the game changed its folder: read anew)
    }
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
    coop::LogLine("hello: scripts %d (%d unread), %d KB, %s from %s, read in %lld ms\n", set->scripts, set->unread,
                  static_cast<int>(set->bytes / 1024), coop::HexOf(set->digest).substr(0, 16).c_str(), folder.c_str(), ms);
    g_scripts.set = *set;
    g_scripts.done.store(true, std::memory_order_release);
}

// Whether the scripts' digest is there; the first call begins its read.
bool ScriptsRead() {
    std::unique_lock<std::mutex> held(g_scripts.lock);
    if (!g_scripts.told) {
        held.unlock();
        // (the game finds its scripts at the first one it asks for; asked here for one it does not have, it finds them now)
        const auto began = std::chrono::steady_clock::now();
        static_cast<void>(luau_runtime::ModuleForScript("event/coop-none.stb"));
        const long long us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - began).count();
        coop::LogLine("hello: the game found its scripts, asked before any place, in %lld us\n", us);
        held.lock();
        g_scripts.told = true; // (told nothing: it has no scripts folder)
    }
    if (!g_scripts.begun) {
        g_scripts.begun = true;
        g_scripts.reader = std::jthread(); // (one of an older index: ended first)
        g_scripts.done.store(false, std::memory_order_relaxed);
        g_scripts.reader = std::jthread(ReadScripts, std::move(g_scripts.files));
        g_scripts.files.clear();
    }
    return !g_scripts.held_for_test && g_scripts.done.load(std::memory_order_acquire);
}

// The step's math is src\fixmath's, linked into this build whatever the CPU (lobby.hpp: math): one value a build.
coop::session::MathMode Math() {
    return coop::session::MathMode::kFixed1;
}

} // namespace

void CoopSeamDataPack(const CoopPathChar *location, const std::shared_ptr<const vfs::Mount> &mount) {
    g_packs.begun = g_packs.said = false;
    if (location == nullptr) {
        g_packs.told.clear();
        return;
    }
    const std::u8string file = fs::path(location).filename().u8string();
    std::string         name(file.begin(), file.end());
    if (vfs::FoldKey(name).ends_with(".zip")) {
        name.resize(name.size() - 4);
    }
    if (mount && !g_packs.told.empty() && !g_packs.told.back().mount && g_packs.told.back().name == name) {
        g_packs.told.pop_back(); // (told before it was opened: now it is)
    }
    g_packs.told.push_back(Pack{std::move(name), mount});
}

void CoopSeamDataPacksOff() {
    g_packs.begun = g_packs.said = false;
    // (the pack being opened is the one that stopped them all; none was: their list itself)
    Pack stopped{"datapacks.json", nullptr};
    if (!g_packs.told.empty() && !g_packs.told.back().mount) {
        stopped = g_packs.told.back();
    }
    g_packs.told.assign(1, std::move(stopped));
}

void CoopSeamScripts(const std::unordered_map<std::string, std::filesystem::path> &modules) {
    const std::lock_guard<std::mutex> held(g_scripts.lock);
    g_scripts.files.clear();
    g_scripts.files.reserve(modules.size());
    for (const auto &[name, file] : modules) {
        g_scripts.files.push_back({name, file});
    }
    g_scripts.told = true;
    g_scripts.begun = false;
}

namespace coop::lobby {

void HoldScriptsForTest(bool held) {
    g_scripts.held_for_test = held;
}

void HelloReadAhead() {
    static_cast<void>(ScriptsRead());
    static_cast<void>(PacksRead());
}

bool GameModsChanged() {
#ifdef COOP_MOONFACTORY
    return GameModsNow().digest != g_mods.said;
#else
    return false;
#endif
}

std::optional<session::Hello> OwnHello() {
    using session::StepSetting;
    const bool scripts = ScriptsRead(), packs = PacksRead(); // (both begun by the first call)
    if (!scripts || !packs) {
        return std::nullopt;
    }
    ReadData();
    SayMods();
    session::Hello hello;
    hello.release = kRelease;
    hello.build = kBuildCommit;
    hello.region = g_loaded.region;
    hello.language = static_cast<std::uint8_t>(LanguageCode);
    hello.data = g_loaded.data;
    hello.packs = static_cast<std::uint16_t>(std::count_if(g_packs.told.begin(), g_packs.told.end(), [](const Pack &pack) { return pack.mount != nullptr; }));
    hello.mods = PacksDigest();
    hello.pack_list = session::PackListOf(g_packs.set.packs);
    hello.math = Math();
    hello.scripts = g_scripts.set.digest;
#ifdef COOP_MOONFACTORY
    hello.game_mods = GameModsNow();
    g_mods.said = hello.game_mods.digest;
#endif
    const Config &config = ConfigGet();
    hello.settings[static_cast<int>(StepSetting::kMoreMonsters)] = config.more_monsters ? 1 : 0;
    hello.settings[static_cast<int>(StepSetting::kTransformationStats)] = config.transformation_stats ? 1 : 0;
    hello.settings[static_cast<int>(StepSetting::kTransformationExp)] = config.transformation_exp ? 1 : 0;
    hello.settings[static_cast<int>(StepSetting::kSharedBadgeExp)] = config.shared_badge_exp ? 1 : 0;
    hello.settings[static_cast<int>(StepSetting::kSphedaHandicap)] = std::clamp(config.spheda_handicap, 0, kSphedaHandicapMax);
    hello.settings[static_cast<int>(StepSetting::kAutoUseEventItem)] = config.auto_use_event_item ? 1 : 0;
    hello.said = session::kAllSaid;
    return hello;
}

} // namespace coop::lobby
