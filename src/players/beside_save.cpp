// beside_save.cpp: see beside_save.hpp. Jep, 2026-12-16.
#include "coop/players/beside_save.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <string>

#include "coop/core/log_line.hpp"
#include "coop/players/kept_file.hpp"

namespace coop::beside {
namespace {

constexpr char        kMagic[8] = {'D', 'C', '2', 'T', 'O', 'W', 'N', '1'};
constexpr std::size_t kHead = sizeof kMagic + sizeof(std::uint64_t); // (then the save's counter, then the part's bytes)
constexpr std::size_t kMost = 1u << 20;

// LOCAL, lifetime: process. The one part, and what it held as each of the images was built (kImages).
struct Beside {
    struct Taken {
        const SaveDocument        *of = nullptr; // (an id only: never read through)
        std::vector<unsigned char> bytes;
        std::uint64_t              image = 0; // its number (Add); 0: none
        std::filesystem::path      save;      // the last save written of it, and that one's counter; none: not written, or written over since
        std::uint64_t              counter = 0;
    };
    Part          part;
    Taken         taken[kImages];
    std::size_t   next = 0;
    std::uint64_t images = 0;
} g_beside;

std::filesystem::path PathOf(const std::filesystem::path &save) {
    std::filesystem::path path = save;
    path += ".coop-towns";
    return path;
}

// Whether the bytes are a towns' file's: its head (what the part says is the part's to judge, as it is given: Loaded).
bool Headed(const std::vector<unsigned char> &bytes) {
    return bytes.size() > kHead && std::memcmp(bytes.data(), kMagic, sizeof kMagic) == 0;
}

bool Owes(const Beside::Taken &taken) {
    return taken.image != 0 && g_beside.part.owes != nullptr && g_beside.part.owes(taken.image);
}

std::vector<unsigned char> FileOf(const Beside::Taken &taken, std::uint64_t counter) {
    std::vector<unsigned char> bytes(kHead);
    std::memcpy(bytes.data(), kMagic, sizeof kMagic);
    std::memcpy(bytes.data() + sizeof kMagic, &counter, sizeof counter);
    bytes.insert(bytes.end(), taken.bytes.begin(), taken.bytes.end());
    return bytes;
}

// The file beside a save that is made already, written again with what came since.
bool WriteAgain(const Beside::Taken &taken) {
    kept::Patience patience = kept::Patience::OfSave();
    kept::Together file(taken.save);
    if (file.Lock(patience) && file.Stage(PathOf(taken.save), kMost, Headed, FileOf(taken, taken.counter), {}, patience) && file.Swap(patience)) {
        file.Keep();
        return true;
    }
    kept::Patience back = kept::Patience::OfPutBack();
    file.PutBack(back);
    return false;
}

} // namespace

void Keep(const Part &part) {
    g_beside.part = part;
}

void Image(const SaveDocument *document) {
    if (g_beside.part.take == nullptr || document == nullptr) {
        return;
    }
    Beside::Taken *place = std::ranges::find(g_beside.taken, document, &Beside::Taken::of);
    if (place != std::end(g_beside.taken) && !place->save.empty() && Owes(*place)) { // (that save is made, and waits for more: it keeps its place)
        place->of = nullptr;
        place = std::end(g_beside.taken);
    }
    for (std::size_t i = 0; place == std::end(g_beside.taken); ++i) { // (the next one that is owed nothing; every one owed: the next)
        Beside::Taken &next = g_beside.taken[g_beside.next++ % kImages];
        place = i < kImages && Owes(next) ? place : &next;
    }
    const auto          slot = static_cast<std::uint64_t>(place - std::begin(g_beside.taken));
    const std::uint64_t image = ++g_beside.images * kImages + slot;
    *place = {document, g_beside.part.take(image), image, {}, 0};
}

bool Stage(kept::Together &files, const std::filesystem::path &save, const SaveDocument *document, std::uint64_t counter, kept::Patience &patience) {
    const Beside::Taken *place = std::ranges::find(g_beside.taken, document, &Beside::Taken::of);
    if (place == std::end(g_beside.taken)) {
        return true;
    }
    if (place->bytes.empty()) {
        return files.Stage(PathOf(save), kMost, Headed, {}, {}, patience);
    }
    return files.Stage(PathOf(save), kMost, Headed, FileOf(*place, counter),
                       {"players: the towns' buildings not settled yet ", " beside the save, counter " + std::to_string(counter)}, patience);
}

void Made(const std::filesystem::path &save, const SaveDocument *document, std::uint64_t counter) {
    for (Beside::Taken &taken : g_beside.taken) {
        if (taken.save == save) { // (written over)
            taken.save.clear();
        }
    }
    if (Beside::Taken *place = std::ranges::find(g_beside.taken, document, &Beside::Taken::of); place != std::end(g_beside.taken)) {
        place->save = save;
        place->counter = counter;
    }
}

bool Add(std::uint64_t image, std::span<const unsigned char> bytes, bool front) {
    Beside::Taken *const place = std::ranges::find(g_beside.taken, image, &Beside::Taken::image);
    if (image == 0 || place == std::end(g_beside.taken)) {
        return false;
    }
    place->bytes.insert(front ? place->bytes.begin() : place->bytes.end(), bytes.begin(), bytes.end());
    if (!place->save.empty()) {
        const bool saved = WriteAgain(*place);
        coop::LogLine("players: what was on its way as the save was made is here: %s beside it, counter %llu\n", saved ? "saved" : "NOT saved",
                      static_cast<unsigned long long>(place->counter));
    }
    return true;
}

void New() {
    std::ranges::fill(g_beside.taken, Beside::Taken{}); // (nothing that comes from here on was on its way in these saves)
    if (g_beside.part.give != nullptr) {
        g_beside.part.give({});
    }
}

void Loaded(const std::filesystem::path &save, std::uint64_t counter, kept::Patience &patience) {
    std::ranges::fill(g_beside.taken, Beside::Taken{}); // (as New)
    if (g_beside.part.give == nullptr) {
        return;
    }
    std::vector<unsigned char> bytes;
    bool                       all = true; // (what the file holds is in the game after this)
    if (kept::Read(PathOf(save), kMost, bytes, patience) == kept::Found::kRead) {
        std::uint64_t stamped = 0;
        all = Headed(bytes);
        if (all) {
            std::memcpy(&stamped, bytes.data() + sizeof kMagic, sizeof stamped);
            if (stamped != counter) { // (its things may be in this save already: given again they would be there twice)
                coop::LogLine("players: what waits beside the save is another save's (counter %llu, this one's %llu): not given\n",
                              static_cast<unsigned long long>(stamped), static_cast<unsigned long long>(counter));
                all = false;
            }
        }
        if (!all) {
            bytes.clear();
        }
    }
    all = g_beside.part.give(std::span<const unsigned char>(bytes).subspan(std::min(kHead, bytes.size()))) && all;
    if (!all) {
        kept::NotRead(PathOf(save));
    }
}

} // namespace coop::beside
