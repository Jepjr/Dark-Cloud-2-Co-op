// testplay.cpp: see testplay.hpp. Two copies meet through the lobby's own functions, then play a script of buttons on the session's
// frames. Each copy's play.log: "frame <n> <sum of the shared state> group=<players> <player>:<body>:<x,y,z>...". Jep.
#include "coop/testhooks/testplay.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

#include "coop/core/player_types.hpp"
#include "coop/link/hello_ask.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/room.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/state/anchor.hpp"
#include "coop/testhooks/game_api.hpp"

namespace coop::testplay {
namespace {
namespace fs = std::filesystem;

constexpr int  kFailed = 3;
constexpr auto kPatience = std::chrono::seconds(60);

// DC2_PLAY<copy> holds "word value" lines, DC2_PLAY_PADS<copy> an input script whose frames are the session's; the copy's number is
// its folder's name.
struct Play {
    fs::path                 folder;
    std::FILE               *log = nullptr;
    int                      seat = 1;
    bool                     hosts = false; // its game is the one the others join
    int                      hero = 0;
    int                      waits = 0; // the host starts once this many others are ready
    long long                opens = 0; // the frame from which the others may join (0: from the start)
    long long                ends = 0;
    InputScript              pads;
    std::optional<long long> shift;
    long long                written = -1;
    std::string              at; // the host's address
    std::string              doing;
    bool                     opened = false;
    bool                     hosting = false;
    bool                     read = false;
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
            } else if (key == "hosts") {
                play.hosts = value == "1";
            } else if (key == "hero") {
                play.hero = std::stoi(value);
            } else if (key == "waits_for") {
                play.waits = std::stoi(value);
            } else if (key == "opens") {
                play.opens = std::stoll(value);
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

// Holds the host's address once the others may join, in the folder every copy's folder is in.
fs::path Door(const Play &play) {
    return play.folder.parent_path() / "open.txt";
}

void OpenDoor(Play &play) {
    play.opened = true;
    const fs::path path = Door(play), part = path.string() + ".new";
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
    lobby::RoomOpenHost(Ready(play).profile, {});
    lobby::SetMine(Ready(play));
    Until(play, "the host's game to open", [&] {
        link::HostListenFrame();
        if (!lobby::Host().why_not.empty()) {
            Fail(play, "the host cannot listen: " + lobby::Host().why_not);
        }
        if (play.at.empty() && !lobby::Host().at.empty()) {
            play.at = lobby::Host().at;
            if (play.opens == 0) {
                OpenDoor(play);
            }
        }
        int ready = 0;
        for (const session::LobbySeat &seat : lobby::Room().room.seats) {
            ready += seat.state == session::SeatState::kReady ? 1 : 0;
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

// What only this copy's own player does: its menu, and the place it is in.
void WriteDoing(Play &play, PlayerNo me, long long frame) {
    const std::optional<PlayerPlace> at = WhereIs(me);
    const std::string doing = std::string("menu=") + (OwnRow(me).menu.open ? "1" : "0") + " map=" + std::to_string(at ? at->map_no : -1) +
                              " inside=" + (InInterior() != 0 ? "1" : "0");
    if (play.doing != doing) {
        play.doing = doing;
        std::fprintf(play.log, "doing %lld %s\n", frame, doing.c_str());
    }
}
} // namespace

bool Start(int *loop_no, INIT_LOOP_ARG *arg) {
    Play *const play = Playing();
    if (play == nullptr || play->hosts) {
        return false;
    }
    std::string at;
    Until(*play, "the game to join", [&] {
        at = Text(Door(*play));
        return !at.empty();
    });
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
    if (play == nullptr || !play->hosts || play->hosting || !state::AreaMode(loop_no)) {
        return;
    }
    play->hosting = true;
    HostGame(*play);
}

void FrameEnd(int frame) {
    Play *const play = Playing();
    if (play == nullptr) {
        return;
    }
    const link::Now now = link::Status();
    if (!now.linked) {
        return;
    }
    // As fast as it goes, but at the game's own pace while a player is on the way in or in another place.
    ClockSetUnbounded(!play->opened || now.all_with);
    PutPads(*play, frame, now.next);
    if (!now.ran || *now.ran == play->written) {
        return;
    }
    play->written = *now.ran;
    WriteFrame(*play, *now.ran, now.total);
    if (const std::optional<PlayerNo> me = PlayerNo::FromNumber(play->seat)) {
        WriteDoing(*play, *me, *now.ran);
    }
    if (!play->opened && !play->at.empty() && *now.ran >= play->opens) {
        OpenDoor(*play);
    }
    if (*now.ran >= play->ends) {
        std::fclose(play->log);
        std::exit(0);
    }
}
} // namespace coop::testplay
