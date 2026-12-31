// testplay.cpp: see testplay.hpp. Two copies meet through the lobby's own functions, then play a script of buttons on the session's
// frames. Each copy's play.log: "frame <n> <sum of the shared state> group=<players> <player>:<body>:<x,y,z>...", "doing <n> ..." and
// "told <n> ..." when they change, and "looks <n> <player>:<its hero>:<polygons>:<the frames of its model>...". With "fights <frame>" and
// "until <frame>" both heroes are in the story and the last player stands at one monster after the other, the others where they were, and "fight <n> lead=<player>
// <player>:<life>... heroes=<Max's record's life>,<Monica's> monster=<its place>:<life>" is written as it changes, from there to the end;
// every "shot <frame>": each copy writes its picture then, play-<frame>.png. Jep.
#include "coop/testhooks/testplay.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <SDL3/SDL_events.h>

#include "coop/core/player_types.hpp"
#include "coop/link/hello_ask.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/room.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/own_life.hpp"
#include "coop/players/loan.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/story_place.hpp"
#include "coop/players/taker.hpp"
#include "coop/state/anchor.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/view.hpp"

namespace coop::testplay {
namespace {
namespace fs = std::filesystem;

constexpr int  kFailed = 3;
constexpr auto kPatience = std::chrono::seconds(60);

struct Stand {
    long long frame = 0;
    int       player = 0;
    float     at[3]{};
};

// DC2_PLAY<copy> holds "word value" lines, DC2_PLAY_PADS<copy> an input script whose frames are the session's; the copy's number is
// its folder's name.
struct Play {
    fs::path                 folder;
    std::FILE               *log = nullptr;
    int                      seat = 1;
    int                      hero = 0;
    int                      waits = 0; // the host starts once this many others are ready
    long long                opens = 0; // the frame from which those who come late may join (0: nobody comes late)
    bool                     late = false; // it comes late
    long long                back = 0; // the host's: the frame at which a friend leaves, to come back at once (0: nobody does). Theirs: 1 as they come back
    long long                ends = 0;
    bool                     closes = false; // it ends by its window's close, as a player's does
    long long                fights = 0; // the frames it stands at a monster from and to (0: never)
    long long                until = 0;
    std::vector<long long>   shots; // the frames of its pictures
    std::vector<Stand>       stands;
    int                      monster = -1; // the one stood at
    float                    stood[kMaxPlayers][4]{}; // where each player stood before the fight
    std::string              fight;
    bool                     dies = false;   // ... or with no word, as a PC that lost its power
    bool                     rain = false;   // it rains on the first floor, where it can
    long long                cut_at = -1;    // the frame at which its line goes out,
    long long                cut_ms = 0;     // ... for this long
    bool                     lined = false;  // it plays over a line of its own (word line)
    int                      flag = -1; // the host's save flag set as it begins: the story stands past it
    bool                     unmet = false; // the host's story has not met Monica
    bool                     with_monica = false; // Monica is in the party of the host's story
    long long                tour_at = -1;  // the group's frame at which player 1 leaves for the town `tour`, everyone here
    std::string              tour;
    long long                enter_at = -1; // the group's frame at which player 1 opens the door of the house `enter`
    std::string              enter;
    long long                spot_at = -1;  // the group's frame at which player 1 asks for the town's event `spot`, as from its spot
    int                      spot = 0;
    std::vector<std::string> goes;          // where it goes, one after another, once nobody else is in the game
    long long                goes_from = 0; // ... not before this frame
    bool                     met = false;   // somebody else has been in the game
    InputScript              pads;
    std::optional<long long> shift;
    long long                written = -1;
    std::string              at; // the host's address
    std::string              doing;
    std::string              told;
    std::string              looks;
    std::string              sees;
    std::string              cast;
    std::string              eye;
    bool                     opened = false;
    bool                     hosting = false;
    bool                     read = false;
    bool                     closing = false; // its window is told to close: the game ends by itself
    std::optional<bool>      free;            // the pace this hook set last: as fast as it goes, or the game's own
    std::optional<std::chrono::steady_clock::time_point> over; // the session was found over here
};

// LOCAL, lifetime: the process. The hook's own bookkeeping, a test's copy alone.
Play g_play{};

[[noreturn]] void Fail(Play &play, const std::string &why) {
    std::fprintf(play.log, "failed: %s\n", why.c_str());
    std::fflush(play.log);
    std::printf("failed: %s\n", why.c_str());
    std::fflush(stdout);
    std::_Exit(kFailed);
}

std::string Text(const fs::path &path) {
    std::ifstream     file(path);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

Play *Playing() {
    if (!std::exchange(g_play.read, true)) {
        Play &play = g_play;
        play.folder = fs::current_path();
        const std::string copy = play.folder.filename().string();
        const char *const words_of = std::getenv(("DC2_PLAY" + copy).c_str());
        if (words_of == nullptr || *words_of == '\0') {
            return nullptr;
        }
        play.log = std::fopen((play.folder / "play.log").string().c_str(), "w");
        if (play.log == nullptr) {
            std::_Exit(kFailed);
        }
        std::istringstream words(words_of);
        for (std::string key, value; words >> key >> value;) {
            if (key == "seat") {
                play.seat = std::stoi(value);
            } else if (key == "hero") {
                play.hero = std::stoi(value);
            } else if (key == "waits_for") {
                play.waits = std::stoi(value);
            } else if (key == "opens") {
                play.opens = std::stoll(value);
            } else if (key == "late") {
                play.late = value != "0";
            } else if (key == "flag") {
                play.flag = std::stoi(value);
            } else if (key == "fights") {
                play.fights = std::stoll(value);
            } else if (key == "until") {
                play.until = std::stoll(value);
            } else if (key == "shot") {
                play.shots.push_back(std::stoll(value));
            } else if (key == "stands") { // <frame>:<player>:<x>,<y>,<z>, said to every copy alike: the player is put there
                Stand stand;
                if (std::sscanf(value.c_str(), "%lld:%d:%f,%f,%f", &stand.frame, &stand.player, &stand.at[0], &stand.at[1], &stand.at[2]) != 5) {
                    Fail(play, "no such stand: " + value);
                }
                play.stands.push_back(stand);
            } else if (key == "unmet") {
                play.unmet = value != "0";
            } else if (key == "with_monica") {
                play.with_monica = value != "0";
            } else if (key == "goes") { // town:<map's number or name> or floor:<dungeon>:<floor>
                play.goes.push_back(value);
            } else if (key == "tour") { // <frame>:<map's name>, said to every copy alike: player 1's world map closes on it
                char name[32]{};
                if (std::sscanf(value.c_str(), "%lld:%31s", &play.tour_at, name) != 2) {
                    Fail(play, "no such tour: " + value);
                }
                play.tour = name;
            } else if (key == "enter") { // <frame>:<house map's name>, said to every copy alike
                char name[32]{};
                if (std::sscanf(value.c_str(), "%lld:%31s", &play.enter_at, name) != 2) {
                    Fail(play, "no such house: " + value);
                }
                play.enter = name;
            } else if (key == "spot") { // <frame>:<event>, said to every copy alike
                if (std::sscanf(value.c_str(), "%lld:%d", &play.spot_at, &play.spot) != 2) {
                    Fail(play, "no such spot: " + value);
                }
            } else if (key == "closes") {
                play.closes = value != "0";
            } else if (key == "cut") { // <frame>:<ms>
                if (std::sscanf(value.c_str(), "%lld:%lld", &play.cut_at, &play.cut_ms) != 2) {
                    Fail(play, "no such cut: " + value);
                }
            } else if (key == "line") { // <lost of a thousand>:<ms each way>:<up to ms more>:<kbit a second>
                link::TestLine line;
                if (std::sscanf(value.c_str(), "%d:%d:%d:%d", &line.loss_mille, &line.ms, &line.jitter_ms, &line.kbit) != 4) {
                    Fail(play, "no such line: " + value);
                }
                link::LineForTest(line);
                play.lined = true;
            } else if (key == "rain") {
                play.rain = value != "0";
            } else if (key == "dies") {
                play.dies = value != "0";
            } else if (key == "back") {
                play.back = std::stoll(value);
            } else if (key == "ends") {
                play.ends = std::stoll(value);
            } else {
                Fail(play, "DC2_PLAY has an unknown word: " + key);
            }
        }
        std::string       error;
        const char *const pads = std::getenv(("DC2_PLAY_PADS" + copy).c_str());
        if (!InputScriptParse(pads != nullptr ? pads : "", play.pads, error)) {
            Fail(play, "the pads: " + error);
        }
        std::fprintf(play.log, "play: seat %d\n", play.seat);
        std::fflush(play.log);
    }
    return g_play.log != nullptr ? &g_play : nullptr;
}

// Holds the host's address once the others, or those who come late, may join, in the folder every copy's folder is in.
fs::path Door(const Play &play, bool late) {
    return play.folder.parent_path() / (late ? "late.txt" : "open.txt");
}

// There once that player has its seat, so that everybody gets the seat of their own number.
fs::path Seated(const Play &play, int seat) {
    return play.folder.parent_path() / ("seated" + std::to_string(seat) + ".txt");
}

// There once the new game of a player who comes back is about to ask to join.
fs::path Back(const Play &play) {
    return play.folder.parent_path() / "back.txt";
}

// The host has nobody before it: everybody joins its game.
bool Hosts(const Play &play) {
    return !PlayerNo::FromNumber(play.seat - 1);
}

void OpenDoor(Play &play, bool late) {
    play.opened = late || play.opens == 0;
    const fs::path path = Door(play, late), part = path.string() + ".new";
    std::ofstream(part) << play.at;
    std::error_code error;
    fs::rename(part, path, error);
}

template <class Done>
void Until(Play &play, const char *what, Done done) {
    const auto from = std::chrono::steady_clock::now();
    while (!done()) {
        if (std::chrono::steady_clock::now() - from > kPatience) {
            Fail(play, std::string("waited too long: ") + what);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

session::LobbySay Ready(const Play &play) {
    return {.profile = "Player " + std::to_string(play.seat), .new_profile = true, .hero = play.hero, .ready = true};
}

void HostGame(Play &play) {
    lobby::SetHostLoopbackChoice(true);
    lobby::HostStart(false);
    lobby::RoomOpenHost(Ready(play).profile, {}, loan::MonicaMet());
    lobby::SetMine(Ready(play));
    Until(play, "the host's game to open", [&] {
        link::HostListenFrame();
        if (!lobby::Host().why_not.empty()) {
            Fail(play, "the host cannot listen: " + lobby::Host().why_not);
        }
        if (play.at.empty() && !lobby::Host().at.empty()) {
            play.at = lobby::Host().at;
            OpenDoor(play, false);
        }
        int ready = 0;
        for (const session::LobbySeat &seat : lobby::Room().room.seats) {
            ready += seat.state == session::SeatState::kReady ? 1 : 0;
        }
        if (ready > 0 && !lobby::Room().mine.ready) { // (a Monica its story has not met: refused while it was alone)
            lobby::SetMine(Ready(play));
        }
        if (!play.at.empty() && ready > play.waits && !lobby::Room().room.start) {
            lobby::RoomStart();
        }
        return link::Linked();
    });
}

// The pads' script put on this copy's own frames, where the session's frame `next` is its frame + 1.
void PutPads(Play &play, int frame, long long next) {
    const long long shift = frame + 1 - next;
    if (play.shift == shift) {
        return;
    }
    play.shift = shift;
    InputScript script = play.pads;
    for (InputScriptStep &step : script.steps) {
        step.frame = std::max<long long>(0, step.frame + shift);
    }
    InputScriptInstall(std::move(script));
}

void WriteFrame(Play &play, long long frame, std::uint64_t total) {
    std::string group, line;
    for (PlayerNo player : AllPlayers()) {
        group += link::InGroup(player) ? std::to_string(player.number()) : "";
        const CActionChara *const body = roster::In(player) ? BodyOf(player) : nullptr;
        if (body != nullptr) {
            float at[4]{};
            const_cast<CActionChara *>(body)->GetPosition(at);
            char text[96];
            std::snprintf(text, sizeof text, " %d:%d:%.1f,%.1f,%.1f", player.number(), BodyChrOf(player), at[0], at[1], at[2]);
            line += text;
        }
    }
    std::fprintf(play.log, "frame %lld %016llx group=%s%s\n", frame, static_cast<unsigned long long>(total), group.c_str(), line.c_str());
}

// Who each player is in the session, and the model that is loaded for it: the frames' names and the polygons are the model file's own, so they
// say who is to be seen whatever our tables say.
void Names(const mgCFrame *frame, std::string &names) {
    for (; frame != nullptr && names.size() < 400; frame = frame->brother) {
        names += frame->name != nullptr ? std::string(names.empty() ? "" : ",") + frame->name : "";
        Names(frame->child, names);
    }
}
void WriteLooks(Play &play, long long frame) {
    std::string looks;
    for (PlayerNo player : AllPlayers()) {
        const std::optional<Character> hero = roster::CharacterOf(player);
        const CActionChara *const      body = hero ? BodyOf(player) : nullptr;
        if (body != nullptr) {
            std::string names;
            Names(body->CObjectFrame::frame, names);
            std::ranges::replace(names, ' ', '_');
            looks += " " + std::to_string(player.number()) + ":" + std::to_string(hero->number()) + ":" + std::to_string(body->poly_num) + ":" + names;
        }
    }
    if (play.looks != looks) {
        play.looks = looks;
        std::fprintf(play.log, "looks %lld%s\n", frame, looks.c_str());
    }
}

CActiveMonster *Alive(int place) {
    CActiveMonster *const monster = place >= 0 ? ActiveMonster->GetActiveMonster(place) : nullptr;
    return monster != nullptr && monster->state == ACTIVE_MONSTER_LIVE ? monster : nullptr;
}

// Every kStands frames from the fight on everybody is whole again, and in it the last player is put within reach of a monster and turned to it, the others left where they are
// (of each on the floor in turn: some take no harm from it; none of a badge's own family, which talks to it: monster.cpp CheckMonsterTolk); at its end all are back where they stood:
// the same on every copy, between two steps. What it does there is its pad's, what the monster does the game's.
void StandAtMonster(Play &play, long long frame) {
    constexpr long long kStands = 30, kStays = 2 * kStands; // (at each monster)
    if (frame == play.fights) {
        DebugFlag = 0; // (a jump leaves the game's debug mode on, whose menu takes R3)
        for (const int person : {USER_CHARA_MAX, USER_CHARA_MONICA}) { // (nor has the story Monica after a jump: nobody could change to her)
            GetUserDataMan()->JoinPartyMember(person);
            GetUserDataMan()->EnableCharaChange(person);
        }
        for (PlayerNo player : AllPlayers()) {
            if (CActionChara *const body = roster::In(player) ? BodyOf(player) : nullptr) {
                body->GetPosition(play.stood[player.row()]);
            }
        }
        std::string all;
        for (int place = 0; place < MONSTER_ACTIVE_MAX; ++place) {
            if (const CActiveMonster *const monster = Alive(place)) {
                all += " " + std::to_string(place) + ":" + std::to_string(monster->monster_id) + ":" + std::to_string(monster->tbl->user_mons_id) + ":" + std::to_string(monster->life);
            }
        }
        std::fprintf(play.log, "monsters %lld%s\n", frame, all.c_str()); // (place:kind:family:life)
    }
    if (frame < play.fights || (frame - play.fights) % kStands != 0) {
        return;
    }
    for (PlayerNo player : AllPlayers()) { // (one who falls changes no more: how it is hurt between two of these is what is read)
        if (const std::optional<int> record = roster::In(player) ? life::RecordOf(player) : std::nullopt) {
            COMMON_GAGE *const own = life::OwnOf(player);
            (own != nullptr ? *own : GetUserDataMan()->chara_data[*record].hp).SetFillRate(1.0f);
        }
    }
    if (frame == play.until) {
        for (PlayerNo player : AllPlayers()) {
            if (CActionChara *const body = roster::In(player) ? BodyOf(player) : nullptr) {
                body->SetPosition(play.stood[player.row()][0], play.stood[player.row()][1], play.stood[player.row()][2]);
            }
        }
    }
    if (frame >= play.until) {
        return;
    }
    CActionChara *last = nullptr;
    int           family = -1;
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<Character> who = roster::CharacterOf(player); who && roster::In(player) && BodyOf(player) != nullptr) {
            last = BodyOf(player);
            const BASE_MONSTER_TBL *const own = who->Person() ? nullptr : GetMonsterBaseInfo(GetUserDataMan()->monster_box.GetMonsterBajjiData(who->number() - Character::kHeroes + 1)->monster_id);
            family = own != nullptr ? own->user_mons_id : -1;
        }
    }
    if (last == nullptr) {
        return;
    }
    float at[4]{}, to[4]{};
    last->GetPosition(at);
    std::vector<int> places;
    for (int place = 0; place < MONSTER_ACTIVE_MAX; ++place) {
        if (const CActiveMonster *const monster = Alive(place); monster != nullptr && (family == -1 || monster->tbl->user_mons_id != family)) {
            places.push_back(place);
        }
    }
    play.monster = places.empty() ? -1 : places[static_cast<std::size_t>((frame - play.fights) / kStays) % places.size()];
    CActiveMonster *const monster = Alive(play.monster);
    if (monster == nullptr) {
        return;
    }
    monster->GetPosition(to);
    const float best = std::hypot(to[0] - at[0], to[2] - at[2]);
    const float dx = best > 0.01f ? (at[0] - to[0]) / best : 1.0f, dz = best > 0.01f ? (at[2] - to[2]) / best : 0.0f;
    last->SetPosition(to[0] + dx * 14.0f, to[1], to[2] + dz * 14.0f);
    last->SetRotation(0.0f, std::atan2(-dx, -dz), 0.0f);
}

void WriteFight(Play &play, long long frame) {
    CUserDataManager *const user = GetUserDataMan();
    if (play.fights == 0 || frame < play.fights || user == nullptr) {
        return;
    }
    const auto               life = [](const COMMON_GAGE &gage) { return std::to_string(static_cast<int>(gage.now)); };
    const std::optional<PlayerNo> leads = ResidentPlayer();
    std::string              fight = " lead=" + std::to_string(leads ? leads->number() : 0);
    for (PlayerNo player : AllPlayers()) {
        const std::optional<int>  record = roster::In(player) ? life::RecordOf(player) : std::nullopt;
        const COMMON_GAGE *const own = roster::In(player) ? life::OwnOf(player) : nullptr;
        if (own != nullptr || record) {
            fight += " " + std::to_string(player.number()) + ":" + life(own != nullptr ? *own : user->chara_data[*record].hp);
        }
    }
    fight += " heroes=" + life(user->chara_data[USER_CHARA_MAX].hp) + "," + life(user->chara_data[USER_CHARA_MONICA].hp);
    if (const CActiveMonster *const monster = Alive(play.monster)) {
        fight += " monster=" + std::to_string(play.monster) + ":" + std::to_string(monster->life);
    }
    if (std::exchange(play.fight, fight) != fight) {
        std::fprintf(play.log, "fight %lld%s\n", frame, fight.c_str());
    }
}

void Shot(Play &play, long long frame) {
    if (std::ranges::find(play.shots, frame) == play.shots.end()) {
        return;
    }
    std::vector<std::uint8_t> pixels;
    std::uint32_t             width = 0, height = 0;
    const bool                ok = (gfx::ReadbackTexture(gfx::kPreviousFrame, pixels, width, height) || gfx::ReadbackFrame(pixels, width, height)) &&
                    gfx::WritePng(play.folder / ("play-" + std::to_string(frame) + ".png"), pixels.data(), width, height);
    std::fprintf(play.log, "shot %lld %d\n", frame, ok ? 1 : 0);
}

// Who is drawn while a scene is shown: "cast <n>", then p<player> or the scene's own slot with the names its model begins with.
void WriteCast(Play &play, long long frame) {
    std::string   cast;
    CScene *const scene = SceneShown() ? GetMainScene() : nullptr;
    const auto    add = [&cast](const std::string &who, const mgCFrame *model) {
        std::string names;
        Names(model, names);
        std::ranges::replace(names, ' ', '_');
        cast += " " + who + ":" + names.substr(0, 160);
    };
    for (PlayerNo player : AllPlayers()) {
        const CActionChara *const body = scene != nullptr && roster::In(player) ? BodyOf(player) : nullptr;
        if (body != nullptr && BodyShown(player) && !AsideInScene(player)) {
            add("p" + std::to_string(player.number()), body->CObjectFrame::frame);
        }
    }
    for (int slot = 8; scene != nullptr && slot < 64; ++slot) { // (its own characters; the players' other entries are past them)
        const CCharacter2 *const body = scene->CheckDrawChara(slot) != 0 ? scene->GetCharacter(slot) : nullptr;
        if (body != nullptr) {
            add(std::to_string(slot), body->CObjectFrame::frame);
        }
    }
    if (play.cast != cast) {
        play.cast = cast;
        std::fprintf(play.log, "cast %lld%s\n", frame, cast.c_str());
    }
}

// Where this copy's picture of a scene that everyone sees is taken from: "eye <n> <x> <y> <z>", as it changes.
void WriteEye(Play &play, long long frame) {
    CScene *const    scene = SceneShown() ? GetMainScene() : nullptr;
    mgCCamera *const camera = scene != nullptr ? scene->GetCamera(scene->active_camera) : nullptr;
    if (camera == nullptr) {
        return;
    }
    float at[4]{};
    camera->GetPos(at);
    char eye[80];
    std::snprintf(eye, sizeof eye, "%.1f %.1f %.1f", static_cast<double>(at[0]), static_cast<double>(at[1]), static_cast<double>(at[2]));
    if (std::exchange(play.eye, eye) != eye) {
        std::fprintf(play.log, "eye %lld %s\n", frame, eye);
    }
}

// What only this copy's own player does and is told: its menu, the place it is in, and the notice on its screen.
void WriteDoing(Play &play, PlayerNo me, long long frame) {
    const std::optional<PlayerPlace> at = WhereIs(me);
    const std::string doing = std::string("menu=") + (OwnRow(me).menu.open ? "1" : "0") + " map=" + std::to_string(at ? at->map_no : -1) +
                              " inside=" + (InInterior() != 0 ? "1" : "0") + " event=" + std::to_string(EventRuns() ? EventNumberNow() : -1) +
                              " scene=" + (SceneShown() ? "1" : "0"); // (event: a player's; scene: everyone's too)
    if (play.doing != doing) {
        play.doing = doing;
        std::fprintf(play.log, "doing %lld %s\n", frame, doing.c_str());
    }
    std::string told;
    for (PlayerNo player : AllPlayers()) {
        if (const std::optional<RowNotice> row = RowNoticeOf(player)) {
            told += " " + std::to_string(player.number()) + ": " + row->words;
        }
    }
    if (play.told != told) {
        play.told = told;
        std::fprintf(play.log, "told %lld%s\n", frame, told.c_str());
    }
}
// What the town's last draw put over and on the players: "sees <n> marks=<whose mark> near=<player>:<how near this copy's camera their body fades>".
void WriteSees(Play &play, long long frame) {
    std::string marks, near;
    for (PlayerNo player : AllPlayers()) {
        const CActionChara *const body = CurrentPlace() == Place::kTown && roster::In(player) ? BodyOf(player) : nullptr;
        if (body != nullptr) {
            marks += (TownMarksDrawn() & (1u << player.row())) != 0 ? std::to_string(player.number()) : "";
            near += (near.empty() ? "" : ",") + std::to_string(player.number()) + ":" + std::to_string(static_cast<int>(body->near_dist));
        }
    }
    const std::string sees = "marks=" + marks + " near=" + near;
    if (std::exchange(play.sees, sees) != sees) {
        std::fprintf(play.log, "sees %lld %s\n", frame, sees.c_str());
    }
}

int MapNamed(Play &play, std::string name) {
    const bool number = name.find_first_not_of("0123456789") == std::string::npos;
    const int  map = number ? std::stoi(name) : SearchMapNo(name.data());
    if (map < 0) {
        Fail(play, "no map is named " + name);
    }
    return map;
}
PlaceAhead PlaceNamed(Play &play, const std::string &place) {
    int stage = 0, floor = 0;
    if (std::sscanf(place.c_str(), "floor:%d:%d", &stage, &floor) == 2) {
        return {.kind = PlaceAhead::Kind::kFloor, .stage = stage, .floor = floor};
    }
    if (!place.starts_with("town:") || place.size() < 6) {
        Fail(play, "no such place: " + place);
    }
    return {.map = MapNamed(play, place.substr(5))};
}
// Player 1 closes its world map on a town with everyone here, on every copy at that frame of the group's.
void Tour(Play &play, long long frame) {
    if (play.tour_at < 0 || frame < play.tour_at) {
        return;
    }
    play.tour_at = -1;
    link::TakenForTest(); // (they stand there as its first event runs, as in play)
    const bool goes = LeaveByMenu(*PlayerNo::FromNumber(1), LOOP_EDIT, MapNamed(play, play.tour), 0);
    std::fprintf(play.log, "tour %lld %s\n", frame, goes ? "goes" : "asks");
}
// Player 1 opens a house's door with everyone here, as by its press.
void EnterHouse(Play &play, long long frame) {
    if (play.enter_at < 0 || frame < play.enter_at) {
        return;
    }
    play.enter_at = -1;
    if (const std::string why = OpenDoorOf(*PlayerNo::FromNumber(1), play.enter); !why.empty()) {
        Fail(play, play.enter + ": " + why);
    }
    std::fprintf(play.log, "enter %lld\n", frame);
}
// Player 1 stands on a spot of the town with everyone here: its event is asked for as the walk asks (CScene::RunEvent), so the next step begins it.
void StandOnSpot(Play &play, long long frame) {
    CScene *const scene = GetMainScene();
    if (play.spot_at < 0 || frame < play.spot_at || scene == nullptr) {
        return;
    }
    play.spot_at = -1;
    TownAsksFor(*PlayerNo::FromNumber(1));
    scene->event_no = play.spot;
    scene->event_run = 1;
    std::fprintf(play.log, "spot %lld\n", frame);
}
// Left alone in the game by those who were in it, it goes on to the next of its places by the way out a call gives, two seconds after it came to the last.
void GoOn(Play &play, PlayerNo me, long long frame) {
    bool alone = roster::In(me);
    for (PlayerNo player : AllPlayers()) {
        alone = alone && (player == me || !roster::In(player));
    }
    play.met = play.met || (roster::In(me) && !alone); // (alone before the first friend is in is not left alone)
    if (!alone || !play.met || play.goes.empty() || EventRuns() || SceneShown() || !WorldInField()) {
        play.goes_from = frame + 120;
        return;
    }
    if (frame >= play.goes_from && LeaveFor(me, PlaceNamed(play, play.goes.front()))) {
        std::fprintf(play.log, "goes %lld\n", frame);
        play.goes.erase(play.goes.begin());
        play.goes_from = frame + 120;
    }
}
// The session is over on this copy, not by its own end: what its player reads, and that it comes to its title, where the copy ends.
void AfterSession(Play &play) {
    ClockSetUnbounded(false);
    if (!play.over) {
        play.over = std::chrono::steady_clock::now();
        std::fprintf(play.log, "over\n");
    }
    const std::string told = NoticesShown().player ? "" : NoticesShown().text;
    if (play.told != told) {
        play.told = told;
        std::fprintf(play.log, "told over %s\n", told.c_str());
    }
    if (PortLoopNo == LOOP_TITLE) {
        std::fprintf(play.log, "title\n");
        std::fclose(play.log);
        std::exit(0);
    }
    if (std::chrono::steady_clock::now() - *play.over > kPatience) {
        Fail(play, "the session is over and the title never came");
    }
}
} // namespace

bool Start(int *loop_no, INIT_LOOP_ARG *arg) {
    Play *const play = Playing();
    if (play != nullptr && play->rain) {
        link::RainForTest();
    }
    if (play == nullptr || Hosts(*play)) {
        return false;
    }
    std::string at;
    Until(*play, "the game to join", [&] {
        at = Text(Door(*play, play->late));
        return !at.empty() && fs::exists(Seated(*play, play->seat - 1));
    });
    if (play->back > 0) {
        std::error_code error; // (the same player: its number is kept in its folder, lobby join.cpp OwnWho)
        fs::copy_file(play->folder.parent_path() / std::to_string(play->seat) / "coop_join.json", play->folder / "coop_join.json", fs::copy_options::overwrite_existing, error);
        if (error) {
            Fail(*play, "the number of the player who comes back is not there: " + error.message());
        }
        std::ofstream(Back(*play)) << at;
    }
    lobby::AskJoin(session::JoinBy::kAddress, at, false);
    Until(*play, "a seat in the host's game", [&] {
        link::JoinAskFrame();
        link::JoinerTalkFrame();
        const lobby::JoinStage stage = lobby::Join().stage;
        if (stage != lobby::JoinStage::kAsking && stage != lobby::JoinStage::kSame) {
            Fail(*play, "could not join: " + lobby::Join().words);
        }
        if (lobby::Room().role == lobby::RoomRole::kJoiner && !lobby::Room().mine.ready) {
            lobby::SetMine(Ready(*play));
            std::ofstream(Seated(*play, play->seat)) << at;
        }
        return link::Arriving();
    });
    if (!link::TakeOffer(loop_no, arg)) {
        Fail(*play, "the host's game did not load");
    }
    play->opened = true;
    return true;
}

void AreaStart(int loop_no) {
    Play *const play = Playing();
    if (play == nullptr || !Hosts(*play) || play->hosting || !state::AreaMode(loop_no)) {
        return;
    }
    play->hosting = true;
    if (play->flag >= 0) {
        GetSaveData()->SetBitFlag(play->flag, 1);
    }
    if (play->unmet) {
        const int monica = HeroId(HeroId::Kind::Monica).chr_no();
        GetSaveData()->game_progress = 1;
        GetUserDataMan()->LeavePartyMember(monica);
        GetUserDataMan()->DisableCharaChange(monica);
        GetUserDataMan()->SetActiveChrNo(HeroId(HeroId::Kind::Max).chr_no());
    }
    if (play->with_monica) {
        const int monica = HeroId(HeroId::Kind::Monica).chr_no();
        GetUserDataMan()->JoinPartyMember(monica);
        GetUserDataMan()->EnableCharaChange(monica);
    }
    std::ofstream(Seated(*play, play->seat)) << "hosts"; // (before it opens: the next player waits for this)
    HostGame(*play);
}

void FrameEnd(int frame) {
    Play *const play = Playing();
    if (play == nullptr || play->closing) {
        return;
    }
    const link::Now now = link::Status();
    if (!now.linked) {
        if (play->written >= 0) {
            AfterSession(*play);
        }
        return;
    }
    // The friend is gone and their new game is starting. How long a program takes to start is the PC's, and no part of the game played: it took 11 s
    // beside a compile, 333 of the frames meant for the two of them. So this game stands until the new one is at the door.
    if (play->back > 0 && !now.all_with && now.next > play->back) {
        Until(*play, "the friend's new game", [&] { return fs::exists(Back(*play)); });
        play->back = 0;
        play->free.reset(); // (the clock's beat starts anew: none of the frames stood through are made up for)
    }
    // As fast as it goes, but at the game's own pace while a player is on the way in or in another place. Set as it changes and never each frame:
    // setting it starts the clock's beat anew (platform clock.cpp Anchor), so the wait after a frame's work was as long as if there had been none.
    // Over a line always at the game's own: the group's rules count the way there in frames of the game's length, and with shorter ones a friend's input
    // is never in time (coop-far-leader: a friend who came back was put out again and again, by the test alone).
    const bool free = !play->opened || (now.all_with && !play->lined);
    if (!PacedBehind() && play->free != free) { // (behind: the link's catch-up has the clock)
        play->free = free;
        ClockSetUnbounded(free);
    }
    PutPads(*play, frame, now.next);
    if (!now.ran || *now.ran == play->written) {
        return;
    }
    play->written = *now.ran;
    WriteFrame(*play, *now.ran, now.total);
    WriteLooks(*play, *now.ran);
    WriteSees(*play, *now.ran);
    WriteFight(*play, *now.ran);
    Shot(*play, *now.ran);
    for (const Stand &stand : play->stands) {
        const std::optional<PlayerNo> player = PlayerNo::FromNumber(stand.player);
        CActionChara *const           body = player && stand.frame == *now.ran ? BodyOf(*player) : nullptr;
        if (body != nullptr) {
            body->SetPosition(stand.at[0], stand.at[1], stand.at[2]);
        }
    }
    if (play->fights > 0) {
        StandAtMonster(*play, *now.ran);
    }
    if (const std::optional<PlayerNo> me = PlayerNo::FromNumber(play->seat)) {
        WriteDoing(*play, *me, *now.ran);
        WriteCast(*play, *now.ran);
        WriteEye(*play, *now.ran);
        GoOn(*play, *me, *now.ran);
        Tour(*play, *now.ran);
        EnterHouse(*play, *now.ran);
        StandOnSpot(*play, *now.ran);
    }
    if (play->cut_at >= 0 && *now.ran >= play->cut_at) {
        play->cut_at = -1;
        link::CutForTest(play->cut_ms, false);
        std::fprintf(play->log, "cut %lld\n", *now.ran);
    }
    if (!play->opened && !play->at.empty() && *now.ran >= play->opens) {
        OpenDoor(*play, true);
    }
    if (*now.ran >= play->ends) {
        std::fclose(play->log);
        if (play->dies) {
            std::_Exit(0);
        }
        if (play->closes) {
            play->closing = true;
            SDL_Event close{};
            close.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&close);
            return;
        }
        link::Close("the game was played to its end", true); // (said as left: the others play theirs to the end)
        std::exit(0);
    }
}
} // namespace coop::testplay
