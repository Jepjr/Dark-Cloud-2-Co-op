// command.cpp: commands made, written and read (command.hpp). Jep, 2026-12-09.
#include "coop/session/command.hpp"

#include <algorithm>
#include <limits>
#include <utility>

#include "coop/session/hello.hpp" // (the step settings: SessionSetting's first six)
#include "coop/session/lobby_wire.hpp" // (a profile's name)
#include "coop/session/who_serves.hpp" // (PutStood)

namespace coop::session {
namespace {

// Each kind's fields from a reader over exactly its bytes: every value in its range and nothing left over, or nothing.
std::optional<PlayerNo> TakePlayer(wire::Reader &r, const char *name) {
    const auto number = r.take<std::uint8_t>(name);
    const std::optional<PlayerNo> player = PlayerNo::FromNumber(number);
    r.fits(player.has_value(), name, number);
    return player;
}

// Who a player plays, a command's one byte: its number, or -1 for none. Made and checked here alone; may: whether one may be named at all.
void PutCharacter(wire::Writer &w, const std::optional<Character> &character) {
    w.put(static_cast<std::int8_t>(character ? character->number() : -1));
}
std::optional<Character> TakeCharacter(wire::Reader &r, const char *name, bool may = true) {
    return Character::FromNumber(r.within(r.take<std::int8_t>(name), -1, may ? Character::kCount - 1 : -1, name));
}

static_assert(1 + 1 + sizeof(Tick) + 1 + 1 + 1 + kLobbyNameBytes <= kMaxCommandBytes, "who comes in, with their profile's name, is one command");
constexpr std::uint8_t kInStood = 2; // (in the newcomer's byte: where it stands comes after it, and no name does)
std::optional<InCommand> ReadIn(wire::Reader &r) {
    const std::optional<PlayerNo> player = TakePlayer(r, "in: player");
    const Tick pads_from = r.within(r.take<Tick>("in: pads from"), 0, std::numeric_limits<Tick>::max(), "in: pads from");
    const std::optional<Character> hero = TakeCharacter(r, "in: hero");
    const auto how = r.within(r.take<std::uint8_t>("in: newcomer"), 0, kInStood, "in: newcomer");
    const std::optional<StoodAt> stood = how == kInStood ? std::optional(TakeStood(r)) : std::nullopt;
    std::string name = stood ? std::string() : TakeName(r, true, "in: name");
    if (!r.done("in: its end") || !player) {
        return std::nullopt;
    }
    return InCommand{*player, pads_from, hero, std::move(name), how == 1, stood};
}

std::optional<OutCommand> ReadOut(wire::Reader &r) {
    const std::optional<PlayerNo> player = TakePlayer(r, "out: player");
    const auto why = r.within(r.take<std::uint8_t>("out: why"), 0, static_cast<int>(OutWhy::kCount) - 1, "out: why");
    const Tick lacks = r.within(r.take<Tick>("out: lacks"), -1, std::numeric_limits<Tick>::max(), "out: lacks");
    const std::optional<Character> hero = TakeCharacter(r, "out: hero", why == static_cast<int>(OutWhy::kParted));
    std::string name = hero ? TakeName(r, true, "out: name") : std::string(); // (one that names nobody has no name after it)
    if (!r.done("out: its end") || !player) {
        return std::nullopt;
    }
    return OutCommand{*player, static_cast<OutWhy>(why), lacks, hero, std::move(name)};
}

static_assert(1 + 4 + 1 + 2 + 1 + 1 + kLobbyNameBytes <= kMaxCommandBytes, "a seated friend, with its profile's name, is one command");
std::optional<SeatedCommand> ReadSeated(wire::Reader &r) {
    const std::optional<PlayerNo> player = TakePlayer(r, "seated: player");
    const auto number = r.take<std::uint32_t>("seated: number");
    r.fits(number != 0, "seated: number", number);
    const std::optional<Character> hero = TakeCharacter(r, "seated: hero");
    const int town = r.within(r.take<std::int16_t>("seated: town"), -1, std::numeric_limits<std::int16_t>::max(), "seated: town");
    const bool back = r.within(r.take<std::uint8_t>("seated: back"), 0, 1, "seated: back") != 0;
    std::string name = TakeName(r, true, "seated: name");
    if (!r.done("seated: its end") || !player) {
        return std::nullopt;
    }
    return SeatedCommand{*player, number, hero, std::move(name), town, back};
}

std::optional<OverCommand> ReadOver(wire::Reader &r) {
    const std::optional<PlayerNo> player = TakePlayer(r, "over: player");
    if (!r.done("over: its end") || !player) {
        return std::nullopt;
    }
    return OverCommand{*player};
}

std::optional<LeadCommand> ReadLead(wire::Reader &r) {
    const std::optional<PlayerNo> to = TakePlayer(r, "lead: to");
    if (!r.done("lead: its end") || !to) {
        return std::nullopt;
    }
    return LeadCommand{*to};
}

std::optional<RefreshCommand> ReadRefresh(wire::Reader &r) {
    const auto times = r.within(r.take<std::uint8_t>("refresh: times"), 1, kMaxRefreshes, "refresh: times");
    if (!r.done("refresh: its end")) {
        return std::nullopt;
    }
    return RefreshCommand{times};
}

std::optional<LoadoutCommand> ReadLoadout(wire::Reader &r) {
    LoadoutCommand loadout;
    loadout.slot = r.within(r.take<std::uint8_t>("loadout: slot"), 0, kLoadoutSlots - 1, "loadout: slot");
    for (unsigned char &byte : loadout.entry) { // (the asker's panel's bytes: any value)
        byte = r.take<std::uint8_t>("loadout: entry");
    }
    if (!r.done("loadout: its end")) {
        return std::nullopt;
    }
    return loadout;
}

std::optional<ActiveCommand> ReadActive(wire::Reader &r) {
    const auto hero = r.within(r.take<std::uint8_t>("active: hero"), 0, kActiveHeroes - 1, "active: hero");
    if (!r.done("active: its end")) {
        return std::nullopt;
    }
    return ActiveCommand{hero};
}

std::optional<SkipCommand> ReadSkip(wire::Reader &r) {
    if (!r.done("skip: its end")) {
        return std::nullopt;
    }
    return SkipCommand{};
}

std::optional<EyeEndCommand> ReadEyeEnd(wire::Reader &r) {
    if (!r.done("eye end: its end")) {
        return std::nullopt;
    }
    return EyeEndCommand{};
}

ActPlace TakePlace(wire::Reader &r, const char *kind, const char *no, const char *hero) {
    ActPlace place;
    place.kind = r.within(r.take<std::uint8_t>(kind), 0, kActPlaceKinds - 1, kind);
    place.no = r.within(r.take<std::uint8_t>(no), 0, kActSlots - 1, no);
    place.hero = r.within(r.take<std::uint8_t>(hero), 0, kActiveHeroes - 1, hero);
    return place;
}

// The inventions page's notes: numbers in their ranges, or the message is refused; whether the game has such an item is the step's to see.
void TakeInventNote(wire::Reader &r, ActCommand &act) {
    int        at = 0;
    const auto number = [&](int low, int high, const char *name) {
        const int value = r.within(r.take<std::int16_t>(name), low, high, name);
        act.note[static_cast<std::size_t>(at++)] = static_cast<unsigned char>(value & 0xFF); // (as it came: the least byte first)
        act.note[static_cast<std::size_t>(at++)] = static_cast<unsigned char>(value >> 8);
        return value;
    };
    if (act.kind == kActInvent) {
        number(1, 0x7FFF, "act: the invention's item");
    } else if (act.kind == kActMake) {
        number(1, 0x7FFF, "act: the item made");
        number(1, kActMakeMost, "act: how many are made");
        for (int i = 0; i < kActMaterials; ++i) {
            const bool some = number(0, 0x7FFF, "act: a material's item") != 0;
            number(some ? 1 : 0, some ? 0x7FFF : 0, "act: a material's amount");
        }
    }
    while (at < kActNoteBytes) {
        number(0, act.kind == kActIdea ? kActIdeaNumbers - 1 : 0, act.kind == kActIdea ? "act: an idea's number" : "act: the note's rest");
    }
}

std::optional<ActCommand> ReadAct(wire::Reader &r) {
    ActCommand act;
    act.kind = r.within(r.take<std::uint8_t>("act: kind"), 0, kActKinds - 1, "act: kind");
    act.a = TakePlace(r, "act: a kind", "act: a slot", "act: a hero");
    act.b = TakePlace(r, "act: b kind", "act: b slot", "act: b hero");
    act.c = TakePlace(r, "act: c kind", "act: c slot", "act: c hero");
    act.quantity = r.take<std::uint8_t>("act: quantity"); // (any value)
    const bool numbers = act.kind == kActIdea || act.kind == kActInvent || act.kind == kActMake;
    if (numbers) {
        TakeInventNote(r, act);
    }
    for (int i = 0; act.kind >= kActNoteFrom && !numbers && i < kActNoteBytes; ++i) {
        act.note[static_cast<std::size_t>(i)] = r.take<std::uint8_t>("act: its note");
    }
    if (act.kind < kActNoteFrom) {
        const auto seen = r.take<std::uint16_t>("act: seen"); // (any value: the item, and in its top bit whether it begins a press)
        act.first = (seen & kActItems) != 0;
        act.seen_item = seen & (kActItems - 1);
        act.seen_count = r.take<std::uint8_t>("act: seen count"); // (any value)
    }
    if (!r.done("act: its end")) {
        return std::nullopt;
    }
    return act;
}

std::optional<FishingCommand> ReadFishing(wire::Reader &r) {
    FishingCommand fishing;
    fishing.pieces = r.within(r.take<std::uint8_t>("fishing: pieces"), 1, kFishingPieces, "fishing: pieces");
    const auto flags = r.within(r.take<std::uint8_t>("fishing: flags"), 0, 3, "fishing: flags");
    fishing.rod = r.take<std::int16_t>("fishing: rod");   // (any value: the menu's result as it held it)
    fishing.bait = r.take<std::int16_t>("fishing: bait"); // (any value)
    if (!r.done("fishing: its end")) {
        return std::nullopt;
    }
    fishing.fishing = (flags & 1) != 0;
    fishing.reload = (flags & 2) != 0;
    return fishing;
}

std::optional<ShownCommand> ReadShown(wire::Reader &r) {
    ShownCommand shown;
    const auto   low = r.take<std::uint16_t>("shown: serial low");
    const auto   high = r.take<std::uint8_t>("shown: serial high");
    shown.serial = r.within(static_cast<std::uint32_t>(low) | static_cast<std::uint32_t>(high) << 16, 1u, kShownSerials - 1, "shown: serial");
    shown.state = r.within(r.take<std::uint8_t>("shown: state"), 0, kShownStates - 1, "shown: state");
    shown.page = r.take<std::uint8_t>("shown: page"); // (any value: 0 to kShownPages - 1)
    if (!r.done("shown: its end")) {
        return std::nullopt;
    }
    return shown;
}

std::optional<SettingCommand> ReadSetting(wire::Reader &r) {
    SettingCommand setting;
    setting.setting = static_cast<SessionSetting>(r.within(r.take<std::uint8_t>("setting: which"), 0, kSessionSettings - 1, "setting: which"));
    const auto value = r.take<std::uint8_t>("setting: value");
    setting.value = r.within(static_cast<int>(value), 0, SessionSettingHigh(setting.setting), "setting: value");
    if (!r.done("setting: its end")) {
        return std::nullopt;
    }
    return setting;
}

std::optional<WorldCommand> ReadWorld(wire::Reader &r) {
    const std::optional<PlayerNo> player = TakePlayer(r, "world: player");
    const auto epoch = r.within(r.take<std::uint32_t>("world: epoch"), 1, std::numeric_limits<std::uint32_t>::max(), "world: epoch");
    const auto number = r.within(r.take<std::uint32_t>("world: number"), 1, std::numeric_limits<std::uint32_t>::max(), "world: number");
    if (!player || !r.fits(r.left() > 0, "world: no word", 0)) {
        return std::nullopt;
    }
    WorldCommand world{*player, epoch, number, 0, {}, {}};
    if (r.next_is(kMoreMark)) {
        r.take<std::uint8_t>("world: more follow");
        world.more = r.fits(r.left() > 0 && !r.next_is(kThingMark), "world: more of no word", 0);
    }
    if (r.next_is(kThingMark)) {
        r.take<std::uint8_t>("world: the thing's mark");
        WorldThing &thing = world.thing.emplace();
        thing.say = static_cast<ThingSay>(r.within(r.take<std::uint8_t>("world: thing"), 0, static_cast<int>(ThingSay::kCount) - 1, "world: thing"));
        thing.town = r.within(r.take<std::uint8_t>("world: town"), 0, kTownsKept - 1, "world: town");
        thing.rev = r.take<std::uint16_t>("world: thing's turn");
        thing.id = r.take<std::uint64_t>("world: thing's id");
        for (unsigned char &byte : thing.bytes) { // (any: sync-items judges them by the game's record)
            byte = r.take<std::uint8_t>("world: thing's bytes");
        }
    }
    while (!world.thing && r.left() > 0 && world.count < kWorldWordsMost) {
        WorldWord &word = world.words[static_cast<std::size_t>(world.count++)];
        word.what = static_cast<WorldWhat>(r.within(r.take<std::uint8_t>("world: what"), 0, kWorldWhats - 1, "world: what"));
        word.index = r.within(r.take<std::uint16_t>("world: index"), 0, std::max(WorldWhatPlaces(word.what), 1) - 1, "world: index");
        word.value = r.take<std::uint32_t>("world: value"); // (any: sync-world judges it by the game's record)
    }
    if (!r.done("world: its end")) {
        return std::nullopt;
    }
    return world;
}

std::optional<ReadyCommand> ReadReady(wire::Reader &r) {
    ReadyCommand ready;
    ready.number = r.within(r.take<std::uint32_t>("ready: number"), 1, std::numeric_limits<std::uint32_t>::max(), "ready: number");
    ready.say = static_cast<ReadySay>(r.within(r.take<std::uint8_t>("ready: say"), 0, static_cast<int>(ReadySay::kCount) - 1, "ready: say"));
    if (!r.done("ready: its end")) {
        return std::nullopt;
    }
    return ready;
}

std::optional<ModCommand> ReadMod(wire::Reader &r) {
    ModCommand mod;
    mod.id = r.within(r.take<std::uint32_t>("mod: act"), 1, std::numeric_limits<std::uint32_t>::max(), "mod: act");
    mod.size = static_cast<int>(r.within(static_cast<std::int64_t>(r.left()), 1, static_cast<std::int64_t>(kModActBytes), "mod: bytes"));
    if (const unsigned char *bytes = r.bytes(static_cast<std::size_t>(mod.size), "mod: bytes"); r.ok() && bytes != nullptr) {
        std::copy(bytes, bytes + mod.size, mod.bytes.begin());
    }
    if (!r.done("mod: its end")) {
        return std::nullopt;
    }
    return mod;
}

// Whether the bytes read as their kind's fields (the one check ReadCommand makes past kind and length).
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wswitch" // (no default: a kind added without its reader does not build)
bool FieldsFit(CommandKind kind, wire::Reader &r) {
    switch (kind) {
        case CommandKind::kIn: return ReadIn(r).has_value();
        case CommandKind::kOut: return ReadOut(r).has_value();
        case CommandKind::kLead: return ReadLead(r).has_value();
        case CommandKind::kRefresh: return ReadRefresh(r).has_value();
        case CommandKind::kLoadout: return ReadLoadout(r).has_value();
        case CommandKind::kActive: return ReadActive(r).has_value();
        case CommandKind::kSkip: return ReadSkip(r).has_value();
        case CommandKind::kAct: return ReadAct(r).has_value();
        case CommandKind::kFishing: return ReadFishing(r).has_value();
        case CommandKind::kEyeEnd: return ReadEyeEnd(r).has_value();
        case CommandKind::kShown: return ReadShown(r).has_value();
        case CommandKind::kSetting: return ReadSetting(r).has_value();
        case CommandKind::kWorld: return ReadWorld(r).has_value();
        case CommandKind::kReady: return ReadReady(r).has_value();
        case CommandKind::kSeated: return ReadSeated(r).has_value();
        case CommandKind::kOver: return ReadOver(r).has_value();
        case CommandKind::kMod: return ReadMod(r).has_value();
        case CommandKind::kCount: break;
    }
    return false; // (a kind past the list: the reader refuses it before)
}
#pragma GCC diagnostic pop

template <typename T> std::optional<T> As(const Command &command, CommandKind kind, std::optional<T> (*read)(wire::Reader &)) {
    if (command.kind() != kind) {
        return std::nullopt;
    }
    wire::Reader r = command.fields(CommandKindName(kind));
    return read(r);
}

} // namespace

const char *CommandKindName(CommandKind kind) {
    switch (kind) {
        case CommandKind::kIn: return "in";
        case CommandKind::kOut: return "out";
        case CommandKind::kLead: return "lead";
        case CommandKind::kRefresh: return "refresh";
        case CommandKind::kLoadout: return "loadout";
        case CommandKind::kActive: return "active";
        case CommandKind::kSkip: return "skip";
        case CommandKind::kAct: return "act";
        case CommandKind::kFishing: return "fishing";
        case CommandKind::kEyeEnd: return "eye end";
        case CommandKind::kShown: return "shown";
        case CommandKind::kSetting: return "setting";
        case CommandKind::kWorld: return "world";
        case CommandKind::kReady: return "ready";
        case CommandKind::kSeated: return "seated";
        case CommandKind::kOver: return "over";
        case CommandKind::kMod: return "mod act";
        case CommandKind::kCount: break;
    }
    return "?";
}

const char *OutWhyName(OutWhy why) {
    switch (why) {
        case OutWhy::kLeft: return "left";
        case OutWhy::kParted: return "parted";
        case OutWhy::kDropped: return "dropped";
        case OutWhy::kCatchUp: return "catching up";
        case OutWhy::kEnded: return "ended";
        case OutWhy::kGaveUp: return "gave up";
        case OutWhy::kCount: break;
    }
    return "?";
}

Command Make(const InCommand &in) {
    Command      c(CommandKind::kIn);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(in.player.number()));
    w.put(in.pads_from);
    PutCharacter(w, in.hero);
    w.put(in.stood ? kInStood : static_cast<std::uint8_t>(in.newcomer ? 1 : 0));
    if (in.stood) {
        PutStood(w, *in.stood);
    } else {
        PutName(w, in.name);
    }
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const OutCommand &out) {
    Command      c(CommandKind::kOut);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(out.player.number()));
    w.put(static_cast<std::uint8_t>(out.why));
    w.put(out.lacks);
    PutCharacter(w, out.hero);
    if (out.hero) {
        PutName(w, out.name);
    }
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const SeatedCommand &seated) {
    Command      c(CommandKind::kSeated);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(seated.player.number()));
    w.put(seated.number);
    PutCharacter(w, seated.hero);
    w.put(static_cast<std::int16_t>(seated.town));
    w.put(static_cast<std::uint8_t>(seated.back ? 1 : 0));
    PutName(w, seated.name);
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const OverCommand &over) {
    Command      c(CommandKind::kOver);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(over.player.number()));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const LeadCommand &lead) {
    Command      c(CommandKind::kLead);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(lead.to.number()));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const RefreshCommand &refresh) {
    Command      c(CommandKind::kRefresh);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(refresh.times));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const LoadoutCommand &loadout) {
    Command      c(CommandKind::kLoadout);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(loadout.slot));
    w.bytes(loadout.entry, kLoadoutEntryBytes);
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const ActiveCommand &active) {
    Command      c(CommandKind::kActive);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(active.hero));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const SkipCommand &) {
    return Command(CommandKind::kSkip); // (no fields)
}

Command Make(const EyeEndCommand &) {
    return Command(CommandKind::kEyeEnd); // (no fields)
}

Command Make(const FishingCommand &fishing) {
    Command      c(CommandKind::kFishing);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(fishing.pieces));
    w.put(static_cast<std::uint8_t>((fishing.fishing ? 1 : 0) | (fishing.reload ? 2 : 0)));
    w.put(static_cast<std::int16_t>(fishing.rod));
    w.put(static_cast<std::int16_t>(fishing.bait));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const ShownCommand &shown) {
    Command      c(CommandKind::kShown);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint16_t>(shown.serial & 0xFFFFu));
    w.put(static_cast<std::uint8_t>(shown.serial >> 16 & 0xFFu));
    w.put(static_cast<std::uint8_t>(shown.state));
    w.put(static_cast<std::uint8_t>(shown.page));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const ActCommand &act) {
    Command      c(CommandKind::kAct);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(act.kind));
    for (const ActPlace &place : {act.a, act.b, act.c}) {
        w.put(static_cast<std::uint8_t>(place.kind));
        w.put(static_cast<std::uint8_t>(place.no));
        w.put(static_cast<std::uint8_t>(place.hero));
    }
    w.put(static_cast<std::uint8_t>(act.quantity));
    for (int i = 0; act.kind >= kActNoteFrom && i < kActNoteBytes; ++i) {
        w.put(static_cast<std::uint8_t>(act.note[static_cast<std::size_t>(i)]));
    }
    if (act.kind < kActNoteFrom) {
        w.put(static_cast<std::uint16_t>((act.seen_item & (kActItems - 1)) | (act.first ? kActItems : 0)));
        w.put(static_cast<std::uint8_t>(act.seen_count));
    }
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const SettingCommand &setting) {
    Command      c(CommandKind::kSetting);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(setting.setting));
    w.put(static_cast<std::uint8_t>(setting.value));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const WorldCommand &world) {
    Command      c(CommandKind::kWorld);
    wire::Writer w(c.bytes_);
    w.put(static_cast<std::uint8_t>(world.player.number()));
    w.put(world.epoch);
    w.put(world.number);
    if (world.thing) {
        w.put(kThingMark);
        w.put(static_cast<std::uint8_t>(world.thing->say));
        w.put(world.thing->town);
        w.put(world.thing->rev);
        w.put(world.thing->id);
        for (const unsigned char byte : world.thing->bytes) {
            w.put(static_cast<std::uint8_t>(byte));
        }
    }
    if (world.more && !world.thing) {
        w.put(kMoreMark);
    }
    for (int i = 0; !world.thing && i < std::min(world.count, kWorldWordsMost); ++i) {
        const WorldWord &word = world.words[static_cast<std::size_t>(i)];
        w.put(static_cast<std::uint8_t>(word.what));
        w.put(word.index);
        w.put(word.value);
    }
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const ReadyCommand &ready) {
    Command      c(CommandKind::kReady);
    wire::Writer w(c.bytes_);
    w.put(ready.number);
    w.put(static_cast<std::uint8_t>(ready.say));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

Command Make(const ModCommand &mod) {
    Command      c(CommandKind::kMod);
    wire::Writer w(c.bytes_);
    w.put(mod.id);
    w.bytes(mod.bytes.data(), static_cast<std::size_t>(std::clamp(mod.size, 0, static_cast<int>(kModActBytes))));
    c.size_ = static_cast<std::uint8_t>(w.size());
    return c;
}

std::optional<InCommand> AsIn(const Command &command) {
    return As<InCommand>(command, CommandKind::kIn, ReadIn);
}
std::optional<SeatedCommand> AsSeated(const Command &command) {
    return As<SeatedCommand>(command, CommandKind::kSeated, ReadSeated);
}

std::optional<OutCommand> AsOut(const Command &command) {
    return As<OutCommand>(command, CommandKind::kOut, ReadOut);
}
std::optional<OverCommand> AsOver(const Command &command) {
    return As<OverCommand>(command, CommandKind::kOver, ReadOver);
}
std::optional<LeadCommand> AsLead(const Command &command) {
    return As<LeadCommand>(command, CommandKind::kLead, ReadLead);
}

std::optional<RefreshCommand> AsRefresh(const Command &command) {
    return As<RefreshCommand>(command, CommandKind::kRefresh, ReadRefresh);
}
std::optional<LoadoutCommand> AsLoadout(const Command &command) {
    return As<LoadoutCommand>(command, CommandKind::kLoadout, ReadLoadout);
}
std::optional<ActiveCommand> AsActive(const Command &command) {
    return As<ActiveCommand>(command, CommandKind::kActive, ReadActive);
}
std::optional<SkipCommand> AsSkip(const Command &command) {
    return As<SkipCommand>(command, CommandKind::kSkip, ReadSkip);
}
std::optional<ActCommand> AsAct(const Command &command) {
    return As<ActCommand>(command, CommandKind::kAct, ReadAct);
}
std::optional<FishingCommand> AsFishing(const Command &command) {
    return As<FishingCommand>(command, CommandKind::kFishing, ReadFishing);
}
std::optional<EyeEndCommand> AsEyeEnd(const Command &command) {
    return As<EyeEndCommand>(command, CommandKind::kEyeEnd, ReadEyeEnd);
}
std::optional<ShownCommand> AsShown(const Command &command) {
    return As<ShownCommand>(command, CommandKind::kShown, ReadShown);
}
std::optional<SettingCommand> AsSetting(const Command &command) {
    return As<SettingCommand>(command, CommandKind::kSetting, ReadSetting);
}
std::optional<WorldCommand> AsWorld(const Command &command) {
    return As<WorldCommand>(command, CommandKind::kWorld, ReadWorld);
}
std::optional<ReadyCommand> AsReady(const Command &command) {
    return As<ReadyCommand>(command, CommandKind::kReady, ReadReady);
}
std::optional<ModCommand> AsMod(const Command &command) {
    return As<ModCommand>(command, CommandKind::kMod, ReadMod);
}

static_assert(static_cast<int>(SessionSetting::kAutoUseEventItem) == static_cast<int>(StepSetting::kAutoUseEventItem) &&
                  static_cast<int>(SessionSetting::kTimeSpeed) == kStepSettings,
              "the session's first settings are the Hello's step settings, in their order");

bool IsOwnAsk(CommandKind kind) {
    return kind == CommandKind::kRefresh || kind == CommandKind::kLoadout || kind == CommandKind::kActive || kind == CommandKind::kSkip ||
           kind == CommandKind::kAct || kind == CommandKind::kFishing || kind == CommandKind::kEyeEnd ||
           kind == CommandKind::kShown || kind == CommandKind::kSetting || kind == CommandKind::kReady || kind == CommandKind::kMod;
}

void WriteCommand(wire::Writer &w, const Command &command) {
    w.put(static_cast<std::uint8_t>(command.kind()));
    w.put(static_cast<std::uint8_t>(command.size()));
    wire::Reader bytes = command.fields("a command to send"); // (its own bytes: they fit, so this reader refuses nothing)
    w.bytes(bytes.bytes(command.size(), "its bytes"), command.size());
}

std::optional<Command> ReadCommand(wire::Reader &r) {
    const auto kind = r.within(r.take<std::uint8_t>("command kind"), 1, static_cast<int>(CommandKind::kCount) - 1, "command kind");
    const auto size = r.within(r.take<std::uint8_t>("command length"), 0, static_cast<std::int64_t>(kMaxCommandBytes), "command length");
    const unsigned char *bytes = r.bytes(size, "command bytes");
    // (past kMaxCommandBytes is refused above)
    if (bytes == nullptr || size > kMaxCommandBytes) {
        return std::nullopt;
    }
    Command      c(static_cast<CommandKind>(kind));
    wire::Writer w(c.bytes_);
    w.bytes(bytes, size);
    c.size_ = size;
    wire::Reader fields("a command's fields", c.bytes_, c.size_);
    if (!FieldsFit(c.kind_, fields)) {
        return std::nullopt;
    }
    return c;
}

std::optional<std::vector<WorldCommand>> ReadWorldWords(wire::Reader &r) {
    std::vector<WorldCommand> words;
    do {
        const std::optional<Command>      command = ReadCommand(r);
        const std::optional<WorldCommand> world = command ? AsWorld(*command) : std::nullopt;
        if (!world) {
            r.fits(false, "world words: another command", command ? static_cast<int>(command->kind()) : 0);
            return std::nullopt;
        }
        words.push_back(*world);
    } while (r.left() > 0);
    return words;
}

} // namespace coop::session
