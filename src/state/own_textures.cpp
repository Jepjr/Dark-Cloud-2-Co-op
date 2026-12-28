// own_textures.cpp: see own_textures.hpp. Jep, 2026-12-16.
#include "coop/state/own_textures.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

#include "coop/core/log_line.hpp"
#include "coop/core/max_players.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/load_record.hpp"
#include "coop/state/own_words.hpp"

namespace {

struct OwnSlot {
    const mgCTexture *texture;
    short             block; // (and its name: a slot that holds another since is the world's)
    std::string       name;
};

// A free list of the pool (its slots, its name links) as the world has it, kept while an own part has its own.
template <typename T>
struct Free {
    std::vector<T *> world, handed;
};

// LOCAL, lifetime: process. This copy's own textures in the pool, and of which pool.
struct OwnTextures {
    const mgCTexture    *pool = nullptr;
    std::vector<OwnSlot> slots;
    int                  depth = 0;  // own parts open, one in another (the icons' fill in a menu's part)
    bool                 in = false; // an own part runs, the free lists its own
    Free<mgCTexture>     textures;
    Free<mgTEXTURE_HASH> links;
};
OwnTextures g_own_textures;
std::vector<OwnSlot> g_stand_ins; // LOCAL, lifetime: process. The slots StandInsFor filled on this copy; those that hold another since go at its next call, so never more than the pool's slots.

constexpr char kOutline[] = "out_line2";

bool Live(const mgCTexture &texture) {
    return texture.block >= 0 && texture.name[0] != '\0';
}

std::string NameOf(const mgCTexture &texture) {
    return std::string(texture.name, strnlen(texture.name, sizeof texture.name));
}

// Whether the slot still holds the picture without pixels that was put there.
bool Stands(const OwnSlot &slot) {
    return slot.texture->image[0] == nullptr && slot.texture->block == slot.block && NameOf(*slot.texture) == slot.name;
}

// What is no own texture any more (the pool made again, a slot freed or used by the world since) is forgotten.
void Settle() {
    OwnTextures &own = g_own_textures;
    if (own.pool != mgTexManager.texture_buf) {
        own.slots.clear();
        own.pool = mgTexManager.texture_buf;
    }
    std::erase_if(own.slots, [](const OwnSlot &slot) { return !Live(*slot.texture) || slot.texture->block != slot.block || NameOf(*slot.texture) != slot.name; });
}

bool Own(const mgCTexture *texture) {
    return std::any_of(g_own_textures.slots.begin(), g_own_textures.slots.end(), [&](const OwnSlot &slot) { return slot.texture == texture; });
}

// The name links in use, an own texture's or the world's, sorted.
std::vector<const mgTEXTURE_HASH *> Links(bool own) {
    std::vector<const mgTEXTURE_HASH *> out;
    for (const mgTEXTURE_HASH *link : mgTexManager.hash_table) {
        for (; link != nullptr; link = link->next) {
            if (Own(link->texture) == own) {
                out.push_back(link);
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// The world's free list [used, most) read: an own texture the world itself freed stands in it twice (the game's push, and its place
// kept for it), and one the world took since is in use: each stays once, or goes, and the count in use follows.
template <typename T, typename Used>
std::vector<T *> WorldFree(T **stack, int &used, int most, const Used &in_use) {
    std::vector<T *> free;
    for (int i = most; i-- > used;) {
        if (std::find(free.begin(), free.end(), stack[i]) == free.end() && !in_use(stack[i])) {
            free.push_back(stack[i]);
        }
    }
    std::reverse(free.begin(), free.end());
    used = most - static_cast<int>(free.size());
    std::copy(free.begin(), free.end(), stack + used);
    return free;
}

// The world's free lists without what the world has in use.
void Worlds() {
    const auto worlds = Links(false);
    g_own_textures.textures.world = WorldFree(mgTexManager.texture_stack, mgTexManager.texture_num, mgTexManager.texture_max,
                                              [](const mgCTexture *texture) { return Live(*texture) && !Own(texture); });
    g_own_textures.links.world = WorldFree(mgTexManager.hash_stack, mgTexManager.hash_num, mgTexManager.hash_max,
                                           [&](const mgTEXTURE_HASH *link) { return std::binary_search(worlds.begin(), worlds.end(), link); });
}

template <typename T, typename Taken>
void Hand(Free<T> &list, T **stack, int &used, int most, const Taken &own) {
    list.handed.clear();
    std::copy_if(list.world.rbegin(), list.world.rend(), std::back_inserter(list.handed), [&](T *one) { return !own(one); });
    used = most - static_cast<int>(list.handed.size());
    std::copy(list.handed.begin(), list.handed.end(), stack + used);
}

// An own part's slots begin below the room further bodies take (BodyTexturesIn: the highest free ones): kMaxPlayers bodies of the largest
// that stands, half the free slots at most. Those of the room come last, the lowest first, so a full pool still serves the part.
void BelowBodies(Free<mgCTexture> &list, const std::vector<int> &bodies) {
    std::size_t largest = 0;
    for (const int block : bodies) {
        const mgCTextureBlock *const body = mgTexManager.GetTextureBlock(block);
        std::size_t                  count = 0;
        for (const mgCTexture *texture = body != nullptr ? body->texture : nullptr; texture != nullptr; texture = texture->next) {
            ++count;
        }
        largest = std::max(largest, count);
    }
    std::vector<mgCTexture *> far = list.world;
    std::sort(far.rbegin(), far.rend());
    const std::size_t room = std::min(coop::kMaxPlayers * largest, far.size() / 2);
    if (room == 0) {
        return;
    }
    const auto kept = std::stable_partition(list.handed.begin(), list.handed.end(), [&](const mgCTexture *slot) { return slot < far[room - 1]; });
    std::sort(kept, list.handed.end());
    std::copy(list.handed.begin(), list.handed.end(), mgTexManager.texture_stack + mgTexManager.texture_num);
}

// The world's list back. What the part freed of the world's (neither handed to it nor in the world's list) the world has free next, as
// the game's own push leaves it.
template <typename T>
void Back(Free<T> &list, T **stack, int &used, int most) {
    for (int i = most; i-- > used;) {
        if (std::find(list.world.begin(), list.world.end(), stack[i]) == list.world.end()) {
            list.world.insert(list.world.begin(), stack[i]);
        }
    }
    used = most - static_cast<int>(list.world.size());
    std::copy(list.world.begin(), list.world.end(), stack + used);
}

template <typename T>
std::vector<unsigned char> BytesOf(const T *at, int count) {
    const auto *from = reinterpret_cast<const unsigned char *>(at);
    return {from, from + static_cast<std::size_t>(count) * sizeof(T)};
}

// A chain in copied bytes with its own links gone: `head` the copied word that names the first, `next` the copied word after a live one.
template <typename T, typename Next, typename Is>
void Unlink(T **head, const Next &next, const Is &own) {
    for (T **word = head; *word != nullptr;) {
        if (own(*word)) {
            *word = *next(*word);
        } else {
            word = next(*word);
        }
    }
}

} // namespace

void coop::state::OwnTexturesIn(const std::vector<int> &bodies) {
    OwnTextures &own = g_own_textures;
    if (++own.depth > 1 || mgTexManager.texture_buf == nullptr) {
        return; // (no pool: the part's textures take the world's next slots, as the game's menu does)
    }
    Settle();
    const auto mine = Links(true);
    Worlds();
    Hand(own.textures, mgTexManager.texture_stack, mgTexManager.texture_num, mgTexManager.texture_max, Own);
    BelowBodies(own.textures, bodies);
    Hand(own.links, mgTexManager.hash_stack, mgTexManager.hash_num, mgTexManager.hash_max,
         [&](const mgTEXTURE_HASH *link) { return std::binary_search(mine.begin(), mine.end(), link); });
    own.in = true;
}

void coop::state::OwnTexturesOut(const std::vector<int> &bodies) {
    OwnTextures &own = g_own_textures;
    if (--own.depth > 0 || !own.in) {
        return;
    }
    own.in = false;
    if (own.pool != mgTexManager.texture_buf) {
        return; // (the pool was made again inside the part)
    }
    for (const mgCTexture *texture : own.textures.handed) {
        if (Live(*texture) && !Own(texture) && std::find(bodies.begin(), bodies.end(), texture->block) == bodies.end()) {
            own.slots.push_back({texture, texture->block, NameOf(*texture)});
        }
    }
    Back(own.textures, mgTexManager.texture_stack, mgTexManager.texture_num, mgTexManager.texture_max);
    Back(own.links, mgTexManager.hash_stack, mgTexManager.hash_num, mgTexManager.hash_max);
    for (OwnSlot &slot : own.slots) { // (an own slot freed and entered again inside the part)
        slot.block = slot.texture->block;
        slot.name = NameOf(*slot.texture);
    }
    Settle();
    Worlds(); // (a body's texture took a slot the world has free)
}

void coop::state::WorldTexturesInOrder() {
    const mgCTextureManager &pool = mgTexManager;
    if (pool.texture_stack == nullptr || pool.hash_stack == nullptr) { // (a load is the step's: never inside an own part)
        return;
    }
    std::sort(pool.texture_stack + pool.texture_num, pool.texture_stack + pool.texture_max);
    std::sort(pool.hash_stack + pool.hash_num, pool.hash_stack + pool.hash_max);
}

namespace {

// LOCAL, lifetime: one body's load (BodyTexturesIn to Out). The world's free slots as they stood as it began, in their order.
struct BodyHanding {
    int                       depth = 0;
    bool                      in = false;
    const mgCTexture         *pool = nullptr;
    std::vector<mgCTexture *> world;
    int                       most = 0; // the most textures one body's load has taken in this process (the check below)
    std::vector<mgCTexture *> before;   // the free slots as the outermost load began, sorted (what it took: slots)
    std::vector<OwnSlot>      slots;    // the slots bodies' loads took; one that holds another since goes at the next read (WorldTextureSlots)
};
BodyHanding g_body; // LOCAL, lifetime: process (each body's load sets it again; `most` grows for the process).

void NoteBodyStart() {
    const mgCTextureManager &pool = mgTexManager;
    g_body.before.assign(pool.texture_stack + pool.texture_num, pool.texture_stack + pool.texture_max);
    std::sort(g_body.before.begin(), g_body.before.end());
}

// What the outermost body load took: the slots free at its start and live, not free, at its end.
void NoteBodyEnd() {
    const mgCTextureManager  &pool = mgTexManager;
    std::vector<mgCTexture *> free(pool.texture_stack + pool.texture_num, pool.texture_stack + pool.texture_max);
    std::sort(free.begin(), free.end());
    for (mgCTexture *slot : g_body.before) {
        if (slot >= pool.texture_buf && slot < pool.texture_buf + pool.texture_max && !std::binary_search(free.begin(), free.end(), slot) && Live(*slot)) {
            g_body.slots.push_back({slot, slot->block, NameOf(*slot)});
        }
    }
    g_body.before.clear();
}

} // namespace

void coop::state::BodyTexturesIn() {
    BodyHanding             &body = g_body;
    const mgCTextureManager &pool = mgTexManager;
    if (++body.depth == 1 && pool.texture_stack != nullptr) {
        NoteBodyStart();
    }
    if (body.depth > 1 || pool.texture_stack == nullptr) {
        return;
    }
    if (!g_own_textures.in) { // (an own texture the world freed stands in the list twice: a body would be handed its slot twice)
        Settle();
        Worlds();
    }
    body.in = true;
    body.pool = pool.texture_buf;
    body.world.assign(pool.texture_stack + pool.texture_num, pool.texture_stack + pool.texture_max);
    std::vector<mgCTexture *> far = body.world;
    std::sort(far.begin(), far.end(), [](const mgCTexture *a, const mgCTexture *b) { return a > b; });
    std::copy(far.begin(), far.end(), pool.texture_stack + pool.texture_num);
    const int free = pool.texture_max - pool.texture_num;
    if (body.most > 0 && free < kMaxPlayers * body.most) {
        coop::LogLine("state: CHECK the texture pool has %d free slots as a body loads, under %d players' bodies of %d each\n", free, kMaxPlayers, body.most);
    }
}

void coop::state::BodyTexturesOut() {
    BodyHanding       &body = g_body;
    mgCTextureManager &pool = mgTexManager;
    if (body.depth == 1 && pool.texture_stack != nullptr) {
        NoteBodyEnd();
    }
    if (--body.depth > 0 || !std::exchange(body.in, false) || pool.texture_stack == nullptr || body.pool != pool.texture_buf) {
        return; // (the pool made again inside the load: its own order)
    }
    std::vector<mgCTexture *> free(pool.texture_stack + pool.texture_num, pool.texture_stack + pool.texture_max), sorted = free, world;
    std::sort(sorted.begin(), sorted.end());
    std::vector<mgCTexture *> before = body.world;
    std::sort(before.begin(), before.end());
    for (mgCTexture *slot : free) { // (one the load freed of its own, as the game's push leaves it: next)
        if (!std::binary_search(before.begin(), before.end(), slot)) {
            world.push_back(slot);
        }
    }
    for (mgCTexture *slot : body.world) {
        if (std::binary_search(sorted.begin(), sorted.end(), slot)) {
            world.push_back(slot);
        }
    }
    std::copy(world.begin(), world.end(), pool.texture_stack + pool.texture_num);
    const auto menus = std::count_if(before.begin(), before.end(), [&](const mgCTexture *slot) { return Own(slot) && !std::binary_search(sorted.begin(), sorted.end(), slot); });
    if (menus > 0) {
        coop::LogLine("state: CHECK a body's load took %d slots of this copy's own open menu's textures\n", static_cast<int>(menus));
    }
    body.most = std::max(body.most, static_cast<int>(body.world.size()) - static_cast<int>(free.size()));
}

void CoopSeamBodyTexturesIn() {
    coop::state::BodyTexturesIn();
}

void CoopSeamBodyTexturesOut() {
    coop::state::BodyTexturesOut();
}

bool coop::state::OwnTexture(const mgCTexture *texture) {
    return g_own_textures.pool == mgTexManager.texture_buf && Own(texture);
}

std::vector<coop::state::Cover> coop::state::PoolWithoutOwn() {
    Settle();
    if (g_own_textures.slots.empty()) {
        return {};
    }
    const mgCTextureManager &pool = mgTexManager;
    Cover textures{reinterpret_cast<const unsigned char *>(pool.texture_buf), BytesOf(pool.texture_buf, pool.texture_max)};
    Cover blocks{reinterpret_cast<const unsigned char *>(pool.blocks), BytesOf(pool.blocks, pool.block_max)};
    Cover fixed{reinterpret_cast<const unsigned char *>(&pool.fix_block), BytesOf(&pool.fix_block, 1)}; // (the pool's manager goes with the state)
    Cover links{reinterpret_cast<const unsigned char *>(pool.hash_buf), BytesOf(pool.hash_buf, pool.hash_max)};
    Cover heads{reinterpret_cast<const unsigned char *>(pool.hash_table), BytesOf(pool.hash_table, MG_TEXTURE_HASH_SIZE)};
    auto *const texture = reinterpret_cast<mgCTexture *>(textures.bytes.data());
    auto *const block = reinterpret_cast<mgCTextureBlock *>(blocks.bytes.data());
    auto *const link = reinterpret_cast<mgTEXTURE_HASH *>(links.bytes.data());
    const auto  next_texture = [&](const mgCTexture *live) { return &texture[live - pool.texture_buf].next; };
    const auto  next_link = [&](const mgTEXTURE_HASH *live) { return &link[live - pool.hash_buf].next; };
    for (int i = 0; i < pool.block_max; ++i) {
        const bool had = block[i].texture != nullptr;
        Unlink(&block[i].texture, next_texture, Own);
        if (had && block[i].texture == nullptr) { // (the menu's alone: as the game's DeleteBlock leaves a block)
            const mgCTextureBlock empty;
            std::memcpy(static_cast<void *>(&block[i]), static_cast<const void *>(&empty), sizeof empty);
        }
    }
    Unlink(&reinterpret_cast<mgCTextureBlock *>(fixed.bytes.data())->texture, next_texture, Own);
    auto *const head = reinterpret_cast<mgTEXTURE_HASH **>(heads.bytes.data());
    for (int i = 0; i < MG_TEXTURE_HASH_SIZE; ++i) {
        Unlink(&head[i], next_link, [](const mgTEXTURE_HASH *live) { return Own(live->texture); });
    }
    mgCTexture empty;
    empty.Initialize();
    for (const OwnSlot &slot : g_own_textures.slots) {
        std::memcpy(static_cast<void *>(&texture[slot.texture - pool.texture_buf]), static_cast<const void *>(&empty), sizeof empty);
    }
    std::vector<Cover> out;
    for (Cover *const one : {&textures, &blocks, &fixed, &links, &heads}) {
        out.push_back(std::move(*one));
    }
    return out;
}

void coop::state::OwnTexturesGone() {
    if (g_own_textures.pool == mgTexManager.texture_buf && !g_own_textures.slots.empty()) {
        coop::LogLine("state: %zu textures of this copy's own were in the pool as another's state went in, the first %s\n", g_own_textures.slots.size(),
                      g_own_textures.slots[0].name.c_str());
    }
    g_own_textures.slots.clear();
}

namespace {

std::string Unnumbered(const std::string &name) {
    return name.starts_with(kOutline) ? std::string(kOutline) : name;
}

std::string KeyOf(const std::string &name, int width, int height, int bpp, int block) {
    char line[120];
    std::snprintf(line, sizeof line, "texture %s %dx%dx%d block %d", Unnumbered(name).c_str(), width, height, bpp, block);
    return line;
}

} // namespace

std::string coop::state::TextureKey(const mgCTexture &texture) {
    return KeyOf(NameOf(texture), texture.width, texture.height, texture.bpp, texture.block);
}

std::vector<mgCTexture *> coop::state::PoolOrder() {
    const mgCTextureManager &pool = mgTexManager;
    return pool.texture_stack != nullptr ? std::vector<mgCTexture *>(pool.texture_stack + pool.texture_num, pool.texture_stack + pool.texture_max) : std::vector<mgCTexture *>{};
}

void coop::state::OrderPool(const std::vector<mgCTexture *> &order) {
    const std::vector<mgCTexture *> now = PoolOrder();
    std::vector<mgCTexture *>       free = now, named = order, spare, out;
    std::sort(free.begin(), free.end());
    std::sort(named.begin(), named.end());
    std::copy_if(now.begin(), now.end(), std::back_inserter(spare), [&](mgCTexture *slot) { return !std::binary_search(named.begin(), named.end(), slot); });
    auto next = spare.begin();
    for (mgCTexture *slot : order) {
        if (std::binary_search(free.begin(), free.end(), slot)) {
            out.push_back(slot);
        } else if (next != spare.end()) {
            out.push_back(*next++);
        }
    }
    out.insert(out.end(), next, spare.end());
    std::copy(out.begin(), out.end(), mgTexManager.texture_stack + mgTexManager.texture_num);
}

std::vector<mgCTexture *> coop::state::OrderAsGiver(const std::vector<mgCTexture *> &order, int block, const std::vector<GiverTexture> &giver) {
    std::vector<mgCTexture *> out = order;
    const mgCTextureBlock *const loaded = mgTexManager.GetTextureBlock(block);
    for (const mgCTexture *texture = loaded != nullptr ? loaded->texture : nullptr; texture != nullptr; texture = texture->next) {
        const std::string key = TextureKey(*texture);
        const auto        turn = std::find(order.begin(), order.end(), texture); // (entered as the pool's n-th)
        const auto        there = std::find_if(giver.begin(), giver.end(), [&](const GiverTexture &one) { return one.key == key; });
        if (turn == order.end() || there == giver.end()) {
            continue;
        }
        mgCTexture *const wanted = reinterpret_cast<mgCTexture *>(static_cast<std::uintptr_t>(there->at));
        const auto        slot = std::find(out.begin(), out.end(), wanted);
        if (slot != out.end()) {
            std::iter_swap(out.begin() + (turn - order.begin()), slot);
        } else { // (another body's still: free once that one lies in its own slots)
            out[static_cast<std::size_t>(turn - order.begin())] = wanted;
        }
    }
    return out;
}

void coop::state::SlotsAsGiver(const std::vector<GiverTexture> &giver, LoadRecord &record) {
    const mgCTextureManager &pool = mgTexManager;
    record.pool = static_cast<std::uint16_t>(pool.texture_max);
    record.textures.clear();
    const auto first = reinterpret_cast<std::uintptr_t>(pool.texture_buf);
    for (const GiverTexture &one : giver) {
        char name[sizeof(mgCTexture::name)] = {};
        int  width = 0, height = 0, bpp = 0, block = 0;
        if (one.at < first || (one.at - first) % sizeof(mgCTexture) != 0 || (one.at - first) / sizeof(mgCTexture) >= static_cast<std::size_t>(pool.texture_max) ||
            std::sscanf(one.key.c_str(), "texture %31s %dx%dx%d block %d", name, &width, &height, &bpp, &block) != 5) {
            continue;
        }
        record.textures.push_back({static_cast<std::uint16_t>((one.at - first) / sizeof(mgCTexture)), static_cast<std::int16_t>(block), static_cast<std::uint16_t>(width),
                                   static_cast<std::uint16_t>(height), static_cast<std::uint8_t>(bpp), name});
    }
}

std::string coop::state::TexturesUnlike(int block, const std::vector<GiverTexture> &giver) {
    const std::string of = " block " + std::to_string(block);
    std::string       first;
    int               count = 0;
    for (const GiverTexture &one : giver) {
        if (!one.key.ends_with(of)) {
            continue;
        }
        const auto *const slot = reinterpret_cast<const mgCTexture *>(static_cast<std::uintptr_t>(one.at));
        const auto *const pool = mgTexManager.texture_buf;
        const bool        in = pool != nullptr && slot >= pool && slot < pool + mgTexManager.texture_max;
        const std::string here = in && Live(*slot) ? TextureKey(*slot) : "nothing";
        if (here != one.key && ++count == 1) {
            first = one.key + ", here " + here;
        }
    }
    return count > 0 ? std::to_string(count) + " textures, the first " + first : std::string();
}

void coop::state::StandInsFor(int block, const std::vector<GiverTexture> &giver) {
    const auto named = [&](const std::string &name) {
        const mgCTextureBlock *const loaded = mgTexManager.GetTextureBlock(block);
        for (const mgCTexture *texture = loaded != nullptr ? loaded->texture : nullptr; texture != nullptr; texture = texture->next) {
            if (NameOf(*texture) == name) {
                return true;
            }
        }
        return false;
    };
    std::erase_if(g_stand_ins, [](const OwnSlot &slot) { // (the pool may have been made again since)
        const auto *const pool = mgTexManager.texture_buf;
        return pool == nullptr || slot.texture < pool || slot.texture >= pool + mgTexManager.texture_max || !Stands(slot);
    });
    for (const GiverTexture &one : giver) {
        char                   name[sizeof(mgCTexture::name)] = {};
        texture_catalog::Entry entry;
        int                    of = -1;
        if (std::sscanf(one.key.c_str(), "texture %31s %dx%dx%d block %d", name, &entry.width, &entry.height, &entry.bpp, &of) != 5 || of != block || entry.bpp != 32 || named(name) ||
            std::string(name).starts_with(kOutline)) {
            continue;
        }
        std::vector<mgCTexture *> order = PoolOrder();
        const auto                slot = std::find(order.begin(), order.end(), reinterpret_cast<mgCTexture *>(static_cast<std::uintptr_t>(one.at)));
        if (slot == order.end()) {
            continue; // (taken here: TexturesUnlike tells it)
        }
        std::iter_swap(order.begin(), slot);
        OrderPool(order);
        entry.type = "texture";
        entry.name = name;
        entry.no_image = true;
        entry.variants.resize(1);
        if (const mgCTexture *const entered = MgTextureEnterCatalog(&mgTexManager, block, entry); entered != nullptr) {
            g_stand_ins.push_back({entered, entered->block, NameOf(*entered)});
            coop::LogLine("state: %s is left of a part taken off since on the giver's copy: a picture without pixels stands in its slot\n", one.key.c_str());
        }
    }
}

bool coop::state::StandIn(const mgCTexture &texture) {
    return std::any_of(g_stand_ins.begin(), g_stand_ins.end(), [&](const OwnSlot &slot) { return slot.texture == &texture && Stands(slot); });
}

// ---- a place's textures by name (own_textures.hpp TexturesNamed, s9-texture-map-jump) ----

namespace {

// LOCAL, lifetime: one load that counts from a group's record (TexturesNamed to its end). The record's textures, in its order.
struct NamedList {
    bool                                  on = false;
    std::uint16_t                         pool = 0;
    std::vector<coop::state::TextureSlot> textures;
    std::vector<bool>                     named; // by slot: some texture of the record lies there
    int                                   held = 0, said = 0;
    bool                                  pool_unlike = false;
};
// LOCAL, lifetime: process. The list of the load under way; a replacement in place's next entry (CoopSeamTextureReplaced: it takes
// the slot just freed); the named slots found held in the last load that counted from a record (NextFreeSaid).
struct Named {
    NamedList list;
    bool      keep_next = false;
    int       held_last = 0;
    // The blocks of the scene before that a map jump's load gives up only as their new ones enter, after the map (editloop.cpp:2368
    // LoadGameObject's 0xA4), and that nothing has entered yet in this load (SceneGoes to the record's end).
    std::vector<int> leaving;
};
Named g_named; // LOCAL, lifetime: process (its list made anew at each load's start).

bool BodySlot(const mgCTexture *texture) {
    return std::any_of(g_body.slots.begin(), g_body.slots.end(), [&](const OwnSlot &slot) { return slot.texture == texture; });
}

constexpr int kGameObjects = 0xA4, kSky = 169; // (editloop.cpp:2368, :871)

// A named slot held by the scene before, which this load gives up later: its block is given up now, as the game does it.
bool GivenUp(mgCTextureManager &pool, std::uint16_t slot) {
    const mgCTexture &holder = pool.texture_buf[slot];
    const int         block = holder.block;
    const auto        left = std::find(g_named.leaving.begin(), g_named.leaving.end(), block);
    if (!Live(holder) || left == g_named.leaving.end() || Own(&holder) || BodySlot(&holder)) {
        return false;
    }
    g_named.leaving.erase(left);
    coop::LogLine("state: block %d of the scene before is given up now: it held slot %u, which the record names\n", block, slot);
    pool.DeleteBlock(block);
    return true;
}

// What holds a named slot, for its CHECK line.
std::string Holder(const mgCTexture &texture) {
    if (!Live(texture)) {
        return "nothing, yet it is not in the free list";
    }
    return coop::state::TextureKey(texture) + (Own(&texture) ? ", this copy's own menu's" : BodySlot(&texture) ? ", a body's" : "");
}

} // namespace

void coop::state::TexturesNamed(const LoadRecord *from) {
    if (from == nullptr) {
        g_named.held_last = g_named.list.on ? g_named.list.held : 0;
        g_named.leaving.clear();
    }
    g_named.list = {};
    if (from == nullptr || from->textures.empty() || !SlotsOnce(*from)) {
        return;
    }
    g_named.list.on = true;
    g_named.list.pool = from->pool;
    g_named.list.named.assign(from->pool, false);
    g_named.list.textures = from->textures;
    for (const TextureSlot &one : from->textures) {
        g_named.list.named[one.slot] = true;
    }
}

void coop::state::SceneGoes() {
    g_named.leaving = {kGameObjects};
    for (int block = kSky; mgTexManager.texture_buf != nullptr && block < kSky + 4; ++block) {
        mgTexManager.DeleteBlock(block);
    }
}

std::vector<coop::state::TextureSlot> coop::state::WorldTextureSlots(std::uint16_t &pool) {
    const mgCTextureManager &textures = mgTexManager;
    pool = 0;
    if (textures.texture_buf == nullptr || textures.texture_max <= 0 || static_cast<std::size_t>(textures.texture_max) > kMostPoolSlots) {
        return {};
    }
    Settle();
    std::erase_if(g_body.slots, [&](const OwnSlot &slot) {
        return slot.texture < textures.texture_buf || slot.texture >= textures.texture_buf + textures.texture_max || !Live(*slot.texture) ||
               slot.texture->block != slot.block || NameOf(*slot.texture) != slot.name;
    });
    pool = static_cast<std::uint16_t>(textures.texture_max);
    std::vector<TextureSlot> out;
    for (int i = 0; i < textures.texture_max; ++i) {
        const mgCTexture &texture = textures.texture_buf[i];
        const std::string name = Unnumbered(NameOf(texture));
        if (!Live(texture) || Own(&texture) || BodySlot(&texture) || StandIn(texture) || name.size() > kMostTextureName || texture.width <= 0 || texture.height <= 0) {
            continue;
        }
        out.push_back({static_cast<std::uint16_t>(i), texture.block, static_cast<std::uint16_t>(texture.width), static_cast<std::uint16_t>(texture.height),
                       static_cast<std::uint8_t>(texture.bpp), name});
    }
    return out;
}

std::string coop::state::NextFreeSaid() {
    const mgCTextureManager &pool = mgTexManager;
    if (pool.texture_stack == nullptr) {
        return "free=0 next=0 held=0";
    }
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (int i = pool.texture_num; i < std::min(pool.texture_max, pool.texture_num + 64); ++i) {
        hash = (hash ^ static_cast<std::uint64_t>(pool.texture_stack[i] - pool.texture_buf)) * 0x100000001b3ull;
    }
    char line[96];
    std::snprintf(line, sizeof line, "free=%d next=%016llx held=%d", pool.texture_max - pool.texture_num, static_cast<unsigned long long>(hash), g_named.held_last);
    return line;
}

void CoopSeamTextureReplaced(mgCTextureManager *manager, const mgCTexture *) {
    g_named.keep_next = manager == &mgTexManager;
}

void CoopSeamTextureEnters(mgCTextureManager *manager, const char *name, int width, int height, int bpp, int block) {
    using namespace coop::state;
    mgCTextureManager &pool = mgTexManager;
    if (manager != &pool || std::exchange(g_named.keep_next, false)) {
        return; // (another pool; or a replacement in place: its materials hold that slot)
    }
    if (!g_named.list.on || name == nullptr || pool.texture_stack == nullptr || pool.texture_num >= pool.texture_max || g_body.depth > 0 || g_own_textures.in) {
        return; // (a body's or an own menu's take their own ends)
    }
    if (pool.texture_max != g_named.list.pool) { // (the place's loop has not made its pool yet: what it enters goes with the pool)
        if (!std::exchange(g_named.list.pool_unlike, true)) {
            coop::LogLine("state: the record's textures are of a pool of %d slots, this one has %d: entered as the game hands them till it is made again\n", g_named.list.pool, pool.texture_max);
        }
        return;
    }
    g_named.list.pool_unlike = false;
    std::erase(g_named.leaving, block); // (its new ones enter: the game has given the old ones up)
    mgCTexture **free = pool.texture_stack + pool.texture_num, **const end = pool.texture_stack + pool.texture_max;
    mgCTexture **chosen = end;
    const std::vector<std::uint16_t> listed = SlotsNamed(g_named.list.textures, {0, static_cast<std::int16_t>(block), static_cast<std::uint16_t>(width),
                                                                                static_cast<std::uint16_t>(height), static_cast<std::uint8_t>(bpp), Unnumbered(name)});
    if (!listed.empty()) {
        const auto look = [&] {
            free = pool.texture_stack + pool.texture_num;
            for (const std::uint16_t slot : listed) {
                chosen = std::find(free, end, pool.texture_buf + slot);
                if (chosen != end) {
                    break;
                }
            }
        };
        look();
        if (chosen == end && std::any_of(listed.begin(), listed.end(), [&](std::uint16_t slot) { return GivenUp(pool, slot); })) {
            look();
        }
        if (chosen == end) { // (each slot of that name held: a CHECK line, the first said)
            const std::uint16_t first = listed.front();
            ++g_named.list.held;
            if (++g_named.list.said <= 8) {
                coop::LogLine("state: CHECK %s is named to slot %u, which holds %s: it takes a slot named for nothing\n", KeyOf(name, width, height, bpp, block).c_str(), first, Holder(pool.texture_buf[first]).c_str());
            }
        }
    }
    if (chosen == end) { // (named for nothing: the highest free slot the record names to no texture)
        for (mgCTexture **at = free; at != end; ++at) {
            if (!g_named.list.named[static_cast<std::size_t>(*at - pool.texture_buf)] && (chosen == end || *at > *chosen)) {
                chosen = at;
            }
        }
    }
    if (chosen != end) {
        std::iter_swap(free, chosen);
    }
}
