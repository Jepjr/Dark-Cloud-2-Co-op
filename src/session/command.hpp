// command.hpp: a command, a player's word that changes what every copy of its group steps, applied on one tick on every
// copy (design-principles B3, B4, C1, C3, C4). Jep, 2026-12-09.
// A command is its kind, its length and that many bytes: on the wire [kind][length][bytes], written by wire::Writer and read
// by wire::Reader alone. It is read whole or not at all: the kind's own fields must take exactly its length, each in its
// range, or the message is refused (one counted line, wire.Refused). A thing bigger than kMaxCommandBytes is no command: it
// goes as a blob with its version, tags and lengths (stage 8), never as a run of commands (DC1's R1 row 3, netplay_cmd.hpp:
// eight fixed bytes a command, bigger things in runs; its kCmdJoinBag sent a bag a word at a time).
// The kinds here are the member table's (members.hpp): the way in, the way out and the leader's hand-over, each one command
// for any player; and a player's own asks of the world (design-principles A3, B2; plan.md a11): what a player's own part on
// its copy (a menu, the quick-loadout panel) asks of the shared world, which every copy's step then runs in that player's
// pass at the same tick (the step's routine is the game's own; the table only judges the sender, as any command's). One way in (B3): kIn is join, rejoin, a catch-up's return and a merge alike; why a player came is not the
// table's to know. Commands are made only by Make (from typed fields) or ReadCommand (through the checked reader), so a
// Command's fields always read back (AsIn, AsOut, AsLead).
// Game-free (plan.md 8.1 R5): built alone by debug\build\selftest\session-selftest.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "coop/core/player_types.hpp"
#include "coop/core/session_setting.hpp"
#include "coop/core/stood_at.hpp"
#include "coop/core/world_word.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::session {

// A lockstep tick: the group's frame count, the same on every copy of the group (the lockstep's, a later spec).
using Tick = std::int64_t;

// Every kind of command, one list; a kind added here adds its fields' reader (command.cpp) and its fuzz case
// (session-selftest.cpp), each table checked against kCount.
enum class CommandKind : std::uint8_t {
    kIn = 1, // a player into the group's step from the next tick, its own input counting from pads_from (the leader's)
    kOut,    // a player out of it from the next tick (the leader's, or the player's own: left or parted)
    kLead,   // the leader role to another player of the group from the next tick (B4's Lead{to}; the leader's)
    kRefresh, // the player's own menu asks the world's refresh (the game's UserDataRefresh, at its open and every 25th menu
              // frame), run in its pass at the tick (the player's own)
    kLoadout, // the player's quick-loadout panel asks its slot equipped (the port's Equip), in its pass at the tick (the
              // player's own; plan.md a11)
    kActive,  // the player's own menu's close sets its active hero again (the game's SetActiveChrNo in MenuExitCore: its
              // battle status's hero, timers and stamp), in its pass at the tick (the player's own)
    kSkip,    // the player's own pause skips the event (the game's SkipEventStart in PauseKeys), in its pass at the tick (the
              // player's own; no fields)
    kAct,     // the player's own menu's act on its items (the game's MenuDataSwap between two places, or its item use on a
              // target), in its pass at the tick (the player's own; DCO2-NEW-coop-s7-own-menu-acts)
    kFishing, // the player's own menu's close starts, restarts or ends its fishing (the game's sub game: the dungeon's and the
              // town's close's fishing pieces), in its pass at the tick (the player's own; DCO2-NEW-coop-s7-own-menu-rest)
    kEyeEnd,  // the player's own menu's close ends its eye view and its camera item (the game's ResetEyeView in DngMenuClose),
              // in its key pass at the tick, its own camera in (the player's own; no fields; DCO2-NEW-coop-s7-own-close-writes)
    kShown,   // the player's copy says where its own message window said to the player stands (at a page's end, read to its end,
              // revealing again): what every copy's step reads of that window from the tick (the player's own; DC1's
              // kCmdMesShown, DCO2-NEW-coop-s7-pal-lang)
    kSetting, // the leader's change of one session setting (SessionSetting: a step setting, Time Speed, a Co-op row), on every copy
              // from the tick (the leader's alone; DC1 kCmdSetting, DCO-147, 194; DCO2-NEW-coop-s7-host-settings)
    kWorld,   // what changed in the shared record in a group apart (a chest opened, the finder's bag), put in by a member of the
              // hearing group that keeps it (kept_words.hpp), on every copy from the tick (DC1 kCmdProgress; DCO2-NEW-coop-s9-world-words)
    kReady,   // the player's word on the question a story scene asks everyone (ready.hpp): an asked player's yes or no, the
              // starter's start now or cancel, with the question's number (the player's own; DCO2-NEW-coop-s9-ready-box)
    kMod,     // a player's act of another mod's (state mod_door.hpp): the act's id and its bytes, run by the mod's own routine in the
              // player's pass at the tick (the player's own; DCO2-NEW-coop-s14-mod-state)
    kSeated,  // the word of the copy whose lobby seated a friend in the game under way (newcomers.hpp): who, as whom and where it starts; whoever
              // leads takes it in (any member's; the table stays)
    kOver,    // the same copy's word that a player's new copy asks its lobby for a seat: the one in the group is over, and whoever leads takes it out
              // (any member's; the table stays till that out)
    kCount
};
const char *CommandKindName(CommandKind kind);

// A command's bytes past its kind and length: at most this many (the wire's length is one byte).
inline constexpr std::size_t kMaxCommandBytes = 64;
// One sender's commands in one frame at most: the frame message's, the gone word's and the log's one bound. What a sender may say in a frame
// is held to it where it is said (link_tick.ipp AsksAsCommands): a frame over it is refused by every copy, again and again, until its sender is out.
// By the players there can be: a player's own share (its asks, lists, acts and the ready word: 39 at most) and an in and an out for each player a
// leader's frame may carry. A fixed 48 held 4 players' and not 8's (51).
inline constexpr int kOwnCommandsMost = 40;
inline constexpr int kFrameCommandsMost = kOwnCommandsMost + 2 * kMaxPlayers;
static_assert(kFrameCommandsMost <= 255, "a frame's count of commands is one byte on the wire");

// Why a player is out: handed down with the change (the Roster's leave: a quit frees its hero, a drop keeps it; the link's
// leave step, s7-leave-release). The table reads only whose out it may be (members.hpp). A copy's own outs carry its Leave's
// why (LeaveWhy, DC1's Leave words, netplay_internal.hpp:332-338).
enum class OutWhy : std::uint8_t {
    kLeft,    // the player said it leaves (its window closed, its run's end; later its Quit Game)
    kParted,  // the player went to another place: a group of its own from the next tick (G1; DC1's "went on")
    kDropped, // its copy stopped answering (C6: asked before decided; the leader's word)
    kCatchUp, // its sums differ: out, to arrive again by the one way in (B6; the leader's word); a return's out before its In
    kEnded,   // the session's first player quit the game: the session is over for every player (DC1 kLeaveEnded, DCO-142)
    kGaveUp,  // its copy gave the link up while it arrived: out, never named left (DC1 kLeaveGaveUp; DCO-961's class)
    kCount
};
// The player said it quits (its hero freed, named left): never a drop, a give-up, a parting or a catch-up (DCO-961).
inline bool SaidQuit(OutWhy why) {
    return why == OutWhy::kLeft || why == OutWhy::kEnded;
}
const char *OutWhyName(OutWhy why);

// Why a copy's players leave (DC1's Leave words, netplay_internal.hpp:332-338; s7-leave-release): said on its Leave word and
// carried by its own outs (OutOfLeave). Only the session's first player's ended ends the session (DC1 netplay_wire.cpp:2560:
// "only the host's ends it"); a give-up or a going on is never read as its players leaving the session (DCO-961).
enum class LeaveWhy : std::uint8_t {
    kLeft,   // it quits the game (its window closed, its run's end; a Quit Game of a player not the session's first)
    kEnded,  // the session's first player quit the game: the session is over for every player (DCO-142)
    kGaveUp, // it gave the link up while it arrived (DC1 kLeaveGaveUp; nothing says it yet: s7-join-edges)
    kFirstEnding, // its game came to the first ending (chapter 7's end): over for every player, wherever it stands (DC1 kLeaveEnding, DCO-320)
    kLastEnding,  // ... or to the last (the last boss)
    kWentOn, // its players went on to another place, a group of their own (DC1 kLeaveWentOn; nothing says it yet: stage 9)
    kCount
};
const char *LeaveWhyName(LeaveWhy why);
OutWhy      OutOfLeave(LeaveWhy why); // the why its own outs carry

struct InCommand {
    PlayerNo player;
    Tick     pads_from; // the first tick its own input counts (after the command's tick); before it, every copy steps it without
                        // its input, so no one waits for an arriver still replaying (B5)
    std::optional<Character> hero = std::nullopt; // who it plays, the leader's pick: every copy's Roster takes it in as that one (B4: one
                        // copy decides); none named: a copy's own table only, never the Roster's
    std::string name = {}; // the profile it plays, as the leader's room has it (empty: as every copy has it already): each copy names it on this frame
    bool newcomer = false; // a friend a lobby seated in the game under way, that comes into the scene that runs (link SceneTakes): its seating is done with
    std::optional<StoodAt> stood = std::nullopt; // where it stands already, as its ask said, and keeps standing (core stood_at.hpp); with it no name and no newcomer
    friend bool operator==(const InCommand &, const InCommand &) = default;
};
struct OutCommand {
    PlayerNo player;
    OutWhy   why;
    Tick     lacks = -1; // a cut's parting in place: the first of the group's frames that player's copy lacks, told it from there (-1: none)
    std::optional<Character> hero = std::nullopt; // kParted alone: a friend comes into the session under way as this one, in a place of its own (s8-drop-in; none: no newcomer)
    std::string name = {}; // ... and the profile it plays, as InCommand's
    friend bool operator==(const OutCommand &, const OutCommand &) = default;
};
// A friend its sender's lobby seated, ready to come in: whoever leads says its coming (OutCommand::hero) and offers.
struct SeatedCommand {
    PlayerNo                 player;
    std::uint32_t            number = 1; // the times that lobby gave this seat, from 1: a word said again is no other friend
    std::optional<Character> hero = std::nullopt; // its pick
    std::string              name = {};           // the profile it plays
    int                      town = 0;            // the town it starts in, should the leader's game name none by then (-1: none yet, a scene runs)
    bool                     back = false;        // the player this seat had before, whose copy was gone: beside its friends again if they are on that floor still
    friend bool operator==(const SeatedCommand &, const SeatedCommand &) = default;
};
struct OverCommand {
    PlayerNo player;
    friend bool operator==(const OverCommand &, const OverCommand &) = default;
};
struct LeadCommand {
    PlayerNo to;
    friend bool operator==(const LeadCommand &, const LeadCommand &) = default;
};
inline constexpr int kMaxRefreshes = 4; // refreshes a player's menu asks in one tick at most (its open and its 25th frame: two)
struct RefreshCommand {
    int times = 1; // 1 to kMaxRefreshes
    friend bool operator==(const RefreshCommand &, const RefreshCommand &) = default;
};
inline constexpr int kLoadoutSlots = 4;        // the port's panel's slots (players checks the slot against the panel's own count)
inline constexpr int kLoadoutEntryBytes = 0x24; // a slot's entry as the asker's panel holds it (players' PlayerLoadout::kEntryBytes)
struct LoadoutCommand {
    int           slot = 0; // 0 to kLoadoutSlots - 1
    unsigned char entry[kLoadoutEntryBytes] = {};
    friend bool operator==(const LoadoutCommand &, const LoadoutCommand &) = default;
};
static_assert(1 + kLoadoutEntryBytes <= static_cast<int>(kMaxCommandBytes), "a loadout ask is one command");
inline constexpr int kActiveHeroes = 4; // the heroes a status is kept for (the game's USER_CHARA_NUM; players checks it)
struct ActiveCommand {
    int hero = 0; // 0 to kActiveHeroes - 1
    friend bool operator==(const ActiveCommand &, const ActiveCommand &) = default;
};
struct SkipCommand {
    friend bool operator==(const SkipCommand &, const SkipCommand &) = default;
};
struct EyeEndCommand {
    friend bool operator==(const EyeEndCommand &, const EyeEndCommand &) = default;
};
// An own menu's act names its places as the game's menu does (its MENU_SWAPITEM_INFO: a kind of place, its slot, its hero),
// with the menu's hand, the heroes, the Ridepod and the badge as places too (players maps each to the game's own; DCO2-NEW-
// coop-s7-own-menu-acts). The kinds are players' (ActPlaceKind); here only their count and the slots' ranges are checked.
inline constexpr int kActPlaceKinds = 15; // players' ActPlaceKind count (players checks it)
inline constexpr int kActSlots = 150;     // a place's slot, 0 to kActSlots - 1 (the game's bag has 150 places)
inline constexpr int kActKinds = 66;      // players' ActKind count: a swap, a use, an exchange, the item page's moves, Spectrumise's two, a build-up, a form, a class change's three, a way out, the Georama parts menu's five, a floor's seal, a rod put away, the aquarium's nine, a fallen player's way out, a revive, a call for help, a support character's ability, a save screen left, an item between players' eight, a rod's points, an own event's menu closed, its place loaded again, a bag sorted, an item written in place three ways, a silent player's own event let go, bought and sold in a shop, a Ridepod's voice, photos looked at, a floor picked on the world map, who lives in a house, in by the door of the house a friend is in, a Georama editor open again, the last words of one who quit heard out
inline constexpr int kActNoteFrom = 24;   // ... the aquarium's and what follows, each with a note after its quantity (players' PlayerAct::note: which fish, which item)
inline constexpr int kActNoteBytes = 40;
// The inventions page's three, whose notes are numbers of two bytes, each checked as it is read (players' IdeasNote, MakeNote): ideas, an
// invention's item, and a making's item, count and four materials with the amount of each.
inline constexpr int kActIdea = 37, kActInvent = 38, kActMake = 39;
inline constexpr int kActIdeaNumbers = 10000; // an idea's number, 0 (none) to kActIdeaNumbers - 1
inline constexpr int kActMakeMost = 999;      // of one item at once
inline constexpr int kActMaterials = 4;
inline constexpr int kActItems = 0x8000; // an item's number in what an act's menu saw (the game's are of two bytes, signed)
struct ActPlace {
    int kind = 0; // 0 to kActPlaceKinds - 1
    int no = 0;   // 0 to kActSlots - 1
    int hero = 0; // 0 to kActiveHeroes - 1
    friend bool operator==(const ActPlace &, const ActPlace &) = default;
};
struct ActCommand {
    int      kind = 0;     // 0 to kActKinds - 1
    ActPlace a;            // a swap's destination; a use's item; the place of a move's line (players' PlayerAct)
    ActPlace b;            // a swap's source; a use's target; a copy's source, a take's lift copy
    ActPlace c;            // a take's landing place
    int      quantity = 0; // a swap's quantity, an exchange's mode, a delete's count, a take's mode, 0 to 255
    std::array<unsigned char, kActNoteBytes> note{}; // (kind from kActNoteFrom on; any bytes: the step takes a fish by its id or none; the inventions page's: checked)
    int      seen_item = 0;  // (a kind under kActNoteFrom) the item its menu saw where it takes from, 0 to kActItems - 1 (0: none said)
    int      seen_count = 0; // ... and how many, 0 to 255
    bool     first = false;  // ... and whether it begins a press (players' ActSeen)
    friend bool operator==(const ActCommand &, const ActCommand &) = default;
};
// An own menu's close's fishing: which of the closes' fishing pieces it reached (the dungeon's; the town's end of a running
// sub game; the town's start), and what the menu's close gave them (its end code was the fishing one or not; its MenuArg
// result: the rod's and the bait's item numbers; its etc flag's hero reload). Every copy's step runs the pieces with these in.
inline constexpr int kFishingDng = 1, kFishingTownExit = 2, kFishingTownStart = 4;
inline constexpr int kFishingPieces = kFishingDng | kFishingTownExit | kFishingTownStart;
struct FishingCommand {
    int  pieces = 0;      // 1 to kFishingPieces
    bool fishing = false; // the close's end code was the fishing one
    bool reload = false;  // the menu's etc flag's hero reload
    int  rod = 0;         // -32768 to 32767 (the game's item number, or what the menu's result held)
    int  bait = 0;        // -32768 to 32767
    friend bool operator==(const FishingCommand &, const FishingCommand &) = default;
};

// A message window's word (players text_windows.cpp): its serial, the same on every copy (1 to kShownSerials - 1), where the
// sayer's own window stands (0 revealing, 1 at a page's end, 2 read to its end) and its page there (for the log).
inline constexpr std::uint32_t kShownSerials = 1u << 24;
inline constexpr int           kShownStates = 3;
inline constexpr int           kShownPages = 256;
struct ShownCommand {
    std::uint32_t serial = 1;
    int           state = 0; // 0 to kShownStates - 1
    int           page = 0;  // 0 to kShownPages - 1
    friend bool operator==(const ShownCommand &, const ShownCommand &) = default;
};

// A session setting's change (core\session_setting.hpp): which and its value, 0 to its SessionSettingHigh.
struct SettingCommand {
    SessionSetting setting = SessionSetting::kTimeSpeed;
    int            value = 0;
    friend bool operator==(const SettingCommand &, const SettingCommand &) = default;
};

// Words of another group's world (core\world_word.hpp): whose they are (a world's: the player who led the group saying them;
// an owner's: the owner), that copy's parting (its epoch, never 0) and their number in it from 1: a word had is not put in again.
struct WorldCommand {
    PlayerNo                               player;
    std::uint32_t                          epoch = 1;
    std::uint32_t                          number = 1;
    int                                    count = 0; // 1 to kWorldWordsMost
    std::array<WorldWord, kWorldWordsMost> words{};   // (past count: as made)
    std::optional<WorldThing>              thing{};   // one thing with an id in place of words (count 0)
    bool                                   more = false; // words of one look, and not its last: in with that one (KeptWords::Arrives)
    friend bool operator==(const WorldCommand &, const WorldCommand &) = default;
};
static_assert(1 + 4 + 4 + 1 + kWorldWordsMost * (1 + 2 + 4) <= static_cast<int>(kMaxCommandBytes), "a world's words are one command");
inline constexpr std::uint8_t kThingMark = 0xFF; // where a word's kind stands: a thing follows
inline constexpr std::uint8_t kMoreMark = 0xFE;  // ... before the first word: more of the same look follow in the next command
static_assert(1 + 4 + 4 + 1 + 1 + 1 + 2 + 8 + kThingBytes <= kMaxCommandBytes && kWorldWhats < kMoreMark, "a world's thing is one command");

// A word on the ready question (ready.hpp): which question, by its number (sync-story counts them, the same on every copy: a word on its
// way as its question closes is never taken for the next one's), and what was said. kSwap: a floor's call's third answer (players seal.hpp).
enum class ReadySay : std::uint8_t { kYes, kNo, kStartNow, kCancel, kSwap, kCount };
struct ReadyCommand {
    std::uint32_t number = 1; // from 1
    ReadySay      say = ReadySay::kNo;
    friend bool   operator==(const ReadyCommand &, const ReadyCommand &) = default;
};

// A mod's act: its id (made of its name, never 0) and its bytes, 1 to kModActBytes; which acts there are is the mods' (state).
inline constexpr std::size_t kModActBytes = kMaxCommandBytes - sizeof(std::uint32_t);
struct ModCommand {
    std::uint32_t                           id = 1;
    int                                     size = 1;
    std::array<unsigned char, kModActBytes> bytes{}; // (past size: zeros)
    friend bool                             operator==(const ModCommand &, const ModCommand &) = default;
};

class Command {
public:
    CommandKind kind() const {
        return kind_;
    }
    std::size_t size() const { // its bytes past kind and length
        return size_;
    }
    // Its bytes, through the checked reader and no other way.
    wire::Reader fields(const char *what) const {
        return wire::Reader(what, bytes_, size_);
    }
    friend bool operator==(const Command &, const Command &) = default; // (bytes past size are zero: kind, length, bytes)

private:
    explicit Command(CommandKind kind) : kind_(kind) {}
    CommandKind   kind_;
    std::uint8_t  size_ = 0;
    unsigned char bytes_[kMaxCommandBytes] = {};

    friend Command                Make(const InCommand &in);
    friend Command                Make(const OutCommand &out);
    friend Command                Make(const OverCommand &over);
    friend Command                Make(const LeadCommand &lead);
    friend Command                Make(const SeatedCommand &seated);
    friend Command                Make(const RefreshCommand &refresh);
    friend Command                Make(const LoadoutCommand &loadout);
    friend Command                Make(const ActiveCommand &active);
    friend Command                Make(const SkipCommand &skip);
    friend Command                Make(const ActCommand &act);
    friend Command                Make(const FishingCommand &fishing);
    friend Command                Make(const EyeEndCommand &eye_end);
    friend Command                Make(const ShownCommand &shown);
    friend Command                Make(const SettingCommand &setting);
    friend Command                Make(const WorldCommand &world);
    friend Command                Make(const ReadyCommand &ready);
    friend Command                Make(const ModCommand &mod);
    friend std::optional<Command> ReadCommand(wire::Reader &r);
};

Command Make(const InCommand &in);
Command Make(const OutCommand &out);
Command Make(const OverCommand &over);
Command Make(const LeadCommand &lead);
Command Make(const SeatedCommand &seated);
Command Make(const RefreshCommand &refresh);
Command Make(const LoadoutCommand &loadout);
Command Make(const ActiveCommand &active);
Command Make(const SkipCommand &skip);
Command Make(const ActCommand &act);
Command Make(const FishingCommand &fishing);
Command Make(const EyeEndCommand &eye_end);
Command Make(const ShownCommand &shown);
Command Make(const SettingCommand &setting);
Command Make(const WorldCommand &world);
Command Make(const ReadyCommand &ready);
Command Make(const ModCommand &mod);

// The kind's fields: nothing when the command is another kind (or its bytes do not read as one).
std::optional<InCommand>   AsIn(const Command &command);
std::optional<OutCommand>  AsOut(const Command &command);
std::optional<OverCommand> AsOver(const Command &command);
std::optional<LeadCommand> AsLead(const Command &command);
std::optional<SeatedCommand> AsSeated(const Command &command);
std::optional<RefreshCommand> AsRefresh(const Command &command);
std::optional<LoadoutCommand> AsLoadout(const Command &command);
std::optional<ActiveCommand>  AsActive(const Command &command);
std::optional<SkipCommand>    AsSkip(const Command &command);
std::optional<ActCommand>     AsAct(const Command &command);
std::optional<FishingCommand> AsFishing(const Command &command);
std::optional<EyeEndCommand>  AsEyeEnd(const Command &command);
std::optional<ShownCommand>   AsShown(const Command &command);
std::optional<SettingCommand> AsSetting(const Command &command);
std::optional<WorldCommand>   AsWorld(const Command &command);
std::optional<ReadyCommand>   AsReady(const Command &command);
std::optional<ModCommand>     AsMod(const Command &command);
// Whether the kind is a player's own ask of the world (kRefresh, kLoadout, kActive, kSkip, kAct, kFishing, kEyeEnd, kShown,
// kSetting, kReady, kMod): the table judges its sender (kSetting: the leader alone) and changes nothing.
bool IsOwnAsk(CommandKind kind);

// The command after the writer's last value: [kind][length][bytes]. A sender tests the writer's ok() once, for the message.
void WriteCommand(wire::Writer &w, const Command &command);
// The next command of a message: nothing when it does not fit (said once, counted): the message is refused, read no further.
std::optional<Command> ReadCommand(wire::Reader &r);
// A datagram of another group's world's words (wire::Kind::kWorldWords): kWorld commands to its end, one at least; anything
// else in it and it is refused whole.
std::optional<std::vector<WorldCommand>> ReadWorldWords(wire::Reader &r);

} // namespace coop::session
