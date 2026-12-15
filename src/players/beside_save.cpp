// beside_save.cpp: see beside_save.hpp. Jep, 2026-12-16.
#include "coop/players/beside_save.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iterator>

#include "coop/core/log_line.hpp"
#include "coop/players/kept_file.hpp"

namespace coop::beside {
namespace {

constexpr char        kMagic[8] = {'D', 'C', '2', 'T', 'O', 'W', 'N', '1'};
constexpr std::size_t kHead = sizeof kMagic + sizeof(std::uint64_t); // (then the save's counter, then the part's bytes)
constexpr std::size_t kMost = 1u << 20;

// LOCAL, lifetime: process. The one part, and what it held as each of the images under way was built (two at most: bags.cpp).
struct Beside {
    struct Taken {
        const SaveDocument        *of = nullptr; // (an id only: never read through)
        std::vector<unsigned char> bytes;
    };
    Part        part;
    Taken       taken[2];
    std::size_t next = 0;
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

} // namespace

void Keep(const Part &part) {
    g_beside.part = part;
}

void Image(const SaveDocument *document) {
    if (g_beside.part.take == nullptr || document == nullptr) {
        return;
    }
    Beside::Taken *place = std::ranges::find(g_beside.taken, document, &Beside::Taken::of);
    if (place == std::end(g_beside.taken)) {
        place = &g_beside.taken[g_beside.next++ % std::size(g_beside.taken)];
    }
    *place = {document, g_beside.part.take()};
}

void Written(const std::filesystem::path &save, const SaveDocument *document, bool written, std::uint64_t counter, kept::Patience &patience) {
    Beside::Taken *place = std::ranges::find(g_beside.taken, document, &Beside::Taken::of);
    if (!written || place == std::end(g_beside.taken)) {
        return;
    }
    if (place->bytes.empty()) {
        kept::Write(PathOf(save), kMost, Headed, {}, patience);
        return;
    }
    std::vector<unsigned char> bytes(kHead);
    std::memcpy(bytes.data(), kMagic, sizeof kMagic);
    std::memcpy(bytes.data() + sizeof kMagic, &counter, sizeof counter);
    bytes.insert(bytes.end(), place->bytes.begin(), place->bytes.end());
    const bool saved = kept::Write(PathOf(save), kMost, Headed, bytes, patience);
    coop::LogLine("players: the towns' buildings not settled yet %s beside the save, counter %llu\n", saved ? "saved" : "NOT saved",
                  static_cast<unsigned long long>(counter));
}

void New() {
    if (g_beside.part.give != nullptr) {
        g_beside.part.give({});
    }
}

void Loaded(const std::filesystem::path &save, std::uint64_t counter, kept::Patience &patience) {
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
