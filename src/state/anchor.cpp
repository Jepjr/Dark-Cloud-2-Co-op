// anchor.cpp: the state a place began from (anchor.hpp). Jep, 2026-12-10. The moment's anchor (testhooks\moment.cpp, M4) made
// one function: a moment and a join make and take it here.
#include "coop/state/anchor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "coop/core/log_line.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/arrival_document.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/rand_streams.hpp"
#include "coop/state/snapshot.hpp"
#include "coop/wire/reader.hpp"
#include "coop/wire/writer.hpp"

namespace coop::state {
namespace {

static_assert(sizeof(INIT_LOOP_ARG) <= kAnchorArgBytes, "an anchor's argument holds INIT_LOOP_ARG");

// The port's retail generator (runtime.cpp: state = state * 1103515245 + 12345, rand = state & 0x7FFFFFFF): its outputs depend
// only on the state's low 31 bits.
constexpr std::uint32_t kRandBits = 0x7FFFFFFFu;

// LOCAL, lifetime: tick (filled and read inside one MakeAnchor call). The document's text the seam took, while making one.
struct Taking {
    bool        took = false;
    std::string text;
};
Taking g_taking;

// CONST: where the port keeps its play-time credit (play_time.cpp's one static; CoopSeamPlayTimeCredit tells it at MainLoop's
// start and the same address at each reset after): MakeAnchor reads the credit through it, TakeAnchorMode sets it.
int *g_credit = nullptr;
// CONST: where the port keeps a loaded town autosave's spot (save_slots.cpp's one static; CoopSeamKeptSpot tells the same address at each
// set): MakeAnchor reads it. Not told yet: nothing was ever loaded, so none waits.
const std::optional<AutosaveSpawn> *g_spot = nullptr;

std::optional<AnchorSpot> SpotWaiting() {
    if (g_spot == nullptr || !*g_spot) {
        return std::nullopt;
    }
    const AutosaveSpawn &from = **g_spot;
    AnchorSpot           spot{.map_no = from.map_no};
    std::ranges::copy(from.position, spot.position);
    std::ranges::copy(from.rotation, spot.rotation);
    std::ranges::copy(from.camera_pos, spot.camera_pos);
    std::ranges::copy(from.camera_ref, spot.camera_ref);
    return spot;
}

void SpotWaits(const std::optional<AnchorSpot> &spot) {
    if (!spot) {
        SaveSlotSetPendingSpawn(std::nullopt);
        return;
    }
    AutosaveSpawn to;
    to.counter = 1; // (none is no spawn: save_slots.cpp ValidSpawn)
    to.map_no = spot->map_no;
    std::ranges::copy(spot->position, to.position);
    std::ranges::copy(spot->rotation, to.rotation);
    std::ranges::copy(spot->camera_pos, to.camera_pos);
    std::ranges::copy(spot->camera_ref, to.camera_ref);
    SaveSlotSetPendingSpawn(to);
}

// The pad object's input state (pad, previous_pad, the repeat timers) and its locks.
std::pair<unsigned char *, std::size_t> PadInput() {
    auto *from = reinterpret_cast<unsigned char *>(&GamePad__2.pad[0]);
    auto *to = reinterpret_cast<unsigned char *>(&GamePad__2.axis_threshold[0]);
    return {from, static_cast<std::size_t>(to - from)};
}

std::string Hex(const void *data, std::size_t size) {
    static const char kDigits[] = "0123456789abcdef";
    std::string       text;
    const auto       *p = static_cast<const unsigned char *>(data);
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[p[i] >> 4];
        text += kDigits[p[i] & 15];
    }
    return text;
}

int Digit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool Unhex(const std::string &text, unsigned char *out, std::size_t size) {
    if (text.size() != size * 2) {
        return false;
    }
    for (std::size_t i = 0; i < size; ++i) {
        const int high = Digit(text[i * 2]), low = Digit(text[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        out[i] = static_cast<unsigned char>(high * 16 + low);
    }
    return true;
}

// The pad block's three parts, or false: not this build's (their sizes are the build's).
bool SplitPad(const std::string &text, std::string parts[3]) {
    const std::size_t one = text.find(':');
    const std::size_t two = one == std::string::npos ? std::string::npos : text.find(':', one + 1);
    if (two == std::string::npos) {
        return false;
    }
    parts[0] = text.substr(0, one);
    parts[1] = text.substr(one + 1, two - one - 1);
    parts[2] = text.substr(two + 1);
    return parts[0].size() == PadInput().second * 2 && parts[1].size() == sizeof(GamePad__2.key_lock) * 2 &&
           parts[2].size() == sizeof(GamePad__2.key_lock2) * 2;
}

} // namespace

std::string PadText() {
    const auto [at, size] = PadInput();
    return Hex(at, size) + ":" + Hex(&GamePad__2.key_lock, sizeof(GamePad__2.key_lock)) + ":" + Hex(&GamePad__2.key_lock2, sizeof(GamePad__2.key_lock2));
}

bool PadFits(const std::string &text) {
    std::string parts[3];
    if (!SplitPad(text, parts)) {
        return false;
    }
    std::vector<unsigned char> scratch(PadInput().second); // (the input block, 1104 bytes here: SplitPad held each part to its size)
    return Unhex(parts[0], scratch.data(), parts[0].size() / 2) && Unhex(parts[1], scratch.data(), parts[1].size() / 2) &&
           Unhex(parts[2], scratch.data(), parts[2].size() / 2);
}

std::optional<Anchor> MakeAnchor(std::string *why) {
    Anchor anchor;
    anchor.rand = RandWorldState() & kRandBits; // (between frames: every scope closed; read before the document is built, as M4's)
    bool took = false;
    {
        g_taking = Taking{};
        const ArrivalDocument call;
        took = SaveSlotWriteAutosave(LOOP_EDIT) && g_taking.took; // (the game's own document of the game as it stands; the seam takes it before the list of saves is read)
        anchor.document = std::move(g_taking.text);
        g_taking = Taking{};
    }
    if (!took) {
        *why = "the game built no save document (no saves folder could be made)";
        return std::nullopt;
    }
    anchor.loop = PortLoopNo;
    anchor.arg.assign(reinterpret_cast<const unsigned char *>(&InitArg), reinterpret_cast<const unsigned char *>(&InitArg) + sizeof(InitArg));
    anchor.debug = DebugFlag;
    anchor.count = GetPlayTimeCountFlag() != 0 ? 1 : 0;
    anchor.credit = g_credit != nullptr ? *g_credit : 0;
    anchor.pad = PadText();
    anchor.spot = SpotWaiting();
    if (CScene *scene = GetMainScene(); scene != nullptr) {
        anchor.scene = AnchorScene{scene->skip_load_bgm, scene->skip_play_bgm, scene->now_map_no, scene->old_map_no,
                                   scene->GetActiveBgmInfo()->vol};
        anchor.maps = ReadMapNumbers();
    }
    return anchor;
}

std::optional<Anchor> MakeTownAnchor(int town, std::string *why) {
    const CSaveData *const save = GetSaveData();
    std::optional<Anchor>  anchor = town >= 0 && save != nullptr ? MakeAnchor(why) : std::nullopt;
    if (!anchor) {
        *why = town < 0 || save == nullptr ? "no town to start in" : *why;
        return std::nullopt;
    }
    INIT_LOOP_ARG arg;
    arg.map_no = town;
    arg.event_no = 100;
    arg.mc_load = 1;
    anchor->loop = LOOP_EDIT;
    anchor->arg.assign(reinterpret_cast<const unsigned char *>(&arg), reinterpret_cast<const unsigned char *>(&arg) + sizeof arg);
    anchor->count = 1;
    anchor->spot.reset(); // (the leader's own load's: this town's start is the friend's alone)
    anchor->scene = AnchorScene{.now_map_no = save->prev_map_no, .bgm_vol = anchor->scene ? anchor->scene->bgm_vol : 0};
    anchor->maps = MapNumbers{};
    return anchor;
}

std::optional<Anchor> MakeFloorAnchor(int stage, int floor, std::string *why) {
    std::optional<Anchor> anchor = MakeAnchor(why);
    if (anchor) {
        INIT_LOOP_ARG arg; // (editloop.cpp:1385-1391, TownMenuMove's, and its event)
        arg.map_no = stage;
        arg.floor_no = floor;
        arg.event_no = 1010;
        anchor->loop = LOOP_DUNGEON;
        anchor->arg.assign(reinterpret_cast<const unsigned char *>(&arg), reinterpret_cast<const unsigned char *>(&arg) + sizeof arg);
        anchor->count = 1;
        anchor->spot.reset();
        anchor->maps = MapNumbers{};
    }
    return anchor;
}

bool StartsOnFloor(const Anchor &anchor) {
    return anchor.loop == LOOP_DUNGEON;
}

bool AreaMode(int loop_no) {
    return loop_no == LOOP_DUNGEON || loop_no == LOOP_EDIT;
}

void TitleMode(int *loop_no, INIT_LOOP_ARG *arg) {
    *loop_no = LOOP_TITLE;
    *arg = INIT_LOOP_ARG{}; // (map 0: the developer menu's "beginning" row's title, mainloop.cpp)
    // MainLoop's mode exit, which a session's end leaves its area by, turns the retail debug mode on for the developer menu it
    // goes to: this copy goes to the title, a player's, where a boot has it off (kept on, the next game played with the debug
    // keys live: R3 the floor's debug menu, Select and Start out of the place).
    DebugFlag = 0;
}

void EndingMode(int *loop_no, INIT_LOOP_ARG *arg, bool first) {
    TitleMode(loop_no, arg); // (the debug mode off, as there)
    char name[8]{};
    std::snprintf(name, sizeof name, "%s", first ? "i04h01" : "s60");
    *loop_no = LOOP_EDIT;
    arg->map_no = SearchMapNo(name);
    arg->event_no = first ? 530 : 500;
    coop::LogLine("link: the session over: the ending next (map %d, event %d)\n", arg->map_no, arg->event_no);
}

namespace {

// LOCAL, lifetime: link (ended at its close). This copy's own Time Speed as its save held it before the session's first take (a
// take brings the leader's, the session's: players\pads.cpp), put back as the session ends (OwnOptionsEnded).
struct OwnTime {
    bool         held = false;
    std::int32_t fast_time = 0;
};
OwnTime g_own_time;
std::optional<SV_CONFIG_OPTION> g_options; // LOCAL, lifetime: tick (kept and put back around one put: OwnOptionsKeep)

} // namespace

bool TakeAnchorMode(const Anchor &anchor, int *loop_no, INIT_LOOP_ARG *arg, std::string *why) {
    if (!AreaMode(anchor.loop)) {
        *why = "its mode is no area's (" + std::to_string(anchor.loop) + ")";
        return false;
    }
    if (anchor.arg.size() != sizeof(INIT_LOOP_ARG) || !PadFits(anchor.pad)) {
        *why = "its argument or pad block is not this build's";
        return false;
    }
    // The game's own loader reads the document from a file of this copy's saves folder (not a save's name: no list shows it),
    // removed once loaded.
    std::error_code             error;
    const std::filesystem::path path = SaveSlotsRoot() / "coop-anchor.json";
    std::filesystem::create_directories(SaveSlotsRoot(), error);
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(anchor.document.data(), static_cast<std::streamsize>(anchor.document.size()));
        if (!file) {
            *why = "its document could not be put in this copy's saves folder";
            return false;
        }
    }
    // This copy's own options (DC1's DCO-145, KeepOwnOptions; DCO2-NEW-coop-s7-host-settings): the document is the leader's whole
    // save, its options too (vibration, damage numbers, gauges, captions, camera, Message Speed: SV_CONFIG_OPTION), each one of
    // this copy's own player's, read by its own draw, pad or windows alone and out of the save's sum (world_parts.cpp). They are
    // kept through the load; only Time Speed, the session's, is the document's (its own kept for the session's end).
    CSaveData *const       save = GetSaveData();
    const SV_CONFIG_OPTION own = save != nullptr ? save->config : SV_CONFIG_OPTION{};
    if (save != nullptr && !g_own_time.held) {
        g_own_time = OwnTime{true, own.fast_time};
    }
    CMemoryCardManager manager;
    manager.InitForMC();
    SaveSlotRefresh(manager, true);
    SaveSlot slot;
    slot.path = path;
    slot.state = SaveSlotState::Ready;
    SaveSlots.saves.push_back(slot);
    const int row = static_cast<int>(SaveSlots.saves.size()) - 1;
    manager.LoadFromMc(row);
    std::filesystem::remove(path, error);
    SaveSlotRefresh(manager, true); // (the list as the saves folder has it: the row gone)
    if (manager.error.code != 0) {
        *why = "its document did not load (error " + std::to_string(manager.error.code) + ")";
        return false;
    }
    if (save != nullptr && GetSaveData() == save) {
        const std::int32_t fast_time = save->config.fast_time;
        save->config = own;
        save->config.fast_time = fast_time;
        LogLine("anchor: this copy's own options kept (vibration %d, message speed %d, damage off %d, caption off %d, "
                "camera normal %d); Time Speed the leader's %d\n",
                static_cast<int>(own.vibration), static_cast<int>(own.message_speed), static_cast<int>(own.damage_off),
                static_cast<int>(own.caption_off), static_cast<int>(own.rot_normal), static_cast<int>(fast_time));
    }
    // (the load above left none: its row is no autosave)
    SpotWaits(anchor.spot);
    *loop_no = anchor.loop;
    std::memcpy(static_cast<void *>(arg), anchor.arg.data(), sizeof(INIT_LOOP_ARG));
    DebugFlag = anchor.debug; // (outside the save: MainLoop clears it, the retail debug menu sets it)
    PlayTimeCount(anchor.count); // (outside the save: the title's load turns it on, a hold off and back)
    if (g_credit != nullptr) {
        *g_credit = anchor.credit; // (outside the save: LoadFromMc reset it, the leader's ticks had made it)
    }
    return true;
}

void OwnOptionsKeep() {
    const CSaveData *save = GetSaveData();
    g_options = save != nullptr ? std::optional<SV_CONFIG_OPTION>(save->config) : std::nullopt;
    if (save != nullptr && !g_own_time.held) {
        g_own_time = OwnTime{true, save->config.fast_time};
    }
}

void OwnOptionsBack() {
    CSaveData *save = GetSaveData();
    if (save != nullptr && g_options) {
        const std::int32_t fast_time = save->config.fast_time;
        save->config = *g_options;
        save->config.fast_time = fast_time;
    }
    g_options.reset();
}

void PutPad(const std::string &text) {
    std::string parts[3];
    if (!SplitPad(text, parts)) {
        return; // (PadFits checked it)
    }
    const auto [at, size] = PadInput();
    Unhex(parts[0], at, size);
    Unhex(parts[1], reinterpret_cast<unsigned char *>(&GamePad__2.key_lock), sizeof(GamePad__2.key_lock));
    Unhex(parts[2], reinterpret_cast<unsigned char *>(&GamePad__2.key_lock2), sizeof(GamePad__2.key_lock2));
}

void TakeAnchorArea(const Anchor &anchor) {
    RandSetWorldState(anchor.rand);
    PutPad(anchor.pad);
    // The scene's block: the area's LoopInit decides its music and the scripts read its maps from the leader's values, not from
    // what this copy's way here left (a lobby joiner's own New Game kept its title song: title.cpp's New Game exit).
    CScene *scene = GetMainScene();
    if (anchor.scene && scene != nullptr) {
        scene->skip_load_bgm = anchor.scene->skip_load_bgm;
        scene->skip_play_bgm = anchor.scene->skip_play_bgm;
        scene->GetActiveBgmInfo()->vol = anchor.scene->bgm_vol; // (what this copy's title left there is not the leader's: a scene with no song keeps it)
        scene->now_map_no = anchor.scene->now_map_no;
        scene->old_map_no = anchor.scene->old_map_no;
        WriteMapNumbers(anchor.maps); // (before the area's jump, which writes the save's map before from them)
    }
}

#include "anchor_bytes.ipp"

std::filesystem::path SaveFolder() {
    return SaveSlotsRoot();
}

void OwnOptionsEnded(std::optional<int> changed) {
    if (!g_own_time.held) {
        return; // (it took no leader's: its save holds its own)
    }
    g_own_time.fast_time = changed.value_or(g_own_time.fast_time);
    if (CSaveData *save = GetSaveData(); save != nullptr) {
        save->config.fast_time = g_own_time.fast_time;
    }
    LogLine("anchor: the session ended: this copy's own Time Speed %d back\n", static_cast<int>(g_own_time.fast_time));
    g_own_time = OwnTime{};
}

} // namespace coop::state

bool CoopSeamAnchorTakes() {
    return coop::state::TakingAnchor();
}

bool CoopSeamAnchorDocument(const SaveDocument *document) {
    coop::state::Taking &taking = coop::state::g_taking;
    if (!coop::state::TakingAnchor() || document == nullptr) {
        return false;
    }
    taking.text = SaveJsonWrite(*document);
    taking.took = true;
    return true;
}

void CoopSeamPlayTimeCredit(int *credit) {
    coop::state::g_credit = credit;
}

void CoopSeamKeptSpot(std::optional<AutosaveSpawn> *spot) {
    coop::state::g_spot = spot;
}
