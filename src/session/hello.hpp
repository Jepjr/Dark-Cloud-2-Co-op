// hello.hpp: the Hello, every axis two copies can differ on, and the joiner's judgement of a host's (design-principles C5;
// plan.md stage 3 item 8, stage 7 task 3). Jep, 2026-12-09.
// A copy that would join asks the host's copy for its Hello (wire kHelloAsk); the host's transport answers on its reader
// thread with the same bytes for every asker and keeps nothing of it (transport Endpoint::SetHello), so a joiner refused, or
// one that never comes back, leaves the host as it was (DC1 R3 row 2: a refused joiner made the host deaf for the session).
// The joiner compares the host's Hello with its own, axis by axis, and refuses itself with each difference's reason in plain
// words; the host shows nothing (C5: "on the joiner's side only"). The host judges too, by one number (HelloFit) in the joiner's
// lobby word: no seat for a copy that never compared, or whose Hello has changed since (DC1 DCO-793). Each difference is a reason
// code (Axis, and the setting for kSettings) for the lobby's window (mockup 6: "not drawn here"), and its words for the log.
// The axes, each a field and a tag on the wire:
//   release   the release a player names (core\build_id.hpp kRelease)
//   build     our commit the build was made from (kBuildCommit): one release, one build
//   region    the disc: PAL or USA (setup-decisions 20: never one session), from data.json's source_sha256
//   language  the language the game runs in (its LanguageCode): named, never refused (C5; DCO2-NEW-coop-s7-pal-lang, DC1's
//             DCO-946): two PAL copies in different languages play together, each reading its own; what the step reads of
//             a message window is the same on every copy (players text_windows.cpp)
//   data      data.json's output_sha256: the extracted disc data, by content
//   mods      the datapacks the game loaded: how many (said, never compared) and one SHA-256 over what the step can read of them, in load
//             order (lobby\hello_packs.ipp: not their pictures, notes, archive or layout); then each that counts by name (a field of
//             its own each, tags from kPackTag: an older release steps over them), for the refusal's words alone
//   math      how the step's math is done: the game's own library (src\fixmath, musl's, the same bits on every CPU; s7-fixed-math),
//             or, in a release before it, the runtime's (ucrtbase) on its FMA3 path or not (stage5-review root 6; plan K13)
//   settings  config.json's settings the step reads (plan.md 2.8): named, never refused (the joiner plays on the host's for the
//             session, its own config.json kept: DC1 DCO-26, DCO2-NEW-coop-s7-host-settings); debug_mode is not one: the host's
//             in co-op (mockup 7, SD 119), carried, never refused
//   scripts   the Luau scripts the game runs, by content (core\sha256.hpp ReadScriptSet): the folder it takes them from is the player's to edit
//             (scripts\ beside the data goes before the exe's own), and an edited one is compiled again
//             (DCO2-NEW-coop-s14-hello-scripts)
//   game-mods the MoonFactory mods the game runs that change it (DC1 netplay_hello.cpp PutMods), in load order: how many, one SHA-256
//             over all of them, and each by name as far as the answer has room (a field of its own each, tags from kModTag: an
//             older release steps over them). None in a build without MoonFactory. A "local" mod is left out (DCO2-NEW-coop-mf-mod-set)
// On the wire (design-principles C3: a blob has a version, tags and lengths): [kHelloFormat] then each field [tag][length][bytes],
// tags rising. A tag this copy does not know (a later release's axis) is stepped over by its length; one it knows that is
// missing leaves its axis unsaid, which differs from anything: so a copy of any release can still read the host's release
// and say it. Written by wire::Writer and read by wire::Reader alone.
// Game-free (plan.md 8.1 R5): the game's values come from lobby\hello_fill.cpp; built alone by session-selftest.cpp ("hello").
// DC1's netplay_hello.* (reuse.md: new): its one packed struct of ~60 fields mixed the axes with merge details and game
// settings and took delay and tick rate unclamped; here the axes alone, every value checked.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/core/sha256.hpp"
#include "coop/transport/socket.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

// Each axis: its tag on the wire is its number + 1, and its reason code.
enum class Axis : std::uint8_t { kRelease, kBuild, kRegion, kLanguage, kData, kMods, kMath, kSettings, kScripts, kGameMods, kCount };
const char *AxisName(Axis axis);

enum class Region : std::uint8_t { kUnknown, kPal, kUsa, kCount };
const char *RegionName(Region region); // "PAL", "USA", "another"

// kFixed1: src\fixmath as it is now (musl 1.2.5's math); a change to any of its results is a new value, never this one.
enum class MathMode : std::uint8_t { kUnknown, kRuntimeFma3, kRuntimePlain, kFixed1, kCount };
const char *MathModeName(MathMode mode);

// config.json's settings the step reads (plan.md 2.8), each a whole number in its range.
enum class StepSetting : std::uint8_t {
    kMoreMonsters,        // game.more_monsters
    kTransformationStats, // game.transformation_stats
    kTransformationExp,   // game.transformation_exp
    kSharedBadgeExp,      // game.shared_badge_exp
    kSphedaHandicap,      // game.spheda_handicap, 0 to 5
    kAutoUseEventItem,    // game.auto_use_event_item
    kCount
};
inline constexpr int kStepSettings = static_cast<int>(StepSetting::kCount);
const char *StepSettingKey(StepSetting setting);   // "game.more_monsters"
const char *StepSettingLabel(StepSetting setting); // "More monsters", as the port's Game page names it
std::string StepSettingValue(StepSetting setting, int value); // "On", "Off", "+2"

inline constexpr std::uint8_t kHelloFormat = 1;
inline constexpr std::size_t  kMaxHelloText = 64; // release and build: printable ASCII, at most this many

// A text for the join window: at most `most` characters of it.
inline std::string Clipped(const std::string &text, std::size_t most) {
    return text.size() <= most ? text : text.substr(0, most - 3) + "...";
}
// A mod that changes the game, as the Hello says it. Every player runs the exact same ones.
enum class ModRole : std::uint8_t {
    kRequired, // every player has it (a mod that says no role, or one we do not know)
    kHostOnly, // made for one copy to run for the others: no co-op game does that yet, so it is refused in words
    kCount
};
inline constexpr std::size_t   kMaxHelloMods = 32;     // held at most (one past them is in the digest alone)
inline constexpr std::size_t   kMaxModName = 40;       // its name's bytes: longer is cut (id and version: kMaxHelloText, never cut)
inline constexpr std::size_t   kMaxModSettings = 64;  // its settings named apart at most
inline constexpr std::uint8_t  kModTag = 64;           // the first mod's tag on the wire; every axis is under it
struct HelloMod {
    std::string   id;
    std::string   name; // for the words alone, never compared; empty: its id is shown
    std::string   version;
    std::uint64_t files = 0;    // its files, by content
    std::uint64_t settings = 0; // its settings that must be alike, all of them
    // One byte of each such setting's own digest, in its manifest's order (the first kMaxModSettings): two copies with the same files have
    // the same settings, so where the bytes differ the joiner names the setting from its own copy. A byte alike by chance names none.
    std::vector<std::uint8_t> setting_checks;
    std::vector<std::string>  setting_names; // ... their names on this copy, never sent
    ModRole       role = ModRole::kRequired;
    bool          native = false; // its native library runs (each player trusts it on their own PC, and it may fail to load)
    friend bool   operator==(const HelloMod &, const HelloMod &) = default;
};
struct GameMods {
    std::uint8_t          count = 0; // 255: that many or more
    Sha256Digest          digest{};  // over every mod in load order, past kMaxHelloMods too; all zero: none
    std::vector<HelloMod> mods;      // the first of them
    friend bool           operator==(const GameMods &, const GameMods &) = default;
};
// The mods as a Hello says them, from all of a copy's in load order ("local" ones left out by the caller).
// (inline, as RefusalWords: lobby calls both, and must not reach this module's sockets for them, nor session SHA-256: the closure count)
inline GameMods GameModsOf(std::vector<HelloMod> all) {
    GameMods set;
    if (all.empty()) {
        return set;
    }
    Sha256 sha;
    for (HelloMod &mod : all) {
        sha.Add(mod.id.c_str(), mod.id.size() + 1); // (each with its terminating zero: one never runs into the next)
        sha.Add(mod.version.c_str(), mod.version.size() + 1);
        sha.Add(&mod.files, sizeof mod.files);
        sha.Add(&mod.settings, sizeof mod.settings);
        const unsigned char last[] = {static_cast<unsigned char>(mod.role), static_cast<unsigned char>(mod.native ? 1 : 0)};
        sha.Add(last, sizeof last);
        const auto plain = [](const std::string &text) { return std::all_of(text.begin(), text.end(), [](char c) { return c >= 0x20 && c <= 0x7E; }); };
        mod.name = plain(mod.name) ? Clipped(mod.name, kMaxModName) : ""; // (the message window's letters alone: else its id is shown)
        mod.setting_checks.resize(std::min(mod.setting_checks.size(), kMaxModSettings));
        mod.setting_names.resize(mod.setting_checks.size());
    }
    set.count = static_cast<std::uint8_t>(std::min<std::size_t>(all.size(), 255));
    set.digest = sha.Done();
    // (one for the host alone past the list takes its last place: refused in words, though both copies run it)
    const auto host_only = std::find_if(all.begin(), all.end(), [](const HelloMod &mod) { return mod.role == ModRole::kHostOnly; });
    if (host_only != all.end() && static_cast<std::size_t>(host_only - all.begin()) >= kMaxHelloMods) {
        std::swap(all[kMaxHelloMods - 1], *host_only);
    }
    all.resize(std::min(all.size(), kMaxHelloMods));
    set.mods = std::move(all);
    return set;
}

// A datapack that holds something everyone needs alike, or one its copy could not read. The name and the hash serve the words; what refuses
// is Hello::mods alone.
struct HelloPack {
    std::string   name;           // plain letters, at most kMaxPackName
    std::uint64_t hash = 0;       // what counts of it; 0: nothing that could be read
    bool          unread = false; // it, or a file in it, could not be read on that PC
    bool          more = false;   // no pack: the list goes on past what is named
    friend bool   operator==(const HelloPack &, const HelloPack &) = default;
};
inline constexpr std::size_t  kMaxHelloPacks = 6; // named at most (DC1's kSameEntries)
inline constexpr std::size_t  kMaxPackName = 28;
inline constexpr std::uint8_t kPackTag = 32; // the first one's tag on the wire: past every axis's, before the mods'
// The packs as a Hello says them, from all of a copy's that count (inline as GameModsOf: lobby calls it).
inline std::vector<HelloPack> PackListOf(std::vector<HelloPack> all) {
    for (HelloPack &pack : all) {
        std::replace_if(pack.name.begin(), pack.name.end(), [](char c) { return c < 0x20 || c > 0x7E; }, '?');
        pack.name = pack.name.empty() ? "?" : Clipped(pack.name, kMaxPackName);
    }
    if (all.size() > kMaxHelloPacks) {
        all.resize(kMaxHelloPacks);
        all.back() = HelloPack{};
        all.back().more = true;
    }
    return all;
}

struct Hello {
    std::string   release;
    std::string   build;
    Region        region = Region::kUnknown;
    std::uint8_t  language = 0;
    Sha256Digest  data{};
    std::uint16_t packs = 0;
    Sha256Digest  mods{};
    std::vector<HelloPack> pack_list;
    MathMode      math = MathMode::kUnknown;
    std::int32_t  settings[kStepSettings] = {};
    Sha256Digest  scripts{};               // all zero: the game has no script of its own to run
    GameMods      game_mods;
    bool          foreign_setting = false; // a setting this copy does not know was said (a later release's)
    std::uint16_t said = 0;                // one bit an axis: its field was read (WriteHello says all)
    friend bool operator==(const Hello &, const Hello &) = default;
};
inline constexpr std::uint16_t kAllSaid = (1u << static_cast<int>(Axis::kCount)) - 1u;

// The Hello's bytes, whole (false, the writer refused, when a text is too long: the sender sends nothing).
bool WriteHello(wire::Writer &w, const Hello &hello);
std::vector<unsigned char> HelloBytes(const Hello &hello); // empty when WriteHello refuses
// The Hello from the reader's bytes to their end: nothing when any field does not fit (said once, counted: wire.Refused).
std::optional<Hello> ReadHello(wire::Reader &r);

struct Difference {
    Axis        axis;
    StepSetting setting; // kSettings only (kCount for a foreign setting)
    std::string reason;  // plain words, to the joiner: "The host plays the USA disc; you play PAL."
    std::string value{}; // a step setting Named gives: it and the host's value, "More monsters Off"
};
// Every axis on which the host's Hello differs from this copy's and that refuses the join, in Axis order. An axis that another
// explains is left out: the build when the release differs, the data when the region does, the scripts when either of the first
// two does (a build brings its own), and mods the host's game does not say when either differs. The language and a step setting's
// value are never one (Named says them); the settings refuse only unsaid or with one this copy does not know.
std::vector<Difference> Compare(const Hello &mine, const Hello &host);
// All that refuses a join, as one number: the same on two copies when, and only when, Compare finds no difference between them (every
// axis but the language and the step settings' values, a new one with no line here). 0: a copy no other fits (a mod for the host alone).
std::uint64_t HelloFit(const Hello &hello);
// The axes on which the host's Hello differs from this copy's and that never refuse, in plain words for the log: the language
// ("The host plays in English; you play in French."), when both say it, and each step setting whose value differs, which the
// joiner takes for the session ("You play with the host's More monsters: On (yours: Off).": the joiner's join answer says it).
std::vector<Difference> Named(const Hello &mine, const Hello &host);
// What the joiner is told of the step settings it takes ("" when none differs): one by its reason; more, the first two by
// their values and how many are left ("You play with the host's settings: More monsters Off, Spheda handicap +2 and 3 more."):
// two lines of the lobby's window, whose box runs off the screen past three.
std::string SettingsWords(const std::vector<Difference> &named);

// The joiner's side: ask one host, judge its answer.
struct Verdict {
    bool                    readable = true; // false: the answer's Hello does not read (another format: an older or later release)
    std::vector<Difference> differences;     // readable and empty: the same, the join may go on
    std::vector<Difference> named;           // what differs and never refuses (Named): said beside the verdict
    std::string             settings;        // the step settings among them as the joiner is told them (SettingsWords)
    std::optional<Hello>    host;
    bool same() const {
        return readable && differences.empty();
    }
};
// The verdict in plain words, one line: "the same as the host's" or the reasons, each "<axis>: <reason>"; then what is named
// beside it, each " (<axis>: <words>)".
std::string VerdictText(const Verdict &verdict);
// A refusal as the join window says it: its first difference in full, then how many more there are (the log has each). At most
// kMaxWindowWords bytes, all the game's message window holds: three reasons one under the other were cut there.
inline constexpr std::size_t kMaxWindowWords = 192;
inline std::string RefusalWords(const Verdict &verdict) {
    std::string words = "This game cannot be joined.\n";
    if (!verdict.readable) {
        return words + "The host plays another release.";
    }
    if (verdict.differences.empty()) {
        return words;
    }
    words += verdict.differences.front().reason;
    const std::size_t more = verdict.differences.size() - 1;
    return words + (more == 0 ? "" : more == 1 ? "\nAnd 1 more." : "\nAnd " + std::to_string(more) + " more.");
}

class Greeting {
public:
    // The nonce tells this ask's answer from any other's: the caller's own number (each ask anew, a new nonce).
    Greeting(transport::Address host, std::uint32_t nonce) : host_(host), nonce_(nonce) {}
    const transport::Address &host() const {
        return host_;
    }
    // The ask, by the endpoint's one sender to the host's address (again as often as the caller likes: the host keeps nothing).
    void Ask(transport::Endpoint &endpoint) const;
    // The host may be in this same home (DC1 NetSocketLanSearch): each ask goes out on the home network too, and the first answer
    // with its nonce is taken from whoever sends it.
    void SearchLan(transport::Endpoint &endpoint);
    // The verdict when `received` is this ask's answer (kHelloAnswer from the host's address, with its nonce); else nothing.
    std::optional<Verdict> Judge(const transport::Received &received, const Hello &mine) const;
    // Whether `received` is this ask's answer that the host is there and its Hello not whole yet (the nonce alone): ask again.
    bool NotYet(const transport::Received &received) const;

private:
    // The Hello's bytes in this ask's answer (none: not whole yet); nothing when `received` is no answer to it.
    std::optional<wire::Reader> AnswerTo(const transport::Received &received) const;

    transport::Address host_;
    std::uint32_t      nonce_;
    bool               lan_ = false;
};

} // namespace coop::session
