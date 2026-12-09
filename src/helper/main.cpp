// main.cpp: dc2steam.exe, the Steam helper (transport\steam.hpp starts it; wire\steam_pipe.hpp is what the two say). Jep,
// 2026-12-09. It alone loads steam_api64.dll and runs Steam (steam_api.hpp), and exits when the game says quit or its pipe
// from the game ends (the game ended: no timer, no keepalive). Its standard input and output are its two pipes to the game,
// the only handles it inherits; before Steam is loaded, the standard output and error of this process (and so of the Steam
// library, which writes there) become a pipe of its own whose lines go to the game whole, as kLog frames (log_pipe.hpp).
// Everything here is the helper's own (LOCAL, lifetime: process), in main's locals.
//   dc2steam.exe --pipes [--api <steam_api64.dll>]      (started by the game; by hand it says so and exits)
// DC1's src\helper\dcsteam.cpp (reuse.md: take); changed: pipes for its loopback socket, frames for its text state, its
// state sent when it changes (not every 50 ms), no silence timer, no parent-process poll.
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "coop/helper/log_pipe.hpp"
#include "coop/helper/steam_api.hpp"
#include "coop/wire/steam_pipe.hpp"

namespace {

namespace pipe = coop::wire::pipe;
using pipe::PipeKind;

// The pipe to the game, written here alone (netlint: the helper's one pipe write), a frame whole at a time.
class ToGame {
public:
    explicit ToGame(HANDLE pipe) : pipe_(pipe) {}
    void Write(const std::optional<std::vector<unsigned char>> &frame) {
        std::lock_guard<std::mutex> hold(lock_);
        if (!frame || broken_) {
            return;
        }
        for (std::size_t at = 0; at < frame->size();) {
            DWORD written = 0;
            if (!WriteFile(pipe_, frame->data() + at, static_cast<DWORD>(frame->size() - at), &written, nullptr) || written == 0) {
                broken_ = true;
                return;
            }
            at += written;
        }
    }
    bool broken() const {
        std::lock_guard<std::mutex> hold(lock_);
        return broken_;
    }

private:
    HANDLE             pipe_;
    mutable std::mutex lock_;
    bool               broken_ = false;
};

// What the game said, in order, from the reader thread to the loop; why its pipe ended, once it has.
struct Inbox {
    std::mutex              lock;
    std::deque<pipe::Frame> frames;
    std::string             ended;
    HANDLE                  wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
};

// The two reads of the helper (netlint: here alone): the game's pipe, and the helper's own log pipe.
void ReadGame(HANDLE from_game, std::shared_ptr<Inbox> inbox) {
    pipe::PipeStream           stream;
    std::vector<unsigned char> buffer(64u << 10);
    std::string                ended;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(from_game, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr) || got == 0) {
            ended = "the game's pipe ended (the game exited)";
            break;
        }
        stream.Add(buffer.data(), got);
        std::lock_guard<std::mutex> hold(inbox->lock);
        while (std::optional<pipe::Frame> frame = stream.Next()) {
            inbox->frames.push_back(std::move(*frame));
        }
        SetEvent(inbox->wake);
        if (stream.broken()) {
            ended = "the game's pipe: a frame header that does not fit";
            break;
        }
    }
    std::lock_guard<std::mutex> hold(inbox->lock);
    inbox->ended = ended;
    SetEvent(inbox->wake);
}

void ForwardLog(HANDLE log, ToGame *to_game, std::atomic<bool> *done) {
    std::string line;
    char        chunk[4096];
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(log, chunk, sizeof chunk, &got, nullptr) || got == 0) {
            break;
        }
        for (DWORD i = 0; i < got; ++i) {
            if (chunk[i] == '\n') {
                to_game->Write(pipe::BuildText(PipeKind::kLog, pipe::CutText(line)));
                line.clear();
            } else if (chunk[i] != '\r') {
                line += chunk[i];
            }
        }
    }
    if (!line.empty()) {
        to_game->Write(pipe::BuildText(PipeKind::kLog, pipe::CutText(line)));
    }
    *done = true;
}

std::wstring BesideHelper(const wchar_t *name) {
    wchar_t here[1024];
    DWORD   size = GetModuleFileNameW(nullptr, here, 1024);
    if (size == 0 || size >= 1024) {
        return name;
    }
    while (size > 0 && here[size - 1] != L'\\' && here[size - 1] != L'/') {
        --size;
    }
    return std::wstring(here, size) + name;
}

// One frame from the game, done: "" or why the helper must stop.
std::string Apply(const pipe::Frame &f, coop::helper::SteamApi &steam, std::set<std::uint64_t> &sessions) {
    switch (f.kind) {
    case PipeKind::kSend:
        if (const std::optional<pipe::Send> m = pipe::ReadSend(f)) {
            steam.Send(m->to, m->bytes.data(), m->bytes.size());
            sessions.insert(m->to);
            return "";
        }
        return "the game's pipe: a send that does not fit";
    case PipeKind::kListen:
    case PipeKind::kListFriends:
        if (const std::optional<pipe::Toggle> m = pipe::ReadToggle(f)) {
            if (f.kind == PipeKind::kListen) {
                steam.Listen(m->on, m->tag);
            } else {
                steam.ListFriends(m->on, m->tag);
            }
            return "";
        }
        return "the game's pipe: a listen or list that does not fit";
    case PipeKind::kPick:
        if (const std::optional<pipe::Pick> m = pipe::ReadPick(f)) {
            steam.Pick(m->lobby, m->tag);
            return "";
        }
        return "the game's pipe: a pick that does not fit";
    case PipeKind::kLobbySet:
        if (const std::optional<pipe::LobbySet> m = pipe::ReadLobbySet(f)) {
            steam.LobbySet(m->key, m->value);
            return "";
        }
        return "the game's pipe: a lobby key that does not fit";
    case PipeKind::kCloseSession:
        if (const std::optional<std::uint64_t> id = pipe::ReadId(f)) {
            steam.CloseSession(*id);
            sessions.erase(*id);
            return "";
        }
        return "the game's pipe: a session close that does not fit";
    case PipeKind::kQuit:
        if (const std::optional<std::string> why = pipe::ReadText(f)) {
            return why->empty() ? "the game said quit" : *why;
        }
        return "the game's pipe: a quit that does not fit";
    default:
        return "the game's pipe: a kind the helper sends, not the game";
    }
}

} // namespace

int main(int argc, char **argv) {
    bool         pipes = false;
    std::wstring api;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--pipes") == 0) {
            pipes = true;
        } else if (std::strcmp(argv[i], "--api") == 0 && i + 1 < argc) {
            wchar_t wide[1024];
            if (MultiByteToWideChar(CP_UTF8, 0, argv[++i], -1, wide, 1024) > 0) {
                api = wide;
            }
        }
    }
    const HANDLE from_game = GetStdHandle(STD_INPUT_HANDLE);
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE       to_game_pipe = nullptr; // (its own handle: the standard output's goes when the log takes its place below)
    if (!pipes || from_game == nullptr || from_game == INVALID_HANDLE_VALUE || output == nullptr || output == INVALID_HANDLE_VALUE ||
        !DuplicateHandle(GetCurrentProcess(), output, GetCurrentProcess(), &to_game_pipe, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        std::fprintf(stderr, "dc2steam: the Dark Cloud 2 Co-op Steam helper; the game starts it when Steam is picked. Exits.\n");
        return 2;
    }
    // Its pipes are its own: a process the Steam library starts must not hold them open after this one is gone.
    SetHandleInformation(from_game, HANDLE_FLAG_INHERIT, 0);
    // This process's output and error (its own lines, the Steam library's) to its log pipe, before Steam is loaded.
    const std::optional<coop::helper::LogPipe> log = coop::helper::OpenLogPipe();
    if (!log) {
        return 3;
    }

    ToGame            to_game(to_game_pipe);
    std::atomic<bool> log_done{false};
    std::thread       forward(ForwardLog, log->read, &to_game, &log_done);
    auto              inbox = std::make_shared<Inbox>();
    std::thread(ReadGame, from_game, inbox).detach(); // (blocked in its read until the game's end of the pipe goes)

    // (The game puts "steam helper: " before every line of this pipe.)
    std::fprintf(stderr, "started (pid %lu)\n", GetCurrentProcessId());
    std::string why;
    {
        coop::helper::SteamApi              steam(api.empty() ? BesideHelper(L"steam_api64.dll") : api);
        std::set<std::uint64_t>             sessions;
        std::map<std::uint64_t, std::int8_t> session_said;
        std::optional<pipe::State>          state_said;
        std::optional<pipe::Friends>        friends_said;
        auto                                looked = std::chrono::steady_clock::now();
        std::vector<unsigned char>          bytes;
        while (why.empty()) {
            WaitForSingleObject(inbox->wake, 2);
            std::deque<pipe::Frame> frames;
            std::string             ended;
            {
                std::lock_guard<std::mutex> hold(inbox->lock);
                frames.swap(inbox->frames);
                ended = inbox->ended;
            }
            for (const pipe::Frame &f : frames) {
                why = Apply(f, steam, sessions);
                if (!why.empty()) {
                    break;
                }
            }
            if (why.empty() && !ended.empty()) {
                why = ended;
            }
            if (!why.empty()) {
                break;
            }
            steam.Tick();
            std::uint64_t from = 0;
            for (int i = 0; i < 512 && steam.Receive(bytes, from); ++i) {
                if (!bytes.empty()) {
                    to_game.Write(pipe::BuildArrived({from, bytes}));
                    sessions.insert(from);
                }
            }
            if (!state_said || *state_said != steam.state()) {
                state_said = steam.state();
                to_game.Write(pipe::BuildState(*state_said));
            }
            if (!friends_said || *friends_said != steam.friends()) {
                friends_said = steam.friends();
                to_game.Write(pipe::BuildFriends(*friends_said));
            }
            const auto now = std::chrono::steady_clock::now();
            if (now - looked >= std::chrono::milliseconds(500)) {
                looked = now;
                for (const std::uint64_t id : sessions) {
                    const pipe::Session s = steam.SessionOf(id);
                    if (session_said.count(id) == 0 || session_said[id] != s.state) {
                        session_said[id] = s.state;
                        to_game.Write(pipe::BuildSession(s));
                    }
                }
            }
            if (to_game.broken()) {
                why = "the pipe to the game closed (the game exited)";
            }
        }
        steam.Stop(why.c_str());
    }
    std::fprintf(stderr, "exits (%s)\n", why.c_str());
    // The last lines to the game: every write end of the log pipe closed, the forwarder reads to its end (a second at most:
    // a process the Steam library started may still hold one).
    coop::helper::CloseLogPipe(*log);
    for (int i = 0; i < 100 && !log_done.load(); ++i) {
        Sleep(10);
    }
    if (log_done.load()) {
        forward.join();
    } else {
        forward.detach();
    }
    return 0;
}
