// snapshot_pages.cpp: see snapshot_pages.hpp. Jep, 2026-12-18. A set's layout is snapshot_bytes.cpp's: a magic, the regions' count,
// each region's header (kind, id, size, start, lead, its pages' count and numbers) and its pages' bytes, then three sized parts.
// A list's: its magic, the whole set's hash (two lanes), the set's size, then the same with a hash for each page's bytes, and for each
// sized part its size, its pieces' count and each piece's length and hash. Those parts are lists of values (2.7 MB on floor 1): a row
// more on one copy moves all after it, so a piece ends where the bytes themselves say (SideEnd), and is found by what it holds.
#include "coop/state/snapshot_pages.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <tuple>
#include <utility>

namespace coop::state {
namespace {

constexpr std::size_t   kPage = 4096;
constexpr unsigned char kSetMagic[8] = {'D', 'C', '2', 'S', 'E', 'T', '0', '3'};
constexpr unsigned char kListMagic[8] = {'D', 'C', '2', 'L', 'S', 'T', '0', '1'};
constexpr std::size_t   kListHead = sizeof kListMagic + 3 * 8;
constexpr std::size_t   kHash = 8;
// A side part's piece: its least and most length, and the rolling sum's bits that must be zero where one ends (some 2 KB past the least).
constexpr std::size_t   kSideLeast = 512, kSideMost = 8192;
constexpr std::uint64_t kSideEnds = std::uint64_t{0x7ff} << 48;
// A peer's list bounded before anything is made of it, as snapshot_bytes.cpp bounds a set.
constexpr std::uint64_t kMostBlock = std::uint64_t{1} << 28;
constexpr std::uint64_t kMostSet = std::uint64_t{1} << 29;

std::uint64_t PageHash(const unsigned char *data, std::size_t size, std::uint64_t seed) {
    std::uint64_t h = seed ^ (size * 0x9e3779b97f4a7c15ull);
    std::size_t   at = 0;
    for (; at + 8 <= size; at += 8) {
        std::uint64_t word;
        std::memcpy(&word, data + at, 8);
        h ^= word * 0xc2b2ae3d27d4eb4full;
        h = ((h << 31) | (h >> 33)) * 0x9e3779b97f4a7c15ull;
    }
    for (; at < size; at++) {
        h = (h ^ data[at]) * 0x100000001b3ull;
    }
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdull;
    h ^= h >> 33;
    return h;
}

std::pair<std::uint64_t, std::uint64_t> WholeHash(const std::vector<unsigned char> &set) {
    return {PageHash(set.data(), set.size(), 0x243f6a8885a308d3ull), PageHash(set.data(), set.size(), 0x13198a2e03707344ull)};
}

template <typename T>
bool Get(const std::vector<unsigned char> &data, std::size_t &at, T &value) {
    if (at > data.size() || data.size() - at < sizeof value) {
        return false;
    }
    std::memcpy(&value, data.data() + at, sizeof value);
    at += sizeof value;
    return true;
}

template <typename T>
void Put(std::vector<unsigned char> &out, T value) {
    const auto *from = reinterpret_cast<const unsigned char *>(&value);
    out.insert(out.end(), from, from + sizeof value);
}

void Copy(std::vector<unsigned char> &out, const std::vector<unsigned char> &from, std::size_t at, std::size_t size) {
    out.insert(out.end(), from.begin() + static_cast<std::ptrdiff_t>(at), from.begin() + static_cast<std::ptrdiff_t>(at + size));
}

// Where the side piece from `at` ends, by the bytes of its last 64 places alone (each place shifts one bit out).
std::size_t SideEnd(const unsigned char *data, std::size_t at, std::size_t end) {
    std::uint64_t     sum = 0;
    const std::size_t most = std::min(end, at + kSideMost);
    for (std::size_t i = at; i < most; ++i) {
        std::uint64_t mixed = (data[i] + 1u) * 0x9e3779b97f4a7c15ull;
        mixed ^= mixed >> 29;
        sum = (sum << 1) + mixed * 0xbf58476d1ce4e5b9ull;
        if (i + 1 - at >= kSideLeast && (sum & kSideEnds) == 0) {
            return i + 1;
        }
    }
    return most;
}

struct SidePiece {
    std::uint64_t hash = 0;
    std::size_t   at = 0, length = 0; // (a list's: no place)
};

struct WalkRegion {
    std::uint32_t              kind = 0;
    std::uint64_t              id = 0, size = 0;
    std::size_t                header_at = 0, header_size = 0;
    std::vector<std::uint32_t> pages;
    std::size_t                bytes_at = 0; // the first page's bytes (a set), or its hash (a list)
};

struct Walked {
    std::vector<WalkRegion> regions;
    std::vector<SidePiece>  sides[3]; // own words, leases, town layouts
    std::size_t             pages = 0; // the regions' pages and the sides' pieces
    std::uint64_t           size = 0;  // the set's, as these make it
};

std::size_t PageLength(const WalkRegion &region, std::uint32_t page) {
    return static_cast<std::size_t>(std::min<std::uint64_t>(kPage, region.size - std::uint64_t{page} * kPage));
}

// The regions from `at` (hashes: of a list, kHash bytes a page), then the parts beside them in their pieces.
bool Walk(const std::vector<unsigned char> &data, std::size_t at, bool hashes, Walked &out) {
    std::uint32_t count = 0;
    if (!Get(data, at, count)) {
        return false;
    }
    out.size = sizeof kSetMagic + sizeof count;
    for (std::uint32_t i = 0; i < count; ++i) {
        WalkRegion    region;
        std::uint64_t start = 0, lead = 0;
        std::uint32_t pages = 0;
        region.header_at = at;
        if (!Get(data, at, region.kind) || !Get(data, at, region.id) || !Get(data, at, region.size) || !Get(data, at, start) || !Get(data, at, lead) ||
            !Get(data, at, pages) || region.size > kMostBlock || (data.size() - at) / 4 < pages) {
            return false;
        }
        region.pages.resize(pages);
        if (pages > 0) {
            std::memcpy(region.pages.data(), data.data() + at, std::size_t{pages} * 4);
        }
        at += std::size_t{pages} * 4;
        region.header_size = at - region.header_at;
        region.bytes_at = at;
        std::uint64_t next = 0;
        for (const std::uint32_t page : region.pages) { // (in order, each once, inside the region)
            if (page < next || std::uint64_t{page} * kPage >= region.size) {
                return false;
            }
            next = std::uint64_t{page} + 1;
            at += hashes ? kHash : PageLength(region, page);
            out.size += PageLength(region, page);
        }
        out.size += region.header_size;
        if (at > data.size()) {
            return false;
        }
        out.pages += pages;
        out.regions.push_back(std::move(region));
    }
    for (std::vector<SidePiece> &side : out.sides) {
        std::uint64_t size = 0;
        if (!Get(data, at, size) || size > (hashes ? kMostBlock : data.size() - at)) {
            return false;
        }
        out.size += sizeof size + size;
        if (!hashes) {
            for (const std::size_t end = at + static_cast<std::size_t>(size); at < end;) {
                const std::size_t next = SideEnd(data.data(), at, end);
                side.push_back({PageHash(data.data() + at, next - at, 0), at, next - at});
                at = next;
            }
        } else {
            std::uint32_t pieces = 0;
            if (!Get(data, at, pieces) || (data.size() - at) / (4 + kHash) < pieces) {
                return false;
            }
            for (std::uint32_t i = 0; i < pieces; ++i) {
                std::uint32_t length = 0;
                std::uint64_t hash = 0;
                if (!Get(data, at, length) || !Get(data, at, hash) || length == 0 || length > kSideMost || length > size) {
                    return false;
                }
                side.push_back({hash, 0, length});
                size -= length;
            }
            if (size != 0) {
                return false;
            }
        }
        out.pages += side.size();
    }
    return at == data.size();
}

bool WalkSet(const std::vector<unsigned char> &set, Walked &out) {
    return set.size() >= sizeof kSetMagic && std::memcmp(set.data(), kSetMagic, sizeof kSetMagic) == 0 && Walk(set, sizeof kSetMagic, false, out);
}

struct ListHead {
    std::uint64_t whole[2] = {}, size = 0;
};

bool WalkList(const std::vector<unsigned char> &list, ListHead &head, Walked &out) {
    std::size_t at = sizeof kListMagic;
    return list.size() >= kListHead && std::memcmp(list.data(), kListMagic, sizeof kListMagic) == 0 && Get(list, at, head.whole[0]) && Get(list, at, head.whole[1]) &&
           Get(list, at, head.size) && head.size <= kMostSet && Walk(list, at, true, out) && out.size == head.size;
}

// A copy's own pages by region and page number, its side pieces by what they hold, and where each one's bytes lie in its set.
class OwnPages {
public:
    explicit OwnPages(const std::vector<unsigned char> &own) {
        Walked walked;
        if (!WalkSet(own, walked)) {
            return;
        }
        pages_.reserve(walked.pages);
        for (const WalkRegion &region : walked.regions) {
            std::size_t at = region.bytes_at;
            for (const std::uint32_t page : region.pages) {
                pages_.push_back({{region.kind, region.id, page}, {at, PageLength(region, page)}});
                at += PageLength(region, page);
            }
        }
        std::sort(pages_.begin(), pages_.end(), [](const One &a, const One &b) { return a.first < b.first; });
        for (const std::vector<SidePiece> &side : walked.sides) {
            pieces_.insert(pieces_.end(), side.begin(), side.end());
        }
        std::sort(pieces_.begin(), pieces_.end(), Before);
    }
    const SidePiece *Find(const SidePiece &theirs) const {
        const auto it = std::lower_bound(pieces_.begin(), pieces_.end(), theirs, Before);
        return it != pieces_.end() && it->hash == theirs.hash && it->length == theirs.length ? &*it : nullptr;
    }
    const std::pair<std::size_t, std::size_t> *Find(const WalkRegion &region, std::uint32_t page) const {
        const Key  key{region.kind, region.id, page};
        const auto it = std::lower_bound(pages_.begin(), pages_.end(), key, [](const One &a, const Key &b) { return a.first < b; });
        return it != pages_.end() && it->first == key ? &it->second : nullptr;
    }

private:
    using Key = std::tuple<std::uint32_t, std::uint64_t, std::uint32_t>;
    using One = std::pair<Key, std::pair<std::size_t, std::size_t>>;
    static bool Before(const SidePiece &a, const SidePiece &b) { return std::tie(a.hash, a.length) < std::tie(b.hash, b.length); }
    std::vector<One>       pages_;  // sorted
    std::vector<SidePiece> pieces_; // sorted
};

bool Needed(const std::vector<unsigned char> &need, std::size_t index) {
    return (need[index / 8] & (1u << (index % 8))) != 0;
}

} // namespace

bool SnapshotPageList(const std::vector<unsigned char> &set, std::vector<unsigned char> &list, std::size_t *pages) {
    Walked walked;
    if (!WalkSet(set, walked)) {
        return false;
    }
    list.assign(kListMagic, kListMagic + sizeof kListMagic);
    const auto [one, two] = WholeHash(set);
    Put(list, one);
    Put(list, two);
    Put(list, static_cast<std::uint64_t>(set.size()));
    Put(list, static_cast<std::uint32_t>(walked.regions.size()));
    for (const WalkRegion &region : walked.regions) {
        Copy(list, set, region.header_at, region.header_size);
        std::size_t at = region.bytes_at;
        for (const std::uint32_t page : region.pages) {
            Put(list, PageHash(set.data() + at, PageLength(region, page), 0));
            at += PageLength(region, page);
        }
    }
    for (const std::vector<SidePiece> &side : walked.sides) {
        std::uint64_t size = 0;
        for (const SidePiece &piece : side) {
            size += piece.length;
        }
        Put(list, size);
        Put(list, static_cast<std::uint32_t>(side.size()));
        for (const SidePiece &piece : side) {
            Put(list, static_cast<std::uint32_t>(piece.length));
            Put(list, piece.hash);
        }
    }
    *pages = walked.pages;
    return true;
}

bool SnapshotPageNeed(const std::vector<unsigned char> &list, const std::vector<unsigned char> &own, std::vector<unsigned char> &need, std::size_t *pages,
                      std::size_t *needed) {
    ListHead head;
    Walked   walked;
    if (!WalkList(list, head, walked)) {
        return false;
    }
    const OwnPages mine(own);
    std::size_t    index = 0;
    need.assign((walked.pages + 7) / 8, 0);
    *pages = walked.pages;
    *needed = 0;
    for (const WalkRegion &region : walked.regions) {
        std::size_t at = region.bytes_at;
        for (const std::uint32_t page : region.pages) {
            std::uint64_t theirs = 0;
            (void)Get(list, at, theirs); // (inside the list: WalkList)
            const auto *here = mine.Find(region, page);
            if (here == nullptr || here->second != PageLength(region, page) || PageHash(own.data() + here->first, here->second, 0) != theirs) {
                need[index / 8] = static_cast<unsigned char>(need[index / 8] | (1u << (index % 8)));
                ++*needed;
            }
            ++index;
        }
    }
    for (const std::vector<SidePiece> &side : walked.sides) {
        for (const SidePiece &piece : side) {
            if (mine.Find(piece) == nullptr) {
                need[index / 8] = static_cast<unsigned char>(need[index / 8] | (1u << (index % 8)));
                ++*needed;
            }
            ++index;
        }
    }
    return true;
}

bool SnapshotPageDiff(const std::vector<unsigned char> &set, const std::vector<unsigned char> &need, std::vector<unsigned char> &diff, std::size_t *pages) {
    Walked walked;
    if (!WalkSet(set, walked) || need.size() != (walked.pages + 7) / 8) {
        return false;
    }
    std::size_t index = 0;
    diff.clear();
    *pages = 0;
    for (const WalkRegion &region : walked.regions) {
        std::size_t at = region.bytes_at;
        for (const std::uint32_t page : region.pages) {
            if (Needed(need, index++)) {
                Copy(diff, set, at, PageLength(region, page));
                ++*pages;
            }
            at += PageLength(region, page);
        }
    }
    for (const std::vector<SidePiece> &side : walked.sides) {
        for (const SidePiece &piece : side) {
            if (Needed(need, index++)) {
                Copy(diff, set, piece.at, piece.length);
                ++*pages;
            }
        }
    }
    return true;
}

bool SnapshotPageRebuild(const std::vector<unsigned char> &list, const std::vector<unsigned char> &own, const std::vector<unsigned char> &need,
                         const std::vector<unsigned char> &diff, std::vector<unsigned char> &set, std::string &why) {
    ListHead head;
    Walked   walked;
    if (!WalkList(list, head, walked) || need.size() != (walked.pages + 7) / 8) {
        why = "the page list does not read";
        return false;
    }
    const OwnPages mine(own);
    set.clear();
    set.reserve(static_cast<std::size_t>(head.size));
    set.insert(set.end(), kSetMagic, kSetMagic + sizeof kSetMagic);
    Put(set, static_cast<std::uint32_t>(walked.regions.size()));
    std::size_t index = 0, diff_at = 0;
    for (const WalkRegion &region : walked.regions) {
        Copy(set, list, region.header_at, region.header_size);
        for (const std::uint32_t page : region.pages) {
            const std::size_t length = PageLength(region, page);
            if (Needed(need, index++)) {
                if (diff.size() - diff_at < length) {
                    why = "the pages sent end early";
                    return false;
                }
                Copy(set, diff, diff_at, length);
                diff_at += length;
            } else {
                const auto *here = mine.Find(region, page);
                if (here == nullptr || here->second != length) {
                    why = "a page said to be here is not";
                    return false;
                }
                Copy(set, own, here->first, length);
            }
        }
    }
    for (const std::vector<SidePiece> &side : walked.sides) {
        std::uint64_t size = 0;
        for (const SidePiece &piece : side) {
            size += piece.length;
        }
        Put(set, size);
        for (const SidePiece &piece : side) {
            const SidePiece *here = Needed(need, index++) ? nullptr : mine.Find(piece);
            if (here == nullptr && (!Needed(need, index - 1) || diff.size() - diff_at < piece.length)) {
                why = Needed(need, index - 1) ? "the pages sent end early" : "a page said to be here is not";
                return false;
            }
            Copy(set, here != nullptr ? own : diff, here != nullptr ? here->at : diff_at, piece.length);
            diff_at += here != nullptr ? 0 : piece.length;
        }
    }
    if (diff_at != diff.size() || set.size() != head.size) {
        why = "the set built from the pages is sized otherwise";
        return false;
    }
    if (WholeHash(set) != std::pair(head.whole[0], head.whole[1])) {
        why = "the set built from the pages is not the giver's: its hash differs";
        return false;
    }
    return true;
}

bool SnapshotSince(const std::vector<unsigned char> &set, const std::vector<unsigned char> &base, std::vector<unsigned char> &since, std::size_t *pages,
                   std::size_t *differ) {
    std::vector<unsigned char> list, need, diff;
    if (!SnapshotPageList(set, list, pages) || !SnapshotPageNeed(list, base, need, pages, differ) || !SnapshotPageDiff(set, need, diff, differ)) {
        return false;
    }
    ListHead head;
    Walked   walked;
    if (!WalkList(list, head, walked)) {
        return false;
    }
    for (const WalkRegion &region : walked.regions) { // (a page is found by its place, and the whole set's hash judges what is built)
        std::fill_n(list.begin() + static_cast<std::ptrdiff_t>(region.bytes_at), region.pages.size() * kHash, static_cast<unsigned char>(0));
    }
    since.clear();
    Put(since, static_cast<std::uint32_t>(list.size()));
    Put(since, static_cast<std::uint32_t>(need.size()));
    for (const std::vector<unsigned char> *part : {&list, &need, &diff}) {
        since.insert(since.end(), part->begin(), part->end());
    }
    return true;
}

bool SnapshotAfter(const std::vector<unsigned char> &since, const std::vector<unsigned char> &base, std::vector<unsigned char> &set, std::string &why) {
    std::size_t   at = 0;
    std::uint32_t list_size = 0, need_size = 0;
    if (!Get(since, at, list_size) || !Get(since, at, need_size) || since.size() - at < std::size_t{list_size} + need_size) {
        why = "what differs does not read";
        return false;
    }
    const auto list_at = since.begin() + static_cast<std::ptrdiff_t>(at), need_at = list_at + list_size, diff_at = need_at + need_size;
    return SnapshotPageRebuild({list_at, need_at}, base, {need_at, diff_at}, {diff_at, since.end()}, set, why);
}

} // namespace coop::state
