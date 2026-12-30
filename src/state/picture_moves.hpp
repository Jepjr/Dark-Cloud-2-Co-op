// picture_moves.hpp: what a giver's pictures ask of this copy's picture table before a state goes in (pictures-by-name): the rule alone, no game
// in it (pictures_put.ipp does as it says; picture-moves-selftest.cpp plays it). DC1 made its pictures again from the table that came with the
// state (netplay_stateset.cpp PortTextureRebuildAfterApply). A picture is told by its slot and its key (own_textures.hpp TextureKey). Jep, 2026-12-29.
#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace coop::state {

// A key's own parts, "texture <name> <w>x<h>x<bpp> block <n>"; the name may have spaces. None: no such key.
struct KeyParts {
    std::string name;
    int         width = 0, height = 0, bpp = 0, block = -1;
};
inline std::optional<KeyParts> KeyPartsOf(std::string_view key) {
    constexpr std::string_view kHead = "texture ", kBlock = " block ";
    const std::size_t          block = key.rfind(kBlock);
    if (!key.starts_with(kHead) || block == std::string_view::npos || block <= kHead.size()) {
        return std::nullopt;
    }
    const std::size_t size = key.rfind(' ', block - 1);
    if (size == std::string_view::npos || size <= kHead.size()) {
        return std::nullopt;
    }
    KeyParts    out{.name = std::string(key.substr(kHead.size(), size - kHead.size()))};
    const char *at = key.data() + size + 1;
    const auto  number = [&](int &to, std::string_view after) { // (the number, then what follows it)
        const auto [end, wrong] = std::from_chars(at, key.data() + key.size(), to);
        if (wrong != std::errc{} || !std::string_view(end, static_cast<std::size_t>(key.data() + key.size() - end)).starts_with(after)) {
            return false;
        }
        at = end + after.size();
        return true;
    };
    if (!number(out.width, "x") || !number(out.height, "x") || !number(out.bpp, kBlock) || !number(out.block, "") || at != key.data() + key.size()) {
        return std::nullopt;
    }
    return out;
}

struct PoolPicture {
    std::uint64_t at = 0; // its slot
    std::string   key;
    bool          can = false; // here: its pixels can go to another slot; the giver's: it can be made here from its file
};

struct PictureMoves {
    struct Enter {
        std::size_t                  giver; // which of the giver's
        std::optional<std::uint64_t> from;  // the slot here whose pixels it takes; none: made from its file
    };
    std::vector<std::uint64_t> leaves;  // slots here given up, all of them before any enters
    std::vector<Enter>         enters;  // each into the giver's slot
    std::vector<std::size_t>   refused; // of the giver's: lacking here, and neither here in another slot nor to be made
};

// One that lies in its slot already stays. Of the rest here only what is in the way leaves: what holds a slot that is entered, what lies in another
// slot than the giver's, and any of the same name in the same block (the game takes such a one for the one entered: mg_texture.cpp EnterCatalog).
inline PictureMoves MovesFor(const std::vector<PoolPicture> &here, const std::vector<PoolPicture> &giver) {
    using Named = std::pair<std::string, int>;
    const auto named = [](const PoolPicture &one) {
        const std::optional<KeyParts> parts = KeyPartsOf(one.key);
        return parts ? Named{parts->name, parts->block} : Named{one.key, -1};
    };
    std::map<std::uint64_t, const PoolPicture *> by_slot;
    for (const PoolPicture &one : here) {
        by_slot[one.at] = &one;
    }
    std::map<Named, int>     names; // (two of one name in one block, one of them to be made: the game would find the first where the second is entered)
    std::vector<std::size_t> lacking;
    std::vector<std::uint64_t> stays;
    for (std::size_t i = 0; i < giver.size(); ++i) {
        ++names[named(giver[i])];
        const auto there = by_slot.find(giver[i].at);
        if (there != by_slot.end() && there->second->key == giver[i].key) {
            stays.push_back(giver[i].at);
        } else {
            lacking.push_back(i);
        }
    }
    std::sort(stays.begin(), stays.end());
    const auto                                      stay = [&](std::uint64_t at) { return std::binary_search(stays.begin(), stays.end(), at); };
    std::multimap<std::string, std::uint64_t> loose; // here in another slot
    for (const PoolPicture &one : here) {
        if (one.can && !stay(one.at)) {
            loose.emplace(one.key, one.at);
        }
    }
    PictureMoves               out;
    std::vector<std::uint64_t> slots; // that are entered, or moved from
    std::map<Named, int>       entered;
    for (const std::size_t i : lacking) {
        const auto from = loose.find(giver[i].key);
        if (from == loose.end() && (names[named(giver[i])] > 1 || !giver[i].can)) {
            out.refused.push_back(i);
            continue;
        }
        out.enters.push_back({i, from != loose.end() ? std::optional(from->second) : std::nullopt});
        slots.push_back(giver[i].at);
        ++entered[named(giver[i])];
        if (from != loose.end()) {
            slots.push_back(from->second);
            loose.erase(from);
        }
    }
    std::sort(slots.begin(), slots.end());
    for (const PoolPicture &one : here) {
        if (!stay(one.at) && (std::binary_search(slots.begin(), slots.end(), one.at) || entered.contains(named(one)))) {
            out.leaves.push_back(one.at);
        }
    }
    return out;
}

} // namespace coop::state
