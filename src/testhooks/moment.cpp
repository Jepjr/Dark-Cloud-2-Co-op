// moment.cpp: saved moments (debug\test\moments.py, saved_moment_v2; setup-decisions 89: a moment is anchor and replay only).
// Jep, 2026-12-06. From the M4 probe (m4-replay, report debug\scratch\m4-replay\report.md), which found what an anchor holds:
// the game's own save document as an area begins (not the floor-entry document, which replays the entry twice), the random
// state, the entry argument and mode, DebugFlag (outside the save) and the pad object's input state (it keeps the last press
// across an area's load). A moment is that anchor plus the pads from it to a named tick. dcq makes and loads them; nothing
// else does (dcq\moment.py). Test hook only: with neither switch set, every seam returns at once and the game runs as plain.
//   DC2_MOMENT_MAKE=<dir>  at the DC2_MOMENT_AREA'th area start (1 if unset): <dir>\autosave.json and anchor.txt; then one
//                          line a tick to <dir>\hash.txt; at tick DC2_MOMENT_TICK: "moment: made ..." and the copy exits 0
//   DC2_MOMENT_LOAD=<dir>  start in the anchor's area from the anchor's document (dcq puts it in this copy's saves), set the
//                          random state, DebugFlag and pads at its area start, drive the pads from DC2_MOMENT_PADS, and check
//                          each tick's hash against <dir>\hash.txt: a difference is "moment: DIFFERS ..." and exit 4 (the save's of
//                          the moment's own tick as it was before the link's work of that frame: SaveAtPads). At the
//                          moment's tick, "moment: loaded"; then "row: tick <n>" a tick, n from the moment; exit 0 at
//                          DC2_ROW_TICKS. The test switches (DC2_MUTATE, src\core\switches.hpp) are held off until the
//                          moment's tick: the replay runs as recorded, a twin acts on the row's ticks
//   DC2_ROW_LOG=<file>     where those lines go (dcq reads the copy's *.log); stderr when unset
//   DC2_ROW_SUMS=1         after each "row: tick <n>", "row: sums tick=<n> r=.. s=.. c=.. m=.. p=.. o=.. k=.. open=<n> faults=<n>":
//                          hash.txt's parts, then the random scopes open (0 between frames) and their faults (rand_streams.hpp);
//                          then "row: steps tick=<n> w=<n> pl=<h>": the world's steps (players.hpp WorldSteps: two copies
//                          compare their worlds step by step) and every player's parts folded (checksum.hpp PlayerPartSums)
//   DC2_MOMENT_SAY_DIFFERS=1  a loading copy whose tick differs from the recording says "row: differs tick=<t> parts=<p>" and
//                          plays on, for a row whose question is that equality (players_one_player_plain), not its setup
// hash.txt: "<tick> r s c m p o k", the parts: the world's random state, save image (its address-shaped photo pointers left out),
// characters (position, rotation, velocity), monsters (the monster manager's slots: M4's sum read the scene's, which marks only
// the player active), the player's status, mode (loop, dungeon mode, frame rate, DebugFlag, floor timer and flags), pad 1.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/link/leave_release.hpp"
#include "coop/link/link.hpp"
#include "coop/link/local_players.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/anchor.hpp"
#include "coop/state/checksum.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/testhooks/first_port.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/testhooks/testplay.hpp"
#include "coop/view/view.hpp"

namespace {

namespace fs = std::filesystem;

constexpr int kParts = 7;
constexpr const char *kPartNames[kParts] = {"r", "s", "c", "m", "p", "o", "k"};
using Sums = std::array<std::uint64_t, kParts>;

// The port's retail generator (runtime.cpp: state = state * 1103515245 + 12345, rand = state & 0x7FFFFFFF): its outputs depend
// only on the state's low 31 bits, so those are the random state a moment records and checks.
constexpr std::uint32_t kRandBits = 0x7FFFFFFFu;

// LOCAL, lifetime: the process. The hook's own bookkeeping; what it writes into the game is the anchor's (state\anchor.hpp: the
// one function a join takes its leader's by), in a loading copy only.
struct Moment {
    bool              configured = false;
    bool              making = false;
    bool              loading = false;
    fs::path          dir;
    std::FILE        *log = stderr;
    std::FILE        *hash = nullptr;
    int               area = 1;     // make: which area start is the anchor
    int               areas = 0;    // area starts seen
    long long         tick = 0;     // the moment's tick, from the anchor
    long long         row_ticks = 0;
    bool              row_sums = false; // DC2_ROW_SUMS=1: each row tick's sums too (rows comparing two copies' worlds)
    std::optional<std::uint64_t> pads_save; // the save's sum before the link's work of this frame (SaveAtPads)
    int               pads_same = 0, pads_moved = 0; // ... on how many ticks before the moment's it was the frame's end's, and was not
    bool              reached = false; // the moment's tick is over
    bool              say_differs = false; // DC2_MOMENT_SAY_DIFFERS=1: a difference is a row line, not the copy's end
    int               anchor_frame = -1;
    bool              arriving = false; // the join row's arriver (DC2_LINK_JOIN): its leader's offer, not the moment, from its boot
    coop::state::Anchor anchor;     // load: the moment's (its document autosave.json, the rest anchor.txt)
    std::string       pads_path;
    std::vector<Sums> want;         // load: hash.txt
};

Moment moment;

void Say(const char *text) {
    std::fprintf(moment.log, "%s\n", text);
    std::fflush(moment.log);
}

[[noreturn]] void Fail(const std::string &why) {
    Say(("moment: FAILED " + why).c_str());
    std::exit(4);
}

std::string Env(const char *name) {
    const char *value = std::getenv(name);
    return value != nullptr ? value : "";
}

void Configure() {
    if (moment.configured) {
        return;
    }
    moment.configured = true;
    const std::string make = Env("DC2_MOMENT_MAKE");
    const std::string load = Env("DC2_MOMENT_LOAD");
    moment.making = !make.empty();
    moment.loading = !load.empty() && !moment.making;
    if (!moment.making && !moment.loading) {
        return;
    }
    moment.dir = moment.making ? make : load;
    // A twin acts from the moment's tick: the replay runs as recorded (switches.hpp). A row whose question is the replay's own
    // equality (DC2_MOMENT_SAY_DIFFERS=1) lets its twin act in the replay: that is where its check looks.
    coop::SwitchesHold(moment.loading && Env("DC2_MOMENT_SAY_DIFFERS") != "1");
    if (const std::string log = Env("DC2_ROW_LOG"); !log.empty()) {
        if (std::FILE *file = std::fopen(log.c_str(), "a"); file != nullptr) {
            moment.log = file;
        }
    }
    moment.area = Env("DC2_MOMENT_AREA").empty() ? 1 : std::atoi(Env("DC2_MOMENT_AREA").c_str());
    moment.tick = std::atoll(Env("DC2_MOMENT_TICK").c_str());
    moment.row_ticks = std::atoll(Env("DC2_ROW_TICKS").c_str());
    moment.row_sums = Env("DC2_ROW_SUMS") == "1";
    moment.say_differs = Env("DC2_MOMENT_SAY_DIFFERS") == "1";
    moment.pads_path = Env("DC2_MOMENT_PADS");
}

std::uint32_t ReadRand() { // the world stream's state: called between frames only, every scope closed (rand_streams.hpp)
    return coop::RandWorldState() & kRandBits;
}

struct Hash {
    std::uint64_t h = 0xCBF29CE484222325ull;
    void Bytes(const void *data, std::size_t size) {
        const auto *p = static_cast<const unsigned char *>(data);
        std::size_t i = 0;
        for (; i + 8 <= size; i += 8) {
            std::uint64_t word = 0;
            std::memcpy(&word, p + i, 8);
            h = (h ^ word) * 0x100000001B3ull;
        }
        for (; i < size; ++i) {
            h = (h ^ p[i]) * 0x100000001B3ull;
        }
    }
    template <class T>
    void Value(const T &value) {
        Bytes(&value, sizeof(value));
    }
};

void AddBody(Hash &hash, CCharacter2 *chara) {
    float position[4]{};
    float rotation[4]{};
    chara->GetPosition(position);
    chara->GetRotation(rotation);
    hash.Value(position);
    hash.Value(rotation);
    hash.Value(chara->velocity);
}

std::uint64_t SaveSum() {
    Hash save;
    if (CSaveData *data = GetSaveData(); data != nullptr) {
        // Every byte but USER_PICTURE_INFO::image (userdata.hpp:795): a pointer into the save's own photo_work, set by the
        // photo menu (inventmn.cpp:912) and left null by a load; the save document never carries it.
        const auto *base = reinterpret_cast<const unsigned char *>(data);
        std::size_t from = 0;
        for (const USER_PICTURE_INFO &photo : data->user_data.invent_data.photo) {
            const auto at = static_cast<std::size_t>(reinterpret_cast<const unsigned char *>(&photo.image) - base);
            save.Bytes(base + from, at - from);
            from = at + sizeof(photo.image);
        }
        save.Bytes(base + from, sizeof(CSaveData) - from);
    }
    return save.h;
}

Sums TickSums() {
    Hash rand_part, chars, monsters, player, mode, pad;
    rand_part.Value(ReadRand());
    const std::uint64_t save = SaveSum();
    const bool dungeon = PortLoopNo == LOOP_DUNGEON;
    if (CScene *scene = GetMainScene(); scene != nullptr) {
        for (int slot = 0; slot < 128; ++slot) {
            CCharacter2 *chara = scene->IsActive(SCENE_DATA_CHARA, slot) ? scene->GetCharacter(slot) : nullptr;
            if (chara != nullptr) {
                chars.Value(slot);
                AddBody(chars, chara);
            }
        }
    }
    if (dungeon && ActiveMonster != nullptr) {
        for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
            CActiveMonster *monster = ActiveMonster->GetActiveMonster(i);
            if (monster == nullptr || monster->state == ACTIVE_MONSTER_NONE) {
                continue;
            }
            monsters.Value(i);
            AddBody(monsters, monster);
            monsters.Value(monster->life);
            monsters.Value(monster->state);
            monsters.Value(monster->now_status);
            monsters.Value(monster->prog_no);
            monsters.Value(monster->damage_time);
            monsters.Value(monster->target_dist);
        }
    }
    if (dungeon && MainChara__2 != nullptr) {
        player.Value(MainChara__2->now_status);
        player.Value(MainChara__2->prog_no);
        player.Value(MainChara__2->muteki_time);
        player.Value(MainChara__2->damage_time);
        player.Value(MainChara__2->hold_type);
        player.Value(MainChara__2->guard_flag);
        player.Value(MainChara__2->blow_time);
    }
    mode.Value(PortLoopNo);
    mode.Value(dungeon ? DngStatus.mode : -1);
    mode.Value(mgFrameRate);
    mode.Value(DebugFlag);
    if (dungeon && BattleAreaScene != nullptr) {
        mode.Value(BattleAreaScene->timer);
        mode.Value(BattleAreaScene->pause_flag);
        mode.Value(BattleAreaScene->floor_status);
    }
    const PAD_STATUS &held = GamePad__2.pad[0];
    pad.Value(held.button);
    pad.Value(held.left_x);
    pad.Value(held.left_y);
    pad.Value(held.right_x);
    pad.Value(held.right_y);
    return {rand_part.h, save, chars.h, monsters.h, player.h, mode.h, pad.h};
}

// The game's step of a frame comes first, then the link's work at the frame's pads (MainLoop, CoopSeamFramePads), then the frame's end, where a tick is
// compared. A link row's session is open from the tick before the moment's (link_frame.ipp), so on the moment's own tick that work is done on a save
// the recording's plain copy left as it was (a town's first parts named: sync-items town.cpp FirstPartsUnnamed). So there the save is the one of
// before it, held to the recording like any other. On the ticks before, with no link, both are taken: nothing else may change it in between.
// What the link itself changes on that frame is compared between the copies only, never with the recording. (A join row's arriver has no such tick.)
void SaveAtPads() {
    if (moment.loading && !moment.arriving && moment.anchor_frame >= 0 && !moment.reached) {
        moment.pads_save = SaveSum();
    }
}

std::string Hex(const void *data, std::size_t size) {
    static const char kDigits[] = "0123456789abcdef";
    std::string text;
    const auto *p = static_cast<const unsigned char *>(data);
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[p[i] >> 4];
        text += kDigits[p[i] & 15];
    }
    return text;
}

void ReadAnchor() {
    std::ifstream file(moment.dir / "anchor.txt");
    std::string   key, value;
    bool          rand_ok = false;
    coop::state::Anchor &anchor = moment.anchor;
    while (file >> key >> value) {
        if (key == "rand") {
            anchor.rand = static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
            rand_ok = true;
        } else if (key == "pad") {
            anchor.pad = value;
        } else if (key == "loop") {
            anchor.loop = std::stoi(value);
        } else if (key == "debug") {
            anchor.debug = std::stoi(value);
        } else if (key == "arg") {
            anchor.arg.clear();
            for (std::size_t i = 0; i + 1 < value.size(); i += 2) {
                anchor.arg.push_back(static_cast<unsigned char>(std::stoul(value.substr(i, 2), nullptr, 16)));
            }
        }
    }
    std::ifstream     document(moment.dir / "autosave.json", std::ios::binary);
    std::stringstream text;
    text << document.rdbuf();
    anchor.document = text.str();
    std::ifstream hashes(moment.dir / "hash.txt");
    std::string   line;
    while (std::getline(hashes, line)) {
        std::istringstream in(line);
        long long          tick = 0;
        Sums               sums{};
        in >> tick;
        for (std::uint64_t &part : sums) {
            in >> std::hex >> part;
        }
        if (in && tick == static_cast<long long>(moment.want.size()) + 1) {
            moment.want.push_back(sums);
        }
    }
    if (!rand_ok || anchor.arg.empty() || anchor.loop < 0 || anchor.document.empty() || static_cast<long long>(moment.want.size()) != moment.tick) {
        Fail("no whole moment in " + moment.dir.string() + " (anchor.txt, autosave.json, or hash.txt to tick " + std::to_string(moment.tick) + ")");
    }
}

// The moment's anchor, made by the one function (state MakeAnchor): its document as autosave.json, the rest as anchor.txt.
void MakeAnchor(int frame) {
    moment.anchor_frame = frame;
    std::error_code error;
    fs::create_directories(moment.dir, error);
    std::string                        why;
    const std::optional<coop::state::Anchor> anchor = coop::state::MakeAnchor(&why);
    if (!anchor) {
        Fail("no anchor: " + why);
    }
    {
        std::ofstream document(moment.dir / "autosave.json", std::ios::binary | std::ios::trunc);
        document.write(anchor->document.data(), static_cast<std::streamsize>(anchor->document.size()));
        if (!document) {
            Fail("the anchor's document could not be written");
        }
    }
    const CSaveData *save = GetSaveData();
    std::ofstream out(moment.dir / "anchor.txt");
    out << "frame " << frame << "\nrand " << std::hex << anchor->rand << std::dec << "\nloop " << anchor->loop << "\nstage "
        << (save != nullptr ? save->save_dungeon.stage_id : -1) << "\narg " << Hex(anchor->arg.data(), anchor->arg.size()) << "\nmap_no "
        << InitArg.map_no << "\nfloor_no " << InitArg.floor_no << "\ndebug " << anchor->debug << "\npad " << anchor->pad << "\n";
    moment.hash = std::fopen((moment.dir / "hash.txt").string().c_str(), "w");
    char text[160];
    std::snprintf(text, sizeof(text), "moment: anchor frame=%d loop=%d map=%d floor=%d rand=%08x", frame, PortLoopNo, InitArg.map_no,
                  InitArg.floor_no, anchor->rand);
    Say(text);
}

// This copy's pad lines (the moment's, then its row's), their frames from this one: at the anchor's area start, an arriver's too.
void PadsFrom(int frame) {
    InputScript script;
    std::string error;
    std::ifstream file(moment.pads_path.empty() ? moment.dir / "pads.input" : fs::path(moment.pads_path));
    std::stringstream text;
    text << file.rdbuf();
    if (!InputScriptParse(text.str(), script, error)) {
        Fail("pads: " + error);
    }
    for (InputScriptStep &step : script.steps) {
        step.frame += frame;
    }
    coop::testhooks::ScriptReadsKeep(script); // (read at the link's first delay, whatever its delay: script_reads.cpp)
    InputScriptInstall(std::move(script));
    InputScriptApply(frame);
}

// At the anchor's area start: its random state and pads (state TakeAnchorArea), then the moment's pads from here.
void LoadAnchor(int frame) {
    moment.anchor_frame = frame;
    coop::state::TakeAnchorArea(moment.anchor);
    PadsFrom(frame);
    char line[96];
    std::snprintf(line, sizeof(line), "moment: anchor frame=%d loop=%d", frame, PortLoopNo);
    Say(line);
}

std::string Where() {
    const CSaveData *save = GetSaveData();
    const bool dungeon = PortLoopNo == LOOP_DUNGEON;
    char text[200];
    std::snprintf(text, sizeof(text), "loop=%d map=%d floor=%d stage=%d dmode=%d control=%d", PortLoopNo, InitArg.map_no,
                  save != nullptr && save->save_dungeon.stage_id >= 0 ? save->save_dungeon.floor_id[save->save_dungeon.stage_id] : -1,
                  save != nullptr ? save->save_dungeon.stage_id : -1, dungeon ? DngStatus.mode : -1,
                  (dungeon ? PortDungeonFieldControl() : PortLoopNo == LOOP_EDIT && PortTownFieldControl()) ? 1 : 0);
    return text;
}

} // namespace

void CoopSeamStart(int *loop_no, INIT_LOOP_ARG *arg) {
    coop::testhooks::RowFirstPort(); // (before anything opens a port)
    Configure();
    if (!Env("DC2_ROW_LOG").empty()) { // (a row's copy: a fault of the checksum's parts hides every desync, so it ends here, and every row is red by its exit)
        coop::state::OnPartsFault([] {
            coop::LogSettle(); // (the fault's line)
            std::fflush(nullptr);
            std::_Exit(6);
        });
    }
    coop::PlayersStart(); // the record registry, in its one order: players' lines, then view's, then state's
    coop::ViewStart();
    coop::WatchDraws(coop::DrawGuard); // (DC2_OWN_GUARD: a draw changes nothing the step sums)
    coop::link::RecordsStart();
    coop::link::SetPadsWatch(moment.loading ? SaveAtPads : nullptr);
    coop::roster::StartSession();
    coop::testhooks::LocalPlayersStart();
    if (coop::link::HandedSeatStart(loop_no, arg) || coop::testplay::Start(loop_no, arg) || !moment.loading) {
        return;
    }
    if (coop::testhooks::LinkJoinsHere()) { // the join row's arriver: its leader's anchor (the one way in), its ticks from its area
        moment.arriving = true;
        moment.tick = 0;
        coop::SwitchesHold(false); // (a twin acts in the arrival: that is where its check looks)
        if (!coop::testhooks::LinkJoinAtBoot(loop_no, arg) || (!coop::link::Arriving() && !coop::link::Linked())) {
            Say("moment: the arriver's join failed");
            std::exit(3);
        }
        return;
    }
    ReadAnchor();
    std::string why;
    if (!coop::state::TakeAnchorMode(moment.anchor, loop_no, arg, &why)) { // (the game's own loader, as a join's)
        Fail("the anchor's document did not load: " + why);
    }
}

void CoopSeamAreaStart(int loop_no) {
    coop::EventAreaStarts();
    Configure();
    if ((moment.making || moment.loading) && moment.anchor_frame < 0 && coop::state::AreaMode(loop_no)) {
        const int frame = mgPortFrameCount();
        if (moment.arriving) {
            moment.anchor_frame = frame; // (its anchor the link's, taken below: its row's ticks from here)
            PadsFrom(frame);
            Say(("moment: arrived frame=" + std::to_string(frame) + " loop=" + std::to_string(loop_no)).c_str());
        } else if (moment.loading) {
            LoadAnchor(frame);
            coop::testhooks::LinkJoinLeadAtArea(); // (a join row's leader: linked from here, its anchor this area's)
        } else if (++moment.areas == moment.area) {
            MakeAnchor(frame);
        }
    }
    coop::testplay::AreaStart(loop_no);
    coop::link::AreaStart(loop_no); // (after a moment's own: a leader's anchor is the area's start as the copy has it)
}

namespace {
void RowsFrame(int frame) {
    Configure();
    coop::testhooks::LocalPlayersFrame(frame, moment.loading && moment.anchor_frame >= 0 ? frame - moment.anchor_frame - moment.tick : 0);
    coop::testhooks::LobbyRowFrame(frame);
    // (a made moment's: the row's own ticks, none before the moment)
    coop::testhooks::SoundRowFrame(!moment.loading ? frame : moment.anchor_frame >= 0 ? frame - moment.anchor_frame - moment.tick : -1);
    coop::testhooks::CameraRowFrame(!moment.loading ? frame : moment.anchor_frame >= 0 ? frame - moment.anchor_frame - moment.tick : -1);
    coop::testhooks::SplitRowFrame(!moment.loading ? frame : moment.anchor_frame >= 0 ? frame - moment.anchor_frame - moment.tick : -1);
    if (moment.loading && moment.anchor_frame >= 0) {
        coop::testhooks::MathRowFrame(frame - moment.anchor_frame - moment.tick);
        coop::testhooks::AvRowFrame(frame - moment.anchor_frame - moment.tick);
        coop::testhooks::FramePartsFrame(frame - moment.anchor_frame - moment.tick);
        coop::testhooks::FishLoadFrame(frame - moment.anchor_frame - moment.tick);
        coop::testhooks::LinkRowFrame(frame - moment.anchor_frame - moment.tick);
        coop::testhooks::ScriptReadsFrame(frame);
        coop::testhooks::HelloRowFrame(frame - moment.anchor_frame - moment.tick);
        coop::testhooks::SnapshotTripFrame(frame - moment.anchor_frame - moment.tick, Say);
        coop::testhooks::SnapshotRaceFrame(frame - moment.anchor_frame - moment.tick, Say);
    }
    if ((!moment.making && !moment.loading)) {
        return;
    }
    const long long tick = moment.anchor_frame < 0 ? 0 : frame - moment.anchor_frame;
    if (tick < moment.tick && frame % 60 == 0) { // the runner's HANG watch reads bytes: a copy on its way to its moment says so
        Say(("moment: frame " + std::to_string(frame)).c_str());
    }
    if (tick <= 0) {
        return;
    }
    if (tick <= moment.tick) {
        Sums                               sums = TickSums();
        const std::optional<std::uint64_t> pads_save = std::exchange(moment.pads_save, std::nullopt); // (none: a frame of another loop's, no link in it)
        if (pads_save && tick == moment.tick) {
            sums[1] = *pads_save;
        } else if (pads_save && !coop::link::Linked()) {
            ++(*pads_save == sums[1] ? moment.pads_same : moment.pads_moved);
        }
        if (moment.making) {
            std::fprintf(moment.hash, "%lld", tick);
            for (std::uint64_t part : sums) {
                std::fprintf(moment.hash, " %016llx", static_cast<unsigned long long>(part));
            }
            std::fprintf(moment.hash, "\n");
        } else {
            std::string differ;
            for (int p = 0; p < kParts; ++p) {
                differ += sums[p] != moment.want[tick - 1][p] ? std::string(differ.empty() ? "" : ",") + kPartNames[p] : "";
            }
            if (!differ.empty() && moment.say_differs) {
                Say(("row: differs tick=" + std::to_string(tick) + " parts=" + differ).c_str());
            } else if (!differ.empty()) {
                Say(("moment: DIFFERS tick=" + std::to_string(tick) + " parts=" + differ).c_str());
                std::exit(4);
            }
        }
    }
    if (tick == moment.tick) {
        moment.reached = true;
        if (moment.loading) {
            Say(("row: moment save same=" + std::to_string(moment.pads_same) + " moved=" + std::to_string(moment.pads_moved)).c_str());
        }
        Say(("moment: " + std::string(moment.making ? "made" : "loaded") + " tick=" + std::to_string(tick) + " frame=" +
             std::to_string(frame) + " " + Where()).c_str());
        if (moment.making) {
            std::fclose(moment.hash);
            std::exit(0);
        }
        coop::SwitchesHold(false);
    }
    if (moment.loading && tick > moment.tick) {
        const long long row = tick - moment.tick;
        Say(("row: tick " + std::to_string(row)).c_str());
        if (moment.row_sums) { // the parts as hash.txt's, then the random scopes
            const Sums sums = TickSums();
            std::string line = "row: sums tick=" + std::to_string(row);
            for (int p = 0; p < kParts; ++p) {
                char part[32];
                std::snprintf(part, sizeof(part), " %s=%016llx", kPartNames[p], static_cast<unsigned long long>(sums[p]));
                line += part;
            }
            const coop::RandScopeCount scopes = coop::RandScopes();
            std::uint64_t players = 14695981039346656037ull; // every player's parts, folded (the "row: sum" lines' parts)
            for (const coop::state::PartSum &part : coop::state::PlayerPartSums()) {
                players = (players ^ part.sum) * 1099511628211ull;
            }
            char folded[24];
            std::snprintf(folded, sizeof(folded), "%016llx", static_cast<unsigned long long>(players));
            line += " open=" + std::to_string(scopes.open) + " faults=" + std::to_string(scopes.faults);
            Say(line.c_str());
            line = "row: steps tick=" + std::to_string(row) + " w=" + std::to_string(coop::WorldSteps()) + " pl=" + folded;
            Say(line.c_str());
        }
        // (a join row's copies count ticks from different areas' starts: each ends at the group's frame the row names)
        if (moment.row_ticks > 0 && (row >= moment.row_ticks || coop::testhooks::LinkJoinRow()) && coop::testhooks::LinkRowEnds(moment.row_ticks) && coop::testhooks::HelloRowEnds()) {
            coop::testhooks::HelloRowEnd(row);
            coop::testhooks::LinkRowEnd(row);
            std::exit(0);
        }
    }
}
} // namespace

void CoopSeamFrameEnd(int frame) {
    RowsFrame(frame);
    coop::SoundShareFrame(); // (every loop's frames end here, the title's and a pause's among them)
    coop::link::FrameDrawn(); // (after the rows' lines: the frame they stamp is drawn)
    coop::testplay::FrameEnd(frame);
}
