// local_games.cpp: local_games.hpp. Jep, 2026-12-28.
#include "coop/present/local_games.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include <shellapi.h>

#include "coop/core/log_line.hpp"
#include "coop/present/game_api.hpp"
#include "coop/split/panes.hpp"

namespace coop {
namespace {

// This process' environment with some words changed, for one start; as it was afterwards.
class EnvironmentFor {
public:
    explicit EnvironmentFor(const std::vector<std::pair<const char *, std::string>> &words) { // ("": without it)
        for (const auto &[name, value] : words) {
            char        was[1024] = "";
            const DWORD size = GetEnvironmentVariableA(name, was, sizeof was);
            before_.emplace_back(name, size > 0 && size < sizeof was ? std::optional<std::string>(was) : std::nullopt);
            SetEnvironmentVariableA(name, value.empty() ? nullptr : value.c_str());
        }
    }
    ~EnvironmentFor() {
        for (const auto &[name, value] : before_) {
            SetEnvironmentVariableA(name, value ? value->c_str() : nullptr);
        }
    }
    EnvironmentFor(const EnvironmentFor &) = delete;
    EnvironmentFor &operator=(const EnvironmentFor &) = delete;

private:
    std::vector<std::pair<const char *, std::optional<std::string>>> before_;
};

// A row's: a game this one starts writes its row log in folder <seat> of this copy's.
std::string RowLogOf(int seat) {
    const char *row = std::getenv("DC2_ROW_LOG");
    if (row == nullptr || *row == '\0') {
        return "";
    }
    const std::string mine = row;
    const std::string folder = mine.substr(0, mine.find_last_of("/\\")) + "\\" + std::to_string(seat);
    CreateDirectoryA(folder.c_str(), nullptr);
    return folder + "\\row.log";
}

HANDLE Started(const std::wstring &arguments, bool hidden, const std::string &what) {
    wchar_t exe[MAX_PATH * 4] = L"";
    GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
    std::wstring        line = Quoted(exe) + arguments;
    STARTUPINFOW        start{};
    PROCESS_INFORMATION made{};
    start.cb = sizeof start;
    if (hidden) { // (a process' first window opens so, whatever it asks)
        start.dwFlags = STARTF_USESHOWWINDOW;
        start.wShowWindow = SW_HIDE;
    }
    const bool  ok = CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &start, &made) != 0;
    const DWORD error = ok ? 0 : GetLastError();
    LogLine("local: %s %s (pid %lu, error %lu)", what.c_str(), ok ? "started" : "did NOT start", made.dwProcessId, error);
    if (!ok) {
        return nullptr;
    }
    CloseHandle(made.hThread);
    return made.hProcess;
}

// The save folders in use on this PC, by the game that runs in each.
split::PcClaims &Folders() {
    static split::PcClaims folders("dc2coop-folders"); // LOCAL, lifetime: process.
    return folders;
}

// LOCAL, lifetime: process. The folder taken for the game that starts next ("": the first pane's, this copy's).
std::filesystem::path g_seat_folder;

std::string WhoText(std::uint64_t who) {
    char text[24];
    std::snprintf(text, sizeof text, "%llx", static_cast<unsigned long long>(who));
    return text;
}

std::string AskerText(const split::SplitAsk &ask) {
    return ask.asker_port != 0 ? std::to_string(ask.asker_port) : "";
}

// Whether this copy has a window somebody looks at: a test's is started with neither.
bool Seen() {
    int       count = 0;
    wchar_t **words = CommandLineToArgvW(GetCommandLineW(), &count);
    bool      seen = true;
    for (int i = 1; words != nullptr && i < count; i++) {
        seen = seen && std::wcscmp(words[i], L"--headless") != 0 && std::wcscmp(words[i], L"--offscreen") != 0;
    }
    LocalFree(words);
    return seen;
}

// This process' arguments, less its window's size and its input script.
std::wstring OwnArguments() {
    int          count = 0;
    wchar_t    **words = CommandLineToArgvW(GetCommandLineW(), &count);
    std::wstring out;
    for (int i = 1; words != nullptr && i < count; i++) {
        const std::wstring word = words[i];
        if (word == L"--window" || word == L"--input") {
            i++;
        } else {
            out += L" " + Quoted(word);
        }
    }
    LocalFree(words);
    return out;
}

} // namespace

std::wstring Quoted(const std::wstring &text) {
    if (!text.empty() && text.find_first_of(L" \t\"") == std::wstring::npos) {
        return text;
    }
    std::wstring out = L"\"";
    std::size_t  slashes = 0;
    for (const wchar_t c : text) {
        if (c == L'"') {
            out.append(slashes + 1, L'\\');
        }
        slashes = c == L'\\' ? slashes + 1 : 0;
        out += c;
    }
    out.append(slashes, L'\\');
    return out + L'"';
}

bool TakeSeatFolder(int view) {
    g_seat_folder.clear();
    if (view <= 0) {
        return true;
    }
    const std::optional<std::filesystem::path> folder = split::TakeSeatFolder(Folders(), PathsSaveRoot() / "..", view + 1, GetCurrentProcessId());
    if (!folder) {
        LogLine("local: no save folder is free for the player in seat %d: its game is not started", view + 1);
        return false;
    }
    g_seat_folder = *folder;
    LogLine("local: the player in seat %d has the save folder %s", view + 1, folder->filename().string().c_str());
    return true;
}

void SeatFolderGoesTo(HANDLE process) {
    if (!g_seat_folder.empty()) {
        Folders().Hand(split::FolderKey(g_seat_folder), GetCurrentProcessId(), process != nullptr ? GetProcessId(process) : 0);
    }
    g_seat_folder.clear();
}

void KeepOwnFolder() {
    Folders().Claim(split::FolderKey(PathsSaveRoot()), GetCurrentProcessId()); // (handed to it already, or its starter's for a moment yet)
}

std::wstring CopyArguments(int view, int width, int height, bool script) {
    int          count = 0;
    wchar_t    **words = CommandLineToArgvW(GetCommandLineW(), &count);
    std::wstring out;
    for (int i = 1; words != nullptr && i < count; i++) {
        const std::wstring word = words[i];
        if (word == L"--window" || (!script && word == L"--input")) {
            i++;
        } else if (word != L"--headless" && word != L"--offscreen") {
            out += L" " + Quoted(word);
        }
    }
    LocalFree(words);
    if (view > 0) {
        out += L" --save " + Quoted(g_seat_folder.wstring());
    }
    return out + L" --offscreen --window " + std::to_wstring(width) + L"x" + std::to_wstring(height);
}

HANDLE StartPlayerGame(const std::string &session, const split::SplitAsk &ask, const split::LocalPlayer &player, int panes) {
    if (!TakeSeatFolder(player.seat - 1)) {
        return nullptr;
    }
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(WindowHandle(), &width, &height);
    const std::vector<split::Rect> places = split::Panes(panes, width, height, split::Layout::kSide);
    const split::Rect              place = places.empty() ? split::Rect{} : places.front();
    const EnvironmentFor words({{"DC2_SPLIT_WINDOW", ""},
                                {"DC2_SPLIT", session},
                                {"DC2_SPLIT_VIEW", std::to_string(player.seat - 1)},
                                {"DC2_SPLIT_COPY", std::to_string(split::CopyNumber())},
                                {"DC2_LOCAL_WINDOW", ""}, // (started from a Multiwindow player's window: neither its seat nor its controller is this player's)
                                {"DC2_LOCAL_PAD", ""},
                                {"DC2_LOCAL_JOIN", ask.join},
                                {"DC2_LOCAL_CODE", ask.by_code ? "1" : ""},
                                {"DC2_LOCAL_WHO", WhoText(player.who)},
                                {"DC2_LOCAL_ASKER", AskerText(ask)},
                                {"DC2_LOCAL_PROFILE", player.profile},
                                {"DC2_LOCAL_SEEN", Seen() ? "1" : ""},
                                {"DC2_LOCAL_HERO", std::to_string(player.hero)},
                                {"DC2_LOCAL_LANGUAGE", std::to_string(ask.language)},
                                {"DC2_ROW_LOG", RowLogOf(player.seat)}});
    HANDLE game = Started(CopyArguments(player.seat - 1, std::max(place.w, 320), std::max(place.h, 240), false), false,
                          "the game of the player in seat " + std::to_string(player.seat));
    SeatFolderGoesTo(game);
    return game;
}

HANDLE StartSplitWindow(const std::string &session, unsigned views) {
    SDL_Window           *own = WindowHandle();
    const SDL_WindowFlags flags = SDL_GetWindowFlags(own);
    int                   x = 0, y = 0, width = 0, height = 0;
    SDL_GetWindowPosition(own, &x, &y);
    SDL_GetWindowSize(own, &width, &height);
    const bool   full = (flags & SDL_WINDOW_FULLSCREEN) != 0, maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    std::wstring arguments = OwnArguments();
    if (!full) {
        arguments += L" --window " + std::to_wstring(width) + L"x" + std::to_wstring(height);
    }
    const EnvironmentFor words({{"DC2_SPLIT_WINDOW", session},
                                {"DC2_SPLIT", ""},
                                {"DC2_SPLIT_VIEW", ""},
                                {"DC2_LOCAL_WINDOW", ""},
                                {"DC2_LOCAL_PAD", ""},
                                {"DC2_SPLIT_PLAYERS", "0"},
                                {"DC2_SPLIT_HANDED", std::to_string(views)},
                                {"DC2_SPLIT_AT", full ? "" : std::to_string(x) + "," + std::to_string(y) + (maximized ? ",max" : "")},
                                {"DC2_SPLIT_COPY", std::to_string(split::CopyNumber())},
                                {"DC2_RENDER_THREAD", "off"},
                                {"DC2_ROW_LOG", RowLogOf(kMaxPlayers + 1)}});
    return Started(arguments, true, "the split window");
}

HANDLE StartOwnWindow(const split::SplitAsk &ask, const split::LocalPlayer &player) {
    if (!TakeSeatFolder(player.seat - 1)) {
        return nullptr;
    }
    const EnvironmentFor words({{"DC2_SPLIT_WINDOW", ""},
                                {"DC2_SPLIT", ""},
                                {"DC2_SPLIT_VIEW", ""},
                                {"DC2_SPLIT_COPY", ""},
                                {"DC2_LOCAL_WINDOW", ask.join},
                                {"DC2_LOCAL_CODE", ask.by_code ? "1" : ""},
                                {"DC2_LOCAL_WHO", WhoText(player.who)},
                                {"DC2_LOCAL_ASKER", AskerText(ask)},
                                {"DC2_LOCAL_PAD", player.pad},
                                {"DC2_ROW_LOG", RowLogOf(player.seat)}});
    HANDLE game = Started(OwnArguments() + L" --save " + Quoted(g_seat_folder.wstring()), false, "the own window of the player in seat " + std::to_string(player.seat));
    SeatFolderGoesTo(game);
    return game;
}

} // namespace coop
