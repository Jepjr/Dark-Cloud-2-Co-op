// steam_check.cpp: whether this copy can play over Steam (steam_check.hpp). Jep, 2026-12-09. The system's calls declared by
// hand, as socket.cpp's are; a registry key handle is passed as the number it is (HKEY_CURRENT_USER's own value).
#include "coop/transport/steam_check.hpp"

#include <cstdint>

#if !defined(_WIN32)
#error "transport/steam_check.cpp: the calls of this system are not written yet (Windows only)"
#endif

extern "C" {
__declspec(dllimport) long __stdcall RegGetValueW(std::intptr_t key, const wchar_t *subkey, const wchar_t *value, unsigned long flags, unsigned long *type,
                                                  void *data, unsigned long *size);
__declspec(dllimport) void *__stdcall OpenProcess(unsigned long access, int inherit, unsigned long pid);
__declspec(dllimport) int __stdcall GetExitCodeProcess(void *process, unsigned long *code);
__declspec(dllimport) int __stdcall CloseHandle(void *object);
__declspec(dllimport) unsigned long __stdcall GetFileAttributesW(const wchar_t *name);
}

namespace coop::transport {
namespace {

constexpr std::intptr_t kCurrentUser = static_cast<std::int32_t>(0x80000001u); // HKEY_CURRENT_USER
constexpr unsigned long kDwordOnly = 0x00000010;                               // RRF_RT_REG_DWORD
constexpr unsigned long kQueryLimited = 0x1000;                                // PROCESS_QUERY_LIMITED_INFORMATION
constexpr unsigned long kStillActive = 259;                                    // STILL_ACTIVE
constexpr unsigned long kNoFile = 0xFFFFFFFFul;                                // INVALID_FILE_ATTRIBUTES
constexpr unsigned long kFolder = 0x10;                                        // FILE_ATTRIBUTE_DIRECTORY

bool IsFile(const std::wstring &path) {
    if (path.empty()) {
        return false;
    }
    const unsigned long attributes = GetFileAttributesW(path.c_str());
    return attributes != kNoFile && (attributes & kFolder) == 0;
}

} // namespace

bool ProcessAlive(unsigned long pid) {
    if (pid == 0) {
        return false;
    }
    void         *process = OpenProcess(kQueryLimited, 0, pid);
    unsigned long code = 0;
    const bool    alive = process != nullptr && GetExitCodeProcess(process, &code) && code == kStillActive;
    if (process != nullptr) {
        CloseHandle(process);
    }
    return alive;
}

SteamCheck LookAtSteam(const SteamOptions &options, const wchar_t *active_process) {
    SteamCheck check;
    check.helper = IsFile(SteamHelperPath(options));
    check.lib_path = SteamApiPath(options);
    check.lib = IsFile(check.lib_path);
    unsigned long pid = 0, size = sizeof pid;
    if (RegGetValueW(kCurrentUser, active_process, L"pid", kDwordOnly, nullptr, &pid, &size) != 0) {
        pid = 0;
    }
    check.running = ProcessAlive(pid);
    return check;
}

std::string SteamCheck::Line() const {
    if (!helper) {
        return "Steam: the Steam helper (dc2steam.exe) is missing beside the game";
    }
    if (!lib) {
        return "Steam: not set up (steam_api64.dll is not beside the game)";
    }
    if (!running) {
        return "Steam: not running (open Steam and sign in)";
    }
    return "Steam: ready";
}

} // namespace coop::transport
