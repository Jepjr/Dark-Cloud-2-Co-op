// hello.cpp: the Hello written, read, compared and asked (hello.hpp). Jep, 2026-12-09.
#include "coop/session/hello.hpp"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "coop/core/session_setting.hpp"
#include "coop/wire/datagram.hpp"

namespace coop::session {
namespace {

constexpr std::uint8_t Tag(Axis axis) {
    return static_cast<std::uint8_t>(static_cast<int>(axis) + 1);
}
constexpr std::uint16_t Bit(Axis axis) {
    return static_cast<std::uint16_t>(1u << static_cast<int>(axis));
}

struct SettingLine { // (its key and range: the session's first settings, core\session_setting.hpp)
    StepSetting setting;
    const char *label;
};
constexpr SettingLine kSettingLines[] = {
    {StepSetting::kMoreMonsters, "More monsters"},
    {StepSetting::kTransformationStats, "Transformation stats"},
    {StepSetting::kTransformationExp, "Transformation EXP"},
    {StepSetting::kSharedBadgeExp, "Shared badge EXP"},
    {StepSetting::kSphedaHandicap, "Spheda handicap"},
    {StepSetting::kAutoUseEventItem, "Auto-use event items"},
};
static_assert(std::size(kSettingLines) == kStepSettings, "one line a setting, in enum order");

const SettingLine &LineOf(StepSetting setting) {
    return kSettingLines[static_cast<int>(setting)];
}

// The game's language numbers (its LanguageCode), as its debug menu names them.
const char *LanguageName(int code) {
    static constexpr const char *kNames[] = {"Japanese", "English", "French", "German", "Italian", "Spanish", "Chinese", "Korean"};
    return code >= 0 && code < static_cast<int>(std::size(kNames)) ? kNames[code] : "another language";
}

// The language axis in plain words: "The host plays in English; you play in French."
std::string LanguageWords(const Hello &mine, const Hello &host) {
    return std::string("The host plays in ") + LanguageName(host.language) + "; you play in " + LanguageName(mine.language) + ".";
}

// (a build with MoonFactory in it is "<commit>-mf-<its patches' mark>", build.ps1: said, as its commit may be the other's)
std::string Short(const std::string &build) {
    const std::size_t mf = build.find("-mf-");
    return (build.size() > 7 ? build.substr(0, 7) : build) + (mf != std::string::npos ? " with MoonFactory " + build.substr(mf + 4, 6) : "");
}

// Two builds of one commit, one with a mod in it ("<commit>-mods-<the names' mark>", build.ps1: the launcher's switch): the
// words that say what to change; "" when the builds differ some other way.
std::string SwitchWords(const std::string &mine, const std::string &host) {
    const std::size_t at_mine = mine.find("-mods-"), at_host = host.find("-mods-");
    if ((at_mine == std::string::npos) == (at_host == std::string::npos) || mine.substr(0, at_mine) != host.substr(0, at_host)) {
        return "";
    }
    return std::string(at_host != std::string::npos ? "The host plays with a mod switched on in the launcher; you play without it."
                                                    : "You play with a mod switched on in the launcher; the host plays without it.") +
           " Both players need the same choice there.";
}

// One field: [tag][length][bytes], its bytes written by `fill` into a field of at most 255; false (nothing written) when
// they do not fit, and then the whole Hello is refused: never a cut one.
template <typename Fill> bool Field(wire::Writer &w, Axis axis, Fill fill) {
    unsigned char bytes[255];
    wire::Writer  field(bytes);
    if (!fill(field) || !field.ok()) {
        return false;
    }
    w.put(Tag(axis));
    w.put(static_cast<std::uint8_t>(field.size()));
    w.bytes(bytes, field.size());
    return w.ok();
}

bool PutText(wire::Writer &w, const std::string &text) {
    if (text.size() > kMaxHelloText) {
        return false;
    }
    w.bytes(text.data(), text.size());
    return true;
}

std::optional<std::string> TakeText(wire::Reader &r, std::size_t size, const char *name) {
    r.fits(size <= kMaxHelloText, name, static_cast<long long>(size));
    std::string text;
    for (std::size_t i = 0; i < size && r.ok(); ++i) {
        const auto c = r.take<std::uint8_t>(name);
        r.fits(c >= 0x20 && c <= 0x7E, name, c);
        text += static_cast<char>(c);
    }
    return r.ok() ? std::optional<std::string>(text) : std::nullopt;
}

Sha256Digest TakeDigest(wire::Reader &r, const char *name) {
    Sha256Digest digest{};
    for (std::uint8_t &byte : digest) {
        byte = r.take<std::uint8_t>(name);
    }
    return digest;
}

void PutDigest(wire::Writer &w, const Sha256Digest &digest) {
    for (std::uint8_t byte : digest) {
        w.put(byte);
    }
}

constexpr std::size_t kMaxHello = wire::kHelloAskSize - sizeof(std::uint32_t); // the answer holds the ask's nonce too
constexpr std::size_t kModSetSize = 2 + 2 * sizeof(std::uint8_t) + sizeof(Sha256Digest); // the axis's own field, whole
static_assert(static_cast<int>(Axis::kCount) < kPackTag && kPackTag + kMaxHelloPacks <= kModTag && kModTag + kMaxHelloMods <= 255,
              "the packs' tags are past every axis's, the mods' past those");
constexpr std::uint8_t kPackUnread = 1, kPackMore = 2; // a pack's flags on the wire

// One mod's field, whole; empty when a text of it is too long.
std::vector<unsigned char> ModField(std::size_t index, const HelloMod &mod) {
    unsigned char bytes[2 + 255];
    wire::Writer  f(bytes + 2, 255);
    bool          fits = !mod.id.empty() && mod.name.size() <= kMaxModName && mod.setting_checks.size() <= kMaxModSettings;
    for (const std::string *text : {&mod.id, &mod.name, &mod.version}) {
        f.put(static_cast<std::uint8_t>(text->size()));
        fits = fits && PutText(f, *text);
    }
    f.put(mod.files);
    f.put(mod.settings);
    f.put(static_cast<std::uint8_t>(mod.role));
    f.put(static_cast<std::uint8_t>(mod.native ? 1 : 0));
    f.put(static_cast<std::uint8_t>(mod.setting_checks.size()));
    f.bytes(mod.setting_checks.data(), mod.setting_checks.size());
    if (!fits || !f.ok()) {
        return {};
    }
    bytes[0] = static_cast<unsigned char>(kModTag + index);
    bytes[1] = static_cast<unsigned char>(f.size());
    return std::vector<unsigned char>(bytes, bytes + 2 + f.size());
}

// The datapacks that count, each in a field of its own: false when one does not fit (PackListOf made it fit).
bool PutPacks(std::vector<unsigned char> &out, const std::vector<HelloPack> &packs) {
    if (packs.size() > kMaxHelloPacks) {
        return false;
    }
    for (std::size_t i = 0; i < packs.size(); ++i) {
        const HelloPack &pack = packs[i];
        unsigned char    bytes[2 + sizeof(std::uint8_t) + sizeof pack.hash + kMaxPackName];
        wire::Writer     f(bytes);
        f.put(static_cast<std::uint8_t>(kPackTag + i));
        f.put(static_cast<std::uint8_t>(sizeof(std::uint8_t) + sizeof pack.hash + pack.name.size()));
        f.put(static_cast<std::uint8_t>((pack.unread ? kPackUnread : 0) | (pack.more ? kPackMore : 0)));
        f.put(pack.hash);
        f.bytes(pack.name.data(), pack.name.size());
        if (!f.ok()) {
            return false;
        }
        out.insert(out.end(), f.data(), f.data() + f.size());
    }
    return true;
}

HelloPack TakePack(wire::Reader &r) {
    HelloPack  pack;
    const auto flags = r.within(r.take<std::uint8_t>("hello: a pack's flags"), 0, kPackUnread | kPackMore, "hello: a pack's flags");
    pack.unread = (flags & kPackUnread) != 0;
    pack.more = (flags & kPackMore) != 0;
    pack.hash = r.take<std::uint64_t>("hello: a pack's hash");
    r.fits(r.left() <= kMaxPackName, "hello: a pack's name", static_cast<long long>(r.left()));
    pack.name = r.ok() ? TakeText(r, r.left(), "hello: a pack's name").value_or("") : "";
    return pack;
}

// The packs' and the mods' own fields, after every axis's (tags rising): the mods axis's own first, then each pack's, then each mod's as
// far as they fit the answer.
bool PutGameMods(wire::Writer &w, const GameMods &set, const std::vector<HelloPack> &packs) {
    std::vector<unsigned char> named;
    if (!PutPacks(named, packs)) {
        return false;
    }
    std::uint8_t count = 0;
    for (const HelloMod &mod : set.mods) {
        const std::vector<unsigned char> field = ModField(count, mod);
        if (field.empty()) {
            return false;
        }
        if (count == kMaxHelloMods || w.size() + kModSetSize + named.size() + field.size() > kMaxHello) {
            break;
        }
        named.insert(named.end(), field.begin(), field.end());
        ++count;
    }
    if (!Field(w, Axis::kGameMods, [&](wire::Writer &f) {
            f.put(set.count);
            f.put(count);
            PutDigest(f, set.digest);
            return true;
        })) {
        return false;
    }
    w.bytes(named.data(), named.size());
    return w.ok();
}

HelloMod TakeMod(wire::Reader &r) {
    HelloMod   mod;
    const auto text = [&r](std::size_t least, std::size_t most, const char *name) {
        const auto size = r.within(r.take<std::uint8_t>(name), static_cast<std::int64_t>(least), static_cast<std::int64_t>(most), name);
        return TakeText(r, size, name).value_or("");
    };
    mod.id = text(1, kMaxHelloText, "hello: a mod's id");
    mod.name = text(0, kMaxModName, "hello: a mod's name");
    mod.version = text(0, kMaxHelloText, "hello: a mod's version");
    mod.files = r.take<std::uint64_t>("hello: a mod's files");
    mod.settings = r.take<std::uint64_t>("hello: a mod's settings");
    mod.role = static_cast<ModRole>(r.within(r.take<std::uint8_t>("hello: a mod's role"), 0, static_cast<int>(ModRole::kCount) - 1, "hello: a mod's role"));
    mod.native = r.within(r.take<std::uint8_t>("hello: a mod's native part"), 0, 1, "hello: a mod's native part") != 0;
    mod.setting_checks.resize(r.within(r.take<std::uint8_t>("hello: a mod's settings named"), 0, static_cast<std::int64_t>(kMaxModSettings), "hello: a mod's settings named"));
    for (std::uint8_t &check : mod.setting_checks) {
        check = r.take<std::uint8_t>("hello: a mod's setting");
    }
    return mod;
}

std::string ModName(const HelloMod &mod) {
    return Clipped(mod.name.empty() ? mod.id : mod.name, 28);
}

const HelloMod *Find(const GameMods &set, const std::string &id) {
    const auto at = std::find_if(set.mods.begin(), set.mods.end(), [&id](const HelloMod &mod) { return mod.id == id; });
    return at != set.mods.end() ? &*at : nullptr;
}

// How one mod both games run differs, in the player's words; "" when it is the same.
std::string ModDiffers(const HelloMod &mine, const HelloMod &host) {
    const std::string name = "The mod " + ModName(mine);
    if (mine.version != host.version) {
        return name + " is version " + Clipped(mine.version, 16) + " here, " + Clipped(host.version, 16) + " on the host's game.";
    }
    if (mine.files != host.files || mine.role != host.role) { // (the role is a file's word)
        return name + " has other files here than on the host's game.";
    }
    if (mine.settings != host.settings) {
        std::string which;
        int         more = 0;
        const bool  same_list = mine.setting_checks.size() == host.setting_checks.size() && mine.setting_names.size() == mine.setting_checks.size();
        for (std::size_t i = 0; same_list && i < mine.setting_checks.size(); ++i) {
            if (mine.setting_checks[i] != host.setting_checks[i]) {
                more += which.empty() ? 0 : 1;
                which = which.empty() ? ": " + Clipped(mine.setting_names[i], 28) : which;
            }
        }
        return name + " has other settings here than on the host's game" + which + (more != 0 ? " and " + std::to_string(more) + " more" : "") + ".";
    }
    if (mine.native != host.native) {
        return name + (mine.native ? " runs its native part here, not on the host's game." : " runs its native part on the host's game, not here.");
    }
    return "";
}

// Why the two games' mods keep the joiner out, mod by mod (DC1 ModsRefusal): the first in full, then how many more; "" when they do not.
std::string GameModsWords(const GameMods &mine, const GameMods &host) {
    for (const GameMods *set : {&mine, &host}) {
        for (const HelloMod &mod : set->mods) {
            if (mod.role == ModRole::kHostOnly) {
                return "The mod " + ModName(mod) + (set == &mine ? " (yours)" : " (the host's)") +
                       " is for the host alone, which co-op cannot play with yet: turn it off.";
            }
        }
    }
    if (mine.count == host.count && mine.digest == host.digest) {
        return "";
    }
    std::string first;
    int         more = 0;
    const auto  add = [&](const std::string &words) {
        if (!words.empty()) {
            more += first.empty() ? 0 : 1;
            first = first.empty() ? words : first;
        }
    };
    // (a side that names fewer than it runs: one not found there may be among the rest)
    const bool mine_all = mine.mods.size() == mine.count, host_all = host.mods.size() == host.count;
    for (const HelloMod &mod : mine.mods) {
        if (const HelloMod *there = Find(host, mod.id)) {
            add(ModDiffers(mod, *there));
        } else if (host_all) {
            add("The mod " + ModName(mod) + " is on here, not on the host's game.");
        }
    }
    for (const HelloMod &mod : host.mods) {
        if (mine_all && Find(mine, mod.id) == nullptr) {
            add("The mod " + ModName(mod) + " is on the host's game, not here.");
        }
    }
    if (first.empty()) {
        return mine_all && host_all ? "Your mods are the host's, but they load in another order."
                                    : "Your mods differ from the host's, past the first " + std::to_string(std::min(mine.mods.size(), host.mods.size())) + ".";
    }
    return first + (more == 0 ? "" : more == 1 ? " 1 more mod differs." : " " + std::to_string(more) + " more mods differ.");
}

// Why the two games' datapacks keep the joiner out (DC1 SameDataDiffers): the first in full, then how many more. One a PC could not read
// comes first: whether it differs is not known (DCO-4236).
std::string PacksWords(const Hello &mine, const Hello &host) {
    std::string first;
    int         more = 0;
    const auto  add = [&](const std::string &words) {
        more += first.empty() ? 0 : 1;
        first = first.empty() ? words : first;
    };
    const auto named = [](const Hello &on, const std::string &name) {
        const auto at = std::find_if(on.pack_list.begin(), on.pack_list.end(), [&name](const HelloPack &pack) { return !pack.more && pack.name == name; });
        return at != on.pack_list.end() ? &*at : nullptr;
    };
    const auto has = [](const Hello &on, const HelloPack &pack) { // (whatever it is called there)
        return std::any_of(on.pack_list.begin(), on.pack_list.end(), [&pack](const HelloPack &held) { return !held.unread && held.hash == pack.hash; });
    };
    const auto goes_on = [](const Hello &on) { return !on.pack_list.empty() && on.pack_list.back().more; };
    for (const Hello *on : {&mine, &host}) {
        for (const HelloPack &pack : on->pack_list) {
            if (pack.unread) {
                add((on == &mine ? "Your game" : "The host's game") + std::string(" could not read the datapack ") + pack.name + ".");
            }
        }
    }
    for (const Hello *on : {&mine, &host}) {
        const Hello &facing = on == &mine ? host : mine;
        for (const HelloPack &pack : on->pack_list) {
            if (pack.unread || pack.more || has(facing, pack)) {
                continue;
            }
            const HelloPack *there = named(facing, pack.name);
            if (there != nullptr) {
                if (!there->unread && on == &mine) { // (said once, and one a PC could not read is said above)
                    add("The datapack " + pack.name + " has other contents here than on the host's game.");
                }
            } else if (!goes_on(facing)) { // (else it may be among the rest)
                add("The datapack " + pack.name + (on == &mine ? " is on here, not on the host's game." : " is on the host's game, not here."));
            }
        }
    }
    if (!first.empty()) {
        return first + (more == 0 ? "" : more == 1 ? " 1 more datapack differs." : " " + std::to_string(more) + " more datapacks differ.");
    }
    if (!mine.pack_list.empty() && !host.pack_list.empty() && !goes_on(mine) && !goes_on(host)) {
        return "Your datapacks are the host's, but they load in another order.";
    }
    return host.packs != mine.packs ? "Your datapacks differ from the host's: the host loads " + std::to_string(host.packs) + ", you load " +
                                          std::to_string(mine.packs) + "."
                                    : "Your datapacks differ from the host's: as many, with other contents.";
}

// A field's bytes, read whole from its own reader: false (the message refused) when they do not read as its axis.
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch" // (no default: an axis added without its reader does not build)
bool ReadField(Axis axis, wire::Reader &r, std::size_t size, Hello &hello) {
    switch (axis) {
        case Axis::kRelease:
            if (auto text = TakeText(r, size, "hello: release")) {
                hello.release = *text;
            }
            break;
        case Axis::kBuild:
            if (auto text = TakeText(r, size, "hello: build")) {
                hello.build = *text;
            }
            break;
        case Axis::kRegion:
            hello.region = static_cast<Region>(r.within(r.take<std::uint8_t>("hello: region"), 0, static_cast<int>(Region::kCount) - 1, "hello: region"));
            break;
        case Axis::kLanguage: hello.language = r.take<std::uint8_t>("hello: language"); break;
        case Axis::kData: hello.data = TakeDigest(r, "hello: data"); break;
        case Axis::kMods:
            hello.packs = r.take<std::uint16_t>("hello: packs");
            hello.mods = TakeDigest(r, "hello: mods");
            break;
        case Axis::kMath:
            hello.math = static_cast<MathMode>(r.within(r.take<std::uint8_t>("hello: math"), 0, static_cast<int>(MathMode::kCount) - 1, "hello: math"));
            break;
        case Axis::kSettings: {
            const auto count = r.take<std::uint8_t>("hello: settings");
            std::uint32_t seen = 0;
            for (int i = 0; i < count && r.ok(); ++i) {
                const auto id = r.take<std::uint8_t>("hello: setting");
                const auto value = r.take<std::int32_t>("hello: setting's value");
                if (id >= kStepSettings) {
                    hello.foreign_setting = true; // (a later release's: said as a difference, never read as one of ours)
                    continue;
                }
                r.fits((seen & (1u << id)) == 0, "hello: a setting twice", id);
                seen |= 1u << id;
                hello.settings[id] = static_cast<std::int32_t>(r.within(value, 0, SessionSettingHigh(static_cast<SessionSetting>(id)), "hello: setting's value"));
            }
            r.fits(seen == (1u << kStepSettings) - 1u, "hello: settings missing", static_cast<long long>(seen));
            break;
        }
        case Axis::kScripts: hello.scripts = TakeDigest(r, "hello: scripts"); break;
        case Axis::kGameMods:
            hello.game_mods.count = r.take<std::uint8_t>("hello: mods run");
            hello.game_mods.mods.resize(r.within(r.take<std::uint8_t>("hello: mods named"), 0,
                                                 std::min<std::int64_t>(hello.game_mods.count, static_cast<std::int64_t>(kMaxHelloMods)), "hello: mods named"));
            hello.game_mods.digest = TakeDigest(r, "hello: mods' digest");
            break;
        case Axis::kCount: break;
    }
    return r.done("hello: a field's end");
}
#pragma GCC diagnostic pop

} // namespace

const char *AxisName(Axis axis) {
    switch (axis) {
        case Axis::kRelease: return "release";
        case Axis::kBuild: return "build";
        case Axis::kRegion: return "region";
        case Axis::kLanguage: return "language";
        case Axis::kData: return "data";
        case Axis::kMods: return "mods";
        case Axis::kMath: return "math";
        case Axis::kSettings: return "settings";
        case Axis::kScripts: return "scripts";
        case Axis::kGameMods: return "game-mods";
        case Axis::kCount: break;
    }
    return "?";
}

const char *RegionName(Region region) {
    switch (region) {
        case Region::kPal: return "PAL";
        case Region::kUsa: return "USA";
        case Region::kUnknown:
        case Region::kCount: break;
    }
    return "another";
}

const char *MathModeName(MathMode mode) {
    switch (mode) {
        case MathMode::kRuntimeFma3: return "the system's math with FMA3";
        case MathMode::kRuntimePlain: return "the system's math without FMA3";
        case MathMode::kFixed1: return "the game's own math (version 1)";
        case MathMode::kUnknown:
        case MathMode::kCount: break;
    }
    return "math of an unknown kind";
}

const char *StepSettingKey(StepSetting setting) {
    return setting < StepSetting::kCount ? SessionSettingName(static_cast<SessionSetting>(setting)) : "?";
}
const char *StepSettingLabel(StepSetting setting) {
    return setting < StepSetting::kCount ? LineOf(setting).label : "a setting this game does not have";
}
std::string StepSettingValue(StepSetting setting, int value) {
    if (setting == StepSetting::kSphedaHandicap) {
        return value == 0 ? "Off" : "+" + std::to_string(value);
    }
    return value != 0 ? "On" : "Off";
}

bool WriteHello(wire::Writer &w, const Hello &hello) {
    w.put(kHelloFormat);
    const auto put = [](auto value) {
        return [value](wire::Writer &f) {
            f.put(value);
            return true;
        };
    };
    return Field(w, Axis::kRelease, [&](wire::Writer &f) { return PutText(f, hello.release); }) &&
           Field(w, Axis::kBuild, [&](wire::Writer &f) { return PutText(f, hello.build); }) &&
           Field(w, Axis::kRegion, put(static_cast<std::uint8_t>(hello.region))) && Field(w, Axis::kLanguage, put(hello.language)) &&
           Field(w, Axis::kData, [&](wire::Writer &f) {
               PutDigest(f, hello.data);
               return true;
           }) &&
           Field(w, Axis::kMods, [&](wire::Writer &f) {
               f.put(hello.packs);
               PutDigest(f, hello.mods);
               return true;
           }) &&
           Field(w, Axis::kMath, put(static_cast<std::uint8_t>(hello.math))) && Field(w, Axis::kSettings, [&](wire::Writer &f) {
               f.put(static_cast<std::uint8_t>(kStepSettings));
               for (int id = 0; id < kStepSettings; ++id) {
                   f.put(static_cast<std::uint8_t>(id));
                   f.put(hello.settings[id]);
               }
               return true;
           }) &&
           Field(w, Axis::kScripts, [&](wire::Writer &f) {
               PutDigest(f, hello.scripts);
               return true;
           }) &&
           PutGameMods(w, hello.game_mods, hello.pack_list);
}

std::vector<unsigned char> HelloBytes(const Hello &hello) {
    unsigned char buffer[kMaxHello];
    wire::Writer  w(buffer);
    if (!WriteHello(w, hello)) {
        return {};
    }
    return std::vector<unsigned char>(w.data(), w.data() + w.size());
}

std::uint64_t HelloFit(const Hello &hello) {
    const std::vector<HelloMod> &mods = hello.game_mods.mods;
    if (std::any_of(mods.begin(), mods.end(), [](const HelloMod &mod) { return mod.role == ModRole::kHostOnly; })) {
        return 0;
    }
    Hello refuses = hello;
    refuses.language = 0;
    std::fill(std::begin(refuses.settings), std::end(refuses.settings), 0);
    refuses.game_mods.mods.clear(); // (their digest and count stay: every mod is in it)
    const std::vector<unsigned char> bytes = HelloBytes(refuses);
    if (bytes.empty()) {
        return 0;
    }
    const Sha256Digest digest = Sha256Of(bytes.data(), bytes.size());
    std::uint64_t      fit = 0;
    for (std::size_t i = 0; i < sizeof fit; ++i) {
        fit = fit << 8 | digest[i];
    }
    return fit != 0 ? fit : 1;
}

std::optional<Hello> ReadHello(wire::Reader &r) {
    Hello hello;
    hello.said = 0;
    const auto format = r.take<std::uint8_t>("hello: format");
    r.fits(format == kHelloFormat, "hello: format", format);
    int         last = 0;
    std::size_t mods = 0; // the mods' fields read
    while (r.ok() && r.left() != 0) {
        const auto tag = r.take<std::uint8_t>("hello: tag");
        const auto size = r.take<std::uint8_t>("hello: length");
        r.fits(tag > last, "hello: tag", tag); // (rising: each axis once, in one order)
        last = tag;
        const unsigned char *bytes = r.bytes(size, "hello: field");
        if (bytes != nullptr && tag >= kPackTag && tag < kPackTag + kMaxHelloPacks) {
            wire::Reader    field("a hello pack", bytes, size);
            const HelloPack pack = TakePack(field);
            if (!r.fits(field.done("hello: a pack's end") && tag == kPackTag + hello.pack_list.size(), "hello: a pack", tag)) {
                break;
            }
            hello.pack_list.push_back(pack);
            continue;
        }
        if (bytes != nullptr && tag >= kModTag && tag < kModTag + kMaxHelloMods) {
            wire::Reader field("a hello mod", bytes, size);
            const HelloMod mod = TakeMod(field);
            const bool     right = field.done("hello: a mod's end") && tag == kModTag + mods && mods < hello.game_mods.mods.size();
            if (!r.fits(right, "hello: a mod", tag) || mods >= hello.game_mods.mods.size()) { // (past the list: never written)
                break;
            }
            hello.game_mods.mods[mods++] = mod;
            continue;
        }
        if (bytes == nullptr || tag > static_cast<int>(Axis::kCount)) {
            continue; // (a tag of a later release: stepped over by its length)
        }
        const auto   axis = static_cast<Axis>(tag - 1);
        wire::Reader field("a hello field", bytes, size);
        if (!r.fits(ReadField(axis, field, size, hello), "hello: field", tag)) {
            break;
        }
        hello.said = static_cast<std::uint16_t>(hello.said | Bit(axis));
    }
    r.fits(mods == hello.game_mods.mods.size(), "hello: mods missing", static_cast<long long>(mods));
    if (!r.done("hello: its end")) {
        return std::nullopt;
    }
    return hello;
}

// Two discs that differ, one of them perhaps none the game knows (another dump: DC1 names the discs that can play, netplay_hello.cpp:596).
static std::string DiscWords(Region mine, Region host) {
    const std::string known = RegionName(mine == Region::kUnknown ? host : mine);
    if (mine == Region::kUnknown) {
        return "Your disc is not one this game knows. The host plays the " + known + " disc; you need that one too.";
    }
    if (host == Region::kUnknown) {
        return "The host's disc is not one this game knows. You play the " + known + " disc; the host needs that one too.";
    }
    return std::string("The host plays the ") + RegionName(host) + " disc; you play " + known + ".";
}

// The game data differs and the disc does not, as far as this game knows it: one it knows is the very same image, so one of the two was
// extracted by an older release, or is damaged. Of two it does not know the discs themselves differ, and extracting again mends nothing.
static std::string DataWords(Region region) {
    return region == Region::kUnknown ? "Your disc and the host's differ, and this game knows neither. Both players need the PAL disc, or both the USA disc."
                                      : "Your game data differs from the host's, from the same disc: extract it again on both PCs.";
}

std::vector<Difference> Compare(const Hello &mine, const Hello &host) {
    std::vector<Difference> out;
    const auto differs = [&](Axis axis, bool same) { return (host.said & Bit(axis)) == 0 || (mine.said & Bit(axis)) == 0 || !same; };
    const auto add = [&](Axis axis, std::string reason) { out.push_back(Difference{axis, StepSetting::kCount, std::move(reason)}); };
    const auto unsaid = [&](Axis axis) { return (host.said & Bit(axis)) == 0; };
    const std::string not_said = "The host's game does not say its ";
    const bool        release = differs(Axis::kRelease, host.release == mine.release);
    if (release) {
        add(Axis::kRelease, unsaid(Axis::kRelease) ? not_said + "release."
                                                   : "The host plays Dark Cloud 2 Co-op " + host.release + "; you play " + mine.release + ".");
    }
    const bool build = differs(Axis::kBuild, host.build == mine.build);
    if (!release && build) {
        const std::string flipped = SwitchWords(mine.build, host.build);
        add(Axis::kBuild, unsaid(Axis::kBuild) ? not_said + "build."
                          : !flipped.empty()   ? flipped
                                               : "The host's build of Dark Cloud 2 Co-op is " + Short(host.build) + "; yours is " +
                                                     Short(mine.build) + ". Both players need the same build.");
    }
    const bool region = differs(Axis::kRegion, host.region == mine.region);
    if (region) {
        add(Axis::kRegion, unsaid(Axis::kRegion) ? not_said + "disc." : DiscWords(mine.region, host.region));
    }
    if (!region && differs(Axis::kData, host.data == mine.data)) {
        add(Axis::kData, unsaid(Axis::kData) ? not_said + "game data." : DataWords(mine.region));
    }
    if (differs(Axis::kMods, host.mods == mine.mods)) {
        add(Axis::kMods, unsaid(Axis::kMods) ? not_said + "datapacks." : PacksWords(mine, host));
    }
    if (differs(Axis::kMath, host.math == mine.math)) {
        add(Axis::kMath, unsaid(Axis::kMath) ? not_said + "math."
                                             : std::string("Your PC does the game's math another way than the host's: the host's uses ") +
                                                   MathModeName(host.math) + ", yours " + MathModeName(mine.math) + ".");
    }
    if (unsaid(Axis::kSettings) || (mine.said & Bit(Axis::kSettings)) == 0) {
        add(Axis::kSettings, not_said + "settings.");
    } else {
        // A setting's value differs: the joiner plays on the host's for the session (Named; DC1 DCO-26, NetplayHelloAdopt).
        if (host.foreign_setting) {
            out.push_back(Difference{Axis::kSettings, StepSetting::kCount, "The host plays with a setting this game does not have."});
        }
    }
    if (!release && !build && differs(Axis::kScripts, host.scripts == mine.scripts)) {
        add(Axis::kScripts, unsaid(Axis::kScripts) ? not_said + "scripts."
                                                   : "Your game scripts differ from the host's. Use the same scripts folder, or none of "
                                                     "your own, then start the game again.");
    }
    if (unsaid(Axis::kGameMods) || (mine.said & Bit(Axis::kGameMods)) == 0) {
        if (!release && !build) {
            add(Axis::kGameMods, not_said + "mods.");
        }
    } else if (std::string words = GameModsWords(mine.game_mods, host.game_mods); !words.empty()) {
        add(Axis::kGameMods, std::move(words));
    }
    return out;
}

std::vector<Difference> Named(const Hello &mine, const Hello &host) {
    std::vector<Difference> out;
    const std::uint16_t said = Bit(Axis::kLanguage);
    if ((host.said & said) != 0 && (mine.said & said) != 0 && host.language != mine.language) {
        out.push_back(Difference{Axis::kLanguage, StepSetting::kCount, LanguageWords(mine, host)});
    }
    const std::uint16_t set = Bit(Axis::kSettings);
    for (int id = 0; (host.said & set) != 0 && (mine.said & set) != 0 && id < kStepSettings; ++id) {
        if (host.settings[id] != mine.settings[id]) {
            const auto setting = static_cast<StepSetting>(id);
            out.push_back(Difference{Axis::kSettings, setting,
                                     std::string("You play with the host's ") + StepSettingLabel(setting) + ": " +
                                         StepSettingValue(setting, host.settings[id]) + " (yours: " + StepSettingValue(setting, mine.settings[id]) + ").",
                                     std::string(StepSettingLabel(setting)) + " " + StepSettingValue(setting, host.settings[id])});
        }
    }
    return out;
}

std::string SettingsWords(const std::vector<Difference> &named) {
    const Difference *first = nullptr, *second = nullptr;
    int               count = 0;
    for (const Difference &d : named) {
        if (d.axis != Axis::kSettings) {
            continue; // (the language: each copy shows its own, never told here)
        }
        if (count == 0) {
            first = &d;
        } else if (count == 1) {
            second = &d;
        }
        ++count;
    }
    if (count < 2) {
        return first != nullptr ? first->reason : "";
    }
    return "You play with the host's settings: " + first->value + (count == 2 ? " and " : ", ") + second->value +
           (count > 2 ? " and " + std::to_string(count - 2) + " more." : ".");
}

std::string VerdictText(const Verdict &verdict) {
    if (!verdict.readable) {
        return "release: The host's game is another release: its Hello cannot be read.";
    }
    std::string text;
    for (const Difference &d : verdict.differences) {
        text += (text.empty() ? "" : " | ") + std::string(AxisName(d.axis)) + ": " + d.reason;
    }
    if (text.empty()) {
        text = "the same as the host's";
    }
    for (const Difference &d : verdict.named) {
        text += " (" + std::string(AxisName(d.axis)) + ": " + d.reason + ")";
    }
    return text;
}

void Greeting::Ask(transport::Endpoint &endpoint) const {
    if (const std::optional<wire::Datagram> ask = wire::BuildHelloAsk(nonce_)) {
        endpoint.SendToAddress(host_, *ask);
        if (lan_) {
            endpoint.LanBroadcast(*ask);
        }
    }
}

void Greeting::SearchLan(transport::Endpoint &endpoint) {
    endpoint.LanSearch();
    lan_ = true;
}

std::optional<wire::Reader> Greeting::AnswerTo(const transport::Received &received) const {
    const wire::Datagram &d = received.datagram;
    if (d.header().kind != wire::Kind::kHelloAnswer || (!(received.from == host_) && !lan_)) {
        return std::nullopt;
    }
    wire::Reader r = d.payload("a hello answer");
    if (r.take<std::uint32_t>("nonce") != nonce_ || !r.ok()) {
        return std::nullopt; // (another ask's answer, or one too short to say: not this ask's)
    }
    return r;
}

bool Greeting::NotYet(const transport::Received &received) const {
    const std::optional<wire::Reader> r = AnswerTo(received);
    return r && r->left() == 0;
}

std::optional<Verdict> Greeting::Judge(const transport::Received &received, const Hello &mine) const {
    std::optional<wire::Reader> r = AnswerTo(received);
    if (!r || r->left() == 0) {
        return std::nullopt;
    }
    Verdict                    verdict;
    const std::optional<Hello> host = ReadHello(*r);
    verdict.readable = host.has_value();
    verdict.host = host;
    if (host) {
        verdict.differences = Compare(mine, *host);
        verdict.named = Named(mine, *host);
        verdict.settings = SettingsWords(verdict.named);
    }
    return verdict;
}

} // namespace coop::session
