// event_loads.cpp: see event_loads.hpp. Jep, 2026-12-23.
#include "coop/players/event_loads.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/players/course_loads.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/players.hpp"
#include "coop/players/taker.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/own_textures.hpp"
#include "coop/state/own_words.hpp"

namespace coop {
namespace {

constexpr int kMostLoads = 16; // of one event (a clown's chest: eight)
constexpr int kFirstStack = 5, kLastStack = 8; // the scene's stacks an event's things go in

struct EventLoads {
    int       count = 0; // past kMostLoads: too many to tell, or one that does not fit its words: none is told
    int       asked = 0; // the files it has asked for in the background (they lie in its own queue: event_slot.hpp WithEventReads)
    EventLoad list[kMostLoads];
};
// SHARED, lifetime: floor. By the player's row: what its running event has loaded. sum: none: each is a file a script every copy runs names.
EventLoads g_event_loads[kMaxPlayers];

static_assert(std::is_trivially_copyable_v<EventLoad>);

template <std::size_t N> bool Fits(char (&to)[N], const char *from) {
    const std::string_view text = from != nullptr ? std::string_view(from) : std::string_view();
    if (text.empty() || text.size() >= N) {
        return false;
    }
    std::memcpy(to, text.data(), text.size());
    to[text.size()] = 0;
    return true;
}

// A file of the game's data by its name, and a place an event's character may have.
bool Sound(const EventLoad &load) {
    const auto ended = [](const auto &text) { return text[0] != 0 && std::memchr(text, 0, sizeof text) != nullptr; };
    const bool own = EventCharacter(load.chara) && load.stack >= kFirstStack && load.stack <= kLastStack && PlayerNo::FromNumber(load.player);
    if (!ended(load.path) || !ended(load.name) || (!own && load.player != kNoPlayers)) { // (a course's: CourseLoadsSound)
        return false;
    }
    const std::string_view path(load.path);
    return !path.starts_with('/') && !path.contains('\\') && !path.contains(':') && !path.contains("..");
}

void LetGo(const std::vector<EventLoad> &loads) {
    for (const EventLoad &load : loads) {
        DropEventCharacter(load.chara);
    }
}

// What a load counts on from: the numbers of its event's memory and of its stack, and the pool's free slots as each character is entered.
struct Stood {
    state::ArenaCounts                     memory, counts;
    std::vector<std::vector<mgCTexture *>> pools;
    const state::GiverArenas              *giver = nullptr; // whose those are, as a load counts on from them
};

// One event's, with its room in the scene (WithEventRoom).
bool LoadOnce(PlayerNo player, const std::vector<EventLoad> &loads, const Stood *from, Stood &stood) {
    CScene *const          scene = DngMainScene;
    const int              stack = loads.front().stack;
    const mgCMemory *const memory = EventRoomArenas(player).front();
    LetGo(loads);
    if (from != nullptr) {
        state::CountFrom(memory, from->memory);
        state::CountFrom(scene->GetStack(stack), from->counts);
    }
    stood = {state::CountsOf(memory), state::CountsOf(scene->GetStack(stack)), {}};
    if (!EventRoomAnew(player)) {
        return false;
    }
    scene->AssignStack(stack); // (as the event's script does before its first load)
    scene->ClearStack(stack);
    CScene *const events = std::exchange(EventScene, scene);
    bool          all = true;
    for (std::size_t i = 0; i < loads.size(); ++i) {
        if (from != nullptr) {
            state::OrderPool(from->pools[i], from->giver->textures());
        }
        stood.pools.push_back(state::PoolOrder());
        EventLoad  load = loads[i];
        const auto file = dc2::event::ReadFile(std::string("/") + load.path); // (from the data's root: this copy's own directory now is no matter)
        auto      *pack = reinterpret_cast<u32 *>(file.Bytes().data());
        char      *name[] = {load.name};
        all = pack != nullptr && _LOAD_CHARA_sub(load.stack, name, load.chara, pack, load.mode) > 0 && all;
    }
    EventScene = events;
    return all;
}

std::string Unlike(PlayerNo player, const std::vector<EventLoad> &loads, const state::GiverArenas &giver) {
    std::string out = giver.Unlike(EventRoomArenas(player).front());
    out += giver.Unlike(DngMainScene->GetStack(loads.front().stack));
    for (const EventLoad &load : loads) {
        if (const std::string what = state::TexturesUnlike(DngMainScene->GetCharaTexb(load.chara), giver.textures()); !what.empty()) {
            out += (out.empty() ? "" : "; ") + what;
        }
    }
    return out;
}

std::vector<EventLoad> Of(int number, const std::vector<EventLoad> &loads) {
    std::vector<EventLoad> its;
    std::ranges::copy_if(loads, std::back_inserter(its), [&](const EventLoad &load) { return load.player == number; });
    return its;
}

std::vector<EventLoad> Of(PlayerNo player, const std::vector<EventLoad> &loads) {
    return Of(player.number(), loads);
}

void LoadAsGiver(PlayerNo player, const std::vector<EventLoad> &loads, const state::GiverArenas &giver) {
    if (std::ranges::any_of(loads, [&](const EventLoad &load) { return load.stack != loads.front().stack; })) {
        LogLine("players: player %d's own event's %d characters are not loaded as the giver's: they lie in several stacks", player.number(), static_cast<int>(loads.size()));
        return;
    }
    const auto  began = std::chrono::steady_clock::now();
    const void *memory = EventRoomArenas(player).front(), *stack = DngMainScene->GetStack(loads.front().stack);
    Stood       stood, again;
    bool        loaded = LoadOnce(player, loads, nullptr, stood);
    std::string unlike = loaded ? Unlike(player, loads, giver) : std::string();
    if (loaded && !unlike.empty()) {
        const std::optional<state::ArenaCounts> room = state::CountsToLoadFrom(stood.memory, giver.AheadOf(memory)), from = state::CountsToLoadFrom(stood.counts, giver.AheadOf(stack));
        if (room && from) {
            stood.memory = *room;
            stood.counts = *from;
            for (std::size_t i = 0; i < loads.size(); ++i) {
                stood.pools[i] = state::OrderAsGiver(stood.pools[i], DngMainScene->GetCharaTexb(loads[i].chara), giver.textures());
            }
            stood.giver = &giver;
            loaded = LoadOnce(player, loads, &stood, again);
            unlike = loaded ? Unlike(player, loads, giver) : std::string();
        }
    }
    LogLine("players: an own event's %d characters loaded as the giver's in %.0f ms: %s", static_cast<int>(loads.size()),
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), !loaded ? "one has no file here" : unlike.empty() ? "alike" : unlike.c_str());
}

} // namespace

void ResetEventLoads(PlayerNo player) {
    g_event_loads[player.row()] = EventLoads{};
}

void NoteEventFileAsked() {
    if (const std::optional<PlayerNo> player = EventScriptOf()) {
        ++g_event_loads[player->row()].asked;
    } else {
        NoteSceneFileAsked();
    }
}

bool EventReadsUnderWay() {
    bool       reads = false;
    const auto look = [&reads] {
        for (int i = 0; i < BG_READ_MAX; ++i) { // (looked at, never polled: the game's poll moves a read on, on this copy alone)
            const dc2::io::FileRead read = dc2::io::FindBackgroundRead(i);
            reads = reads || (read && !read.Done());
        }
    };
    if (SceneFilesAsked() && SceneRuns() && !OwnEventsAlone()) { // (one cut off in it is offered a state in it: link StateMayFit)
        look();
    }
    for (PlayerNo player : AllPlayers()) {
        if (HasEvent(player) && g_event_loads[player.row()].asked > 0) {
            WithEventReads(player, look); // (each event reads through a queue of its own)
        }
    }
    return reads;
}

std::vector<unsigned char> EventLoadsNow() {
    const std::vector<EventLoad> course = CourseLoadsNow();
    const auto *const            first = reinterpret_cast<const unsigned char *>(course.data());
    std::vector<unsigned char>   bytes(first, first + course.size() * sizeof(EventLoad));
    for (PlayerNo player : AllPlayers()) {
        const EventLoads &loads = g_event_loads[player.row()];
        if (HasEvent(player) && loads.count <= kMostLoads) {
            const auto *const at = reinterpret_cast<const unsigned char *>(loads.list);
            bytes.insert(bytes.end(), at, at + static_cast<std::size_t>(loads.count) * sizeof(EventLoad));
        }
    }
    return bytes;
}

std::optional<std::vector<EventLoad>> EventLoadsOf(const unsigned char *bytes, std::size_t size) {
    if (size % sizeof(EventLoad) != 0 || size > sizeof(EventLoad) * kMostLoads * (kMaxPlayers + 1)) {
        return std::nullopt;
    }
    std::vector<EventLoad> loads(size / sizeof(EventLoad));
    if (size > 0) {
        std::memcpy(loads.data(), bytes, size);
    }
    return std::ranges::all_of(loads, Sound) && CourseLoadsSound(Of(kNoPlayers, loads)) ? std::optional(std::move(loads)) : std::nullopt;
}

std::vector<EventLoad> EventLoadsDue(std::vector<EventLoad> loads, const state::GiverArenas &giver) {
    if (const std::vector<EventLoad> course = Of(kNoPlayers, loads); !course.empty() && CurrentPlace() == Place::kDungeon && CourseAlike(course, giver)) {
        std::erase_if(loads, [](const EventLoad &load) { return load.player == kNoPlayers; });
    }
    return loads;
}

void LoadEventsAsGiver(const std::vector<EventLoad> &loads, const state::GiverArenas &giver) {
    if (loads.empty()) {
        return;
    }
    if (DngMainScene == nullptr || PortLoopNo != LOOP_DUNGEON || SceneRuns()) {
        LogLine("players: an event's %d characters are not loaded as the giver's: an event runs here", static_cast<int>(loads.size()));
        return;
    }
    if (const std::vector<EventLoad> course = Of(kNoPlayers, loads); !course.empty()) { // (first: the own events' rooms lie behind its memory)
        LoadCourseAsGiver(course, giver);
    }
    for (PlayerNo player : AllPlayers()) {
        if (const std::vector<EventLoad> its = Of(player, loads); !its.empty()) {
            WithEventRoom(player, false, [&] { LoadAsGiver(player, its, giver); });
        }
    }
}

void EventLoadsOver(const std::vector<EventLoad> &loads) {
    if (DngMainScene == nullptr || PortLoopNo != LOOP_DUNGEON) {
        return;
    }
    if (!Of(kNoPlayers, loads).empty()) {
        CourseLoadsOver();
    }
    for (PlayerNo player : AllPlayers()) {
        if (const std::vector<EventLoad> its = Of(player, loads); !its.empty() && !HasEvent(player)) { // (else its event here has put its own there since)
            WithEventRoom(player, true, [&] { LetGo(its); });
            ResetEventSlot(player);
        }
    }
}

std::vector<const mgCMemory *> EventLoadArenas(const std::vector<EventLoad> &loads) {
    std::vector<const mgCMemory *> arenas = Of(kNoPlayers, loads).empty() ? std::vector<const mgCMemory *>{} : CourseArenas();
    for (PlayerNo player : AllPlayers()) {
        if (!Of(player, loads).empty()) {
            const std::vector<const mgCMemory *> room = EventRoomArenas(player);
            arenas.insert(arenas.end(), room.begin(), room.end());
        }
    }
    return arenas;
}

} // namespace coop

// _LOAD_CHARA and _LOAD_ITEM (event_func.cpp), before the load: an event's script loads this character. Noted from the data's root: a circle's
// script sets a directory, names its ring and coin in it and sets it back in one tick, and who comes has no such directory.
void CoopSeamEventCharaAsked(int stack_no, const char *path, const char *name, int chara_no, int mode) {
    const std::optional<coop::PlayerNo> player = coop::EventScriptOf();
    if (coop::NoteCourseModel(stack_no, path, name, chara_no) || !player) {
        return;
    }
    if (coop::CurrentPlace() == coop::Place::kTown) { // (a train that leaves, the ticket gate: they take the town's one event memory and its places)
        coop::TalkToPlace(*player);
        return;
    }
    const std::string_view named = path != nullptr ? path : "";
    const std::string      whole = named.starts_with('/') ? std::string(named.substr(1)) : named.empty() ? std::string() : GetCurrentDir() + std::string(named);
    coop::EventLoads      &loads = coop::g_event_loads[player->row()];
    coop::EventLoad        load{.stack = stack_no, .chara = chara_no, .mode = mode, .player = player->number()};
    if (loads.count >= coop::kMostLoads || !coop::Fits(load.path, whole.c_str()) || !coop::Fits(load.name, name)) {
        loads.count = coop::kMostLoads + 1;
        return;
    }
    loads.list[loads.count++] = load;
}
