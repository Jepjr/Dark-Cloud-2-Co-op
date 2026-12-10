// copy_number.cpp: copy_number.hpp. A named mutex a number, made by the copy that has it: Windows drops it with the process, a
// crash's too, so no number is ever left taken. A unit of its own: windows.h beside no game header. Jep, 2026-12-15.
#include "coop/view/copy_number.hpp"

#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <iterator>
#include <string>
#include <system_error>

#include "coop/core/max_players.hpp"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace coop {
namespace {

// LOCAL, lifetime: process. This copy's number and the names' common part (the folder's hash).
struct CopyNumber {
    int           number = 1;
    std::uint64_t folder = 0;
};
CopyNumber g_copy;

#if defined(_WIN32)
std::wstring NameOf(int number) {
    wchar_t name[64];
    std::swprintf(name, std::size(name), L"Local\\dc2coop-copy-%016llx-%d", static_cast<unsigned long long>(g_copy.folder), number);
    return name;
}
#endif

} // namespace

int ClaimCopyNumber([[maybe_unused]] const std::filesystem::path &folder) {
#if defined(_WIN32)
    std::error_code       error;
    std::filesystem::path full = std::filesystem::weakly_canonical(folder, error);
    if (error) {
        full = folder;
    }
    g_copy.folder = 0xcbf29ce484222325u; // FNV-1a, by the path's letters in one case: Windows' paths have none
    for (const wchar_t letter : full.wstring()) {
        g_copy.folder = (g_copy.folder ^ std::towlower(letter)) * 0x100000001b3u;
    }
    for (g_copy.number = 1; g_copy.number <= kMaxPlayers; ++g_copy.number) {
        const HANDLE held = CreateMutexW(nullptr, FALSE, NameOf(g_copy.number).c_str());
        if (held == nullptr) {
            break; // (not to be told: the first's)
        }
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            return g_copy.number; // (held open to the process's end, on purpose)
        }
        CloseHandle(held);
    }
    g_copy.number = g_copy.number > kMaxPlayers ? kMaxPlayers : 1;
#endif
    return g_copy.number;
}

int CopyNumberNow() {
    return g_copy.number;
}

std::uint64_t CopyFolderWord() {
    return g_copy.folder;
}

int CopiesThere() {
#if defined(_WIN32)
    for (int number = kMaxPlayers; number > g_copy.number; --number) {
        if (const HANDLE held = OpenMutexW(SYNCHRONIZE, FALSE, NameOf(number).c_str()); held != nullptr) {
            CloseHandle(held);
            return number;
        }
    }
#endif
    return g_copy.number;
}

} // namespace coop
