// image.cpp: see image.hpp. Jep, 2026-12-15.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <psapi.h>

#include <algorithm>

#include "coop/core/switches.hpp"
#include "coop/state/image.hpp"

namespace {

const IMAGE_NT_HEADERS *Headers() {
    const std::uintptr_t base = coop::state::ImageBase();
    return reinterpret_cast<const IMAGE_NT_HEADERS *>(base + reinterpret_cast<const IMAGE_DOS_HEADER *>(base)->e_lfanew);
}

} // namespace

std::uintptr_t coop::state::ImageBase() {
    return reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
}

std::size_t coop::state::ImageBytes() {
    return Headers()->OptionalHeader.SizeOfImage;
}

bool coop::state::ImageWritable(std::uint64_t offset, std::uint64_t size) {
    const IMAGE_NT_HEADERS     *nt = Headers();
    const IMAGE_SECTION_HEADER *section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, section++) {
        if ((section->Characteristics & IMAGE_SCN_MEM_WRITE) != 0 && offset >= section->VirtualAddress && size <= section->Misc.VirtualSize &&
            offset - section->VirtualAddress <= section->Misc.VirtualSize - size) {
            return true;
        }
    }
    return false;
}

unsigned coop::state::PageFaults() {
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof memory;
    return K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof memory) != 0 ? static_cast<unsigned>(memory.PageFaultCount) : 0;
}

std::string coop::state::ExeSidePath(const char *extension) {
    char        path[MAX_PATH];
    std::string file(path, GetModuleFileNameA(nullptr, path, MAX_PATH));
    if (coop::SwitchOn(coop::TestSwitch::kExePathPcPage)) { // (the path as a program with no manifest reads it on an English Windows)
        wchar_t wide[MAX_PATH];
        BOOL    lost = FALSE;
        GetModuleFileNameW(nullptr, wide, MAX_PATH);
        const int size = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, wide, -1, path, MAX_PATH, nullptr, &lost);
        file.assign(path, size > 0 ? size - 1 : 0);
    }
    return file.substr(0, file.rfind('.')) + extension;
}

bool coop::state::ExePathLost() {
    wchar_t wide[MAX_PATH];
    char    narrow[MAX_PATH * 3];
    BOOL    lost = FALSE;
    if (GetACP() == CP_UTF8 || GetModuleFileNameW(nullptr, wide, MAX_PATH) == 0) {
        return false;
    }
    return WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide, -1, narrow, sizeof narrow, nullptr, &lost) != 0 && lost != FALSE;
}

bool coop::state::MapAt(std::uintptr_t at, std::size_t bytes, std::size_t page) {
    auto *want = reinterpret_cast<unsigned char *>(at);
    void *map = VirtualAlloc(want, bytes + page, MEM_RESERVE | MEM_COMMIT | MEM_WRITE_WATCH, PAGE_READWRITE);
    DWORD was = 0;
    if (map == want && VirtualProtect(want + bytes, page, PAGE_NOACCESS, &was) != 0) {
        return true;
    }
    if (map != nullptr) {
        VirtualFree(map, 0, MEM_RELEASE);
    }
    return false;
}

bool coop::state::FreeAt(std::uintptr_t at, std::size_t bytes, std::size_t page, std::uintptr_t but) {
    const std::uintptr_t end = at + bytes + page;
    while (at < end) {
        MEMORY_BASIC_INFORMATION one{};
        if (VirtualQuery(reinterpret_cast<const void *>(at), &one, sizeof one) == 0 ||
            (one.State != MEM_FREE && (but == 0 || reinterpret_cast<std::uintptr_t>(one.AllocationBase) != but))) {
            return false;
        }
        at = reinterpret_cast<std::uintptr_t>(one.BaseAddress) + one.RegionSize;
    }
    return true;
}

bool coop::state::WrittenPages(unsigned char *at, std::size_t bytes, bool reset, unsigned char *written) {
    constexpr std::size_t kPage = 4096;
    std::vector<void *>   names((bytes + kPage - 1) / kPage);
    ULONG_PTR             count = names.size();
    DWORD                 size = 0;
    if (names.empty() || GetWriteWatch(reset ? WRITE_WATCH_FLAG_RESET : 0, at, names.size() * kPage, names.data(), &count, &size) != 0 || size != kPage) {
        return false;
    }
    for (ULONG_PTR i = 0; i < count; ++i) {
        written[static_cast<std::size_t>(static_cast<unsigned char *>(names[i]) - at) / kPage] = 1;
    }
    return true;
}

std::vector<std::pair<std::uintptr_t, std::uintptr_t>> coop::state::LiveHeapBlocks() {
    std::vector<std::pair<std::uintptr_t, std::uintptr_t>> out;
    out.reserve(1u << 20); // (before the walk: nothing may be asked of a locked heap)
    HANDLE      heaps[64] = {};
    const DWORD count = GetProcessHeaps(64, heaps);
    for (DWORD i = 0; i < count && i < 64; ++i) {
        PROCESS_HEAP_ENTRY entry{};
        if (HeapLock(heaps[i]) == 0) {
            continue;
        }
        while (out.size() < out.capacity() && HeapWalk(heaps[i], &entry) != 0) {
            if ((entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0) {
                const auto start = reinterpret_cast<std::uintptr_t>(entry.lpData);
                out.emplace_back(start, start + entry.cbData);
            }
        }
        HeapUnlock(heaps[i]);
    }
    std::sort(out.begin(), out.end());
    return out;
}

double coop::state::ThreadMs() {
    FILETIME made{}, ended{}, kernel{}, user{};
    GetThreadTimes(GetCurrentThread(), &made, &ended, &kernel, &user);
    const auto ms = [](const FILETIME &time) { return static_cast<double>((std::uint64_t{time.dwHighDateTime} << 32) | time.dwLowDateTime) / 1e4; };
    return ms(kernel) + ms(user);
}
