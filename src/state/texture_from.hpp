// texture_from.hpp: where a picture of the game's table came from, and a picture entered from there, by the port's own routines (pictures-by-name).
// Answered by texture_sources.ipp (part of own_textures.cpp) out of the plain functions at the end here, which are the port's own files': no
// type, lambda or shared pointer of ours is made in them (sizelint R4). Jep, 2026-12-29.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class mgCTexture;
class mgCTextureManager;
namespace texture_catalog {
struct Entry;
}
namespace datapacks {
struct DecodedTexture;
}

namespace coop::state {

// The file a picture came from and its entry there: a picture document (.json), or a model that brings it (.gltf). The file's name is a path of the
// game's data, alike on every copy.
struct PictureFrom {
    std::string  source, name; // (the entry's name as the file writes it)
    std::int32_t picture = 0, group = 0;
};
// None: a picture of no file (a photo, a recoloured one, an outline's canvas).
std::optional<PictureFrom> PictureFromOf(const mgCTexture *texture);

// What one is entered from. No entry: this copy's data has none such, or (by what it says of its size and name) another.
struct PictureSource {
    std::shared_ptr<const texture_catalog::Entry> entry;
    std::string                                   source;
    // As the port's MgTextureImageDecoder and MgTextureImageIdentity (texture_runtime.hpp). No decoder: a document's.
    std::function<bool(const texture_catalog::Entry &, std::size_t, datapacks::DecodedTexture &, std::string &)> decoder;
    std::function<std::string(const texture_catalog::Entry &, std::size_t)>                                    identity;
};
// Asked on the game's thread alone, which the documents' registers belong to. `decode`: its pixels into the port's cache of them, on any thread.
PictureSource PictureSourceOf(const PictureFrom &from, const std::string &name, int width, int height, std::function<void()> &decode);
bool          ModelPicture(const PictureFrom &from, PictureSource &out, std::function<void()> &decode); // (a model's)
// Whether its pixels can be had: decoded here if no thread did it before.
bool PictureDecodes(const PictureSource &picture);
// Entered as its file's load does, under that full name, in the pool's next free slot. Null: it was not.
mgCTexture *PictureEnter(mgCTextureManager &pool, int block, const PictureSource &picture, const std::string &name);

// Whether a picture can go to another slot: its pixels are the port's own, or it has none (a canvas that is drawn into); taken out of its slot (which is to be given up next), and
// entered with them, edited pixels and all, in the pool's next free slot.
bool                  PictureCanMove(const mgCTexture *texture);
std::shared_ptr<void> PictureTaken(const mgCTexture *texture);
mgCTexture           *PictureEnterTaken(mgCTextureManager &pool, int block, const std::shared_ptr<void> &taken, const std::string &name);

// texture_from.ipp, the last line of the port's mg_texture.cpp (recipe 3150): what they ask is that file's own.
bool        PortPictureFile(const mgCTexture *texture, PictureFrom &out);
std::string PortEntryName(const texture_catalog::Entry &entry); // (as a load names it, before the pool's suffix)
bool        PortPictureDecodes(const PictureSource &picture);
mgCTexture *PortPictureEnter(mgCTextureManager &pool, int block, const PictureSource &picture, const std::string &suffix);
void       *PortPictureTaken(const mgCTexture *texture); // (given back by PortTakenGone)
void        PortTakenGone(void *taken);
mgCTexture *PortEnterTaken(mgCTextureManager &pool, int block, void *taken, const std::string &name);

// model_texture_from.ipp, the last line of the port's model_assets.cpp (recipe 3151). They throw as the port's own do.
using ModelExtent = std::function<bool(std::string_view, int &, int &, std::string &)>; // texture_catalog::ImageExtentResolver
void       *PortModel(const std::string &source); // (given back by PortModelGone)
void        PortModelGone(void *model);
std::size_t PortModelSets(const void *model);
bool        PortModelExtent(const void *model, std::string_view reference, int &width, int &height);
// The set's entries of that name, added. One the model has decoded already is asked; none is kept: that is the load's.
void PortModelEntries(const void *model, std::size_t set, const ModelExtent &extent, const PictureFrom &from, std::vector<texture_catalog::Entry> &out);
// One image. Found on the game's thread alone (its key is written into the document), its pixels on any. Given back by PortModelImageGone.
void       *PortModelImage(const void *model, const std::string &path);
void        PortModelImageGone(void *image);
void        PortModelImageDecode(const void *image);
void        PortModelImageAppend(const void *image, datapacks::DecodedTexture &decoded);
std::string PortModelImageIdentity(const void *image);

} // namespace coop::state
