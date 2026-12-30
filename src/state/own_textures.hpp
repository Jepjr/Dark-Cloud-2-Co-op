// own_textures.hpp: a player's own menu's textures in the game's one texture pool (DCO2-NEW-coop-s8-menu-return). Jep, 2026-12-16.
// The game enters its menu's textures in the world's pool (mg_texture.cpp mgTexManager) and stands the world meanwhile. Beside a
// player's own menu the world runs on, and that menu is open on one copy alone: its textures took the world's next free slots and
// name links there, so every world texture after it lay elsewhere than on the other copies, and no state went in (own_words.hpp).
// An own part is handed the pool's free slots (below the bodies' room) and links from their far end; at its end the world's free
// ones stand in their order as they did, so the world's next texture lands alike on every copy, a menu open or shut. The pool is one: a menu draws the world's
// textures by name as it does in the plain game. DC1's menu had textures of its own likewise (its set holds none of a menu's).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "coop/state/texture_from.hpp"

class mgCTexture;

namespace coop::state {

// Around an own part, on the copy that runs it alone (never a pass every copy runs: a hero change's textures are the world's).
// `bodies`: the blocks of the players' bodies in the world. A body that comes while the menu is open takes the highest free slots, alike on
// every copy (BodyTexturesIn), a menu's own among them: so a menu's begin below the room of kMaxPlayers bodies of the largest there.
void OwnTexturesIn(const std::vector<int> &bodies);
// What a part enters in one (new shoes, loaded by the menu that puts them on: menuchr.cpp MenuItemCharaDataLoadPack) is the world's, not the menu's: it goes in a state as the rest of the body does.
void OwnTexturesOut(const std::vector<int> &bodies);

// The pool's free slots and links from the lowest on, at every load's start and end of a linked copy (s9-meet): the game hands out the
// one freed last first, so a house gone into twice had its textures the other way round than on the copy of a player who went in
// once, and no state went in there. DC1's game takes the first empty slot from the table's start (port/src/game/texture.cpp:728).
void WorldTexturesInOrder();

// Around every load of a player's body (the game's own body at a place's start: CoopSeamBodyTexturesIn/Out; a further one's,
// LoadBody; one loaded as the giver's, LoadAs): its textures take the pool's free slots from their far end, and the world's free ones
// stand in their order after it (s9-texture-order). A texture lies in the free slot that is next as it is entered, and the state names
// textures by slot (own_words.cpp). A floor's load enters the game body, then the further bodies, then the floor's own textures, and a
// body that came in at a join was entered after all of these: so the floor's textures lay a body's count of slots off between a copy
// that loaded a body with the floor and one that loaded it into the running floor, and no state went in. Bodies from the far end leave
// the world's textures in the same slots on every copy, whoever's bodies came when; LoadBodiesAsGiver puts the bodies' run in the
// giver's order. DC1 moved each picture onto the state's entry of its name instead (DCO-333, PortMoveKeys): the port's registry is kept
// by the slot's address (port/src/render/mg_texture.cpp:965-979) and nothing moves an entry, so a texture is loaded into its slot.
// The far end is no room of a size: the bodies and the world take the one free list from its two ends, and meet only where the game's
// own pool is full. They nest.
void BodyTexturesIn();
void BodyTexturesOut();
bool BodyLoads(); // (between the two)

// Whether the pool's slot holds an own part's texture now.
bool OwnTexture(const mgCTexture *texture);

// The pool as it is without them, for a take: bytes that stand in for the live ones at `at` (the live pool is not touched).
struct Cover {
    const unsigned char       *at;
    std::vector<unsigned char> bytes;
};
std::vector<Cover> PoolWithoutOwn();
// After a put: the pool's slots are the giver's, none of them this copy's own.
void OwnTexturesGone();

// What a texture is, for "the same thing in the same slot": name, size, depth and block. A body's outline is named by a running count
// of every person this process has loaded (character.cpp _OUTLINE outline_num), so it says only how often its player went through a door
// (s9-meet), and has no pixels of a file: any outline of that block is the same thing.
std::string TextureKey(const mgCTexture &texture);

// The pool's order for a body loaded twice (players LoadBodiesAsGiver): its free slots, the next first; and, of a block loaded with
// the pool in that order, the order that gives each texture the slot the giver's copy of it has.
// The two loads are frames apart: OrderPool keeps each free slot at its turn, and a turn whose slot is held now takes one nobody has on the giver's copy (pool_turns.hpp).
struct GiverTexture;
std::vector<mgCTexture *> PoolOrder();
void                      OrderPool(const std::vector<mgCTexture *> &order, const std::vector<GiverTexture> &giver);
std::vector<mgCTexture *> OrderAsGiver(const std::vector<mgCTexture *> &order, int block, const std::vector<GiverTexture> &giver);
// The giver's textures of that block that are not in their slots here, the first told; none: empty.
std::string TexturesUnlike(int block, const std::vector<GiverTexture> &giver);

// The giver's pictures this copy lacks, or has in another slot (pictures-by-name): a picture of a place its player was in before stays in the
// table for as long as the game likes, so two copies that came to a place by different ways never had the same table, and loading that place
// again mended nothing. DC1 makes its pictures again from the table that came with the state (netplay_stateset.cpp:2118); so here, by the game's
// own routine, but in the put's frame alone: until then this copy plays on in its own world and draws its own.
// Ahead: those lacking are found in this copy's data a few a frame and decoded on a thread of its own; ready at once where none is.
struct PicturesAhead;
std::shared_ptr<PicturesAhead> PicturesAheadOf(const std::vector<GiverTexture> &giver);
std::vector<std::string>       PictureModels(const PicturesAhead &ahead); // the models that bring some of them: for the reader, before PicturesReady is asked
bool                           PicturesReady(PicturesAhead &ahead);
// What the put is to do, written nowhere yet, by what was found ahead (none: found now); none: nothing lacks, or not all of it can be made (then each is refused by name).
struct PictureDue {
    std::uint64_t              at; // the giver's slot
    std::string                name;
    int                        block;
    std::uint64_t              moved_from; // the slot here that has it, or 0: made from its file
    PictureSource              source;
    std::vector<std::uint64_t> leaves; // (the first one's: the slots given up before any enters)
};
std::vector<PictureDue> PicturesCheck(const std::vector<GiverTexture> &giver, const PicturesAhead *ahead);
// ... and done, just before the state's bytes go in: the table's words, free lists and links are the giver's right after.
void PicturesPut(const std::vector<PictureDue> &due);

// The giver's textures by slot, for a load that counts from its numbers (load_record.hpp TextureSlot; own_words.hpp LoadCountedFrom).
struct LoadRecord;
void SlotsAsGiver(const std::vector<GiverTexture> &giver, LoadRecord &record);

// After a body's whole load here: what the giver's block has under a name that load entered none of is left of a part taken off
// since (new shoes are loaded beside the old ones: menuchr.cpp:5305). No part worn draws it. Its slot is taken by a picture without
// pixels; the game's next load of that name finds it another picture and enters its own there (mg_texture.cpp EnterCatalog).
void StandInsFor(int block, const std::vector<GiverTexture> &giver);
bool StandIn(const mgCTexture &texture);

// A place's textures by name (s9-texture-map-jump). A texture takes the pool's next free slot as it is entered, so where a place's
// textures lie follows each copy's load history: a town reached by a map jump has its map's textures in the slots the map before freed,
// last freed first (editloop.cpp EditMapJump frees it inside the load), and one loaded fresh by a mode change has them in order behind
// the town's own (job 77080: the station's textures backwards on one copy, forwards on the other, the state refused). The place's load
// record carries its world textures by slot (WorldTextureSlots, at the record's end: none of a body's or an own menu's, nor a stand-in),
// and a load that counts from a group's record enters each texture named there into that slot (TexturesNamed, CoopSeamTextureEnters):
// the comer's textures lie where the stander's do, by whatever way each came. A texture the record does not name takes the highest
// free slot it names for nothing (a fresh load's card, nowload.cpp: out of the way of what the place enters next, from the lowest).
// A named slot that is held (a body's, an own menu's, another's): a CHECK line says what holds it, and the texture takes a slot named
// for nothing; the state's check then refuses as before. The same name entered twice takes the record's next slot of that name; a
// replacement in place keeps the game's slot (CoopSeamTextureReplaced). DC1 moved each picture onto the state's entry of its name
// (DCO-333); the port's registry is kept by the slot's address (mg_texture.cpp:965-1012), so a texture is entered into its slot.
// SceneGoes: a map jump's load begins. The scene before leaves its game objects' textures in the pool till their new ones enter, after the
// map, so a slot the record names for the map may still be theirs: such a block is given up when a named texture asks for its slot
// (s14-town-mode-memory). Its sky's go at once, with its map: a place with no sky of its own (map_info.sky_info 0) enters none, the game
// kept the old ones there undrawn (sceneevent.cpp DrawSky) where each copy's way had put them, and no state went in (later-chapters-rest).
struct LoadRecord;
struct TextureSlot;
void                     TexturesNamed(const LoadRecord *from); // a load's start (none: not counting from a record); its end, none
void                     SceneGoes();
std::vector<TextureSlot> WorldTextureSlots(std::uint16_t &pool);
// The free slots after a load, for the rows: how many, and the first 64 in the order they are handed out (what the place's arrival event
// and later entries take), "free=N next=<hash> held=<named slots found held in the load>".
std::string NextFreeSaid();

} // namespace coop::state
