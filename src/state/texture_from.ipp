// texture_from.ipp: see texture_from.hpp. The last line of the port's mg_texture.cpp (recipe 3150). Plain functions only: a type of ours in one of the library's
// templates would be a new global in the port's file (sizelint R4). Jep, 2026-12-29.
#include "coop/state/texture_from.hpp"

namespace {

struct CoopTaken {
    CatalogPixels pixels;
    bool          any = false; // (none: a canvas without any)
    int           width = 0, height = 0, bpp = 0;
};

// The table's name suffix for one enter (it is part of every name a picture is entered under).
struct CoopSuffix {
    mgCTextureManager &pool;
    std::string        was;
    CoopSuffix(mgCTextureManager &of, const std::string &suffix) : pool(of), was(dc2::text::View(of.name_suffix)) {
        dc2::text::Copy(pool.name_suffix, suffix);
    }
    ~CoopSuffix() {
        dc2::text::Copy(pool.name_suffix, was);
    }
};

} // namespace

bool coop::state::PortPictureFile(const mgCTexture *texture, PictureFrom &out) {
    const auto found = catalog_pixels.find(texture);
    if (found == catalog_pixels.end() || !found->second.record || found->second.record_source.empty()) {
        return false;
    }
    const texture_catalog::Entry &record = *found->second.record;
    out.source = found->second.record_source;
    out.name = record.name;
    out.picture = record.picture;
    out.group = record.block;
    return true;
}

// As EnterCatalog names an entry, before the suffix.
std::string coop::state::PortEntryName(const texture_catalog::Entry &entry) {
    return DecodeName(entry.name) + (entry.picture > 0 ? "#picture" + std::to_string(entry.picture) : std::string());
}

bool coop::state::PortPictureDecodes(const PictureSource &picture) {
    datapacks::DecodedTexture decoded;
    std::string               error;
    return DecodeWith(picture.decoder, *picture.entry, 0, decoded, error);
}

mgCTexture *coop::state::PortPictureEnter(mgCTextureManager &pool, int block, const PictureSource &picture, const std::string &suffix) {
    const CoopSuffix put(pool, suffix);
    return EnterCatalog(&pool, block, *picture.entry, picture.decoder, picture.identity, picture.source);
}

bool coop::state::PictureCanMove(const mgCTexture *texture) {
    const auto found = catalog_pixels.find(texture);
    if (found == catalog_pixels.end()) {
        return texture->image[0] == nullptr;
    }
    return found->second.levels.size() <= MG_TEXTURE_LEVEL_MAX && found->second.logical_levels.size() == found->second.levels.size();
}

void *coop::state::PortPictureTaken(const mgCTexture *texture) {
    auto *const taken = new CoopTaken;
    if (const auto found = catalog_pixels.find(texture); found != catalog_pixels.end()) {
        taken->pixels = std::move(found->second);
        taken->any = true;
    }
    taken->width = texture->width;
    taken->height = texture->height;
    taken->bpp = texture->bpp;
    return taken;
}

void coop::state::PortTakenGone(void *taken) {
    delete static_cast<CoopTaken *>(taken);
}

// EnterCatalog's own end, with pixels that are decoded and sampled already.
mgCTexture *coop::state::PortEnterTaken(mgCTextureManager &pool, int block, void *taken, const std::string &name) {
    CoopTaken       &one = *static_cast<CoopTaken *>(taken);
    const CoopSuffix none(pool, {});
    u_long128       *levels[MG_TEXTURE_LEVEL_MAX] = {};
    if (!one.any) { // (as the game enters a canvas: character.cpp _OUTLINE)
        return pool.EnterTexture(block, const_cast<char *>(name.c_str()), nullptr, one.width, one.height, one.bpp, nullptr, 0, 0);
    }
    for (std::size_t mip = 0; mip < one.pixels.logical_levels.size(); ++mip) {
        levels[mip] = reinterpret_cast<u_long128 *>(one.pixels.logical_levels[mip].data());
    }
    entering_catalog = true;
    mgCTexture *const texture = pool.EnterTexture(block, const_cast<char *>(name.c_str()), levels, one.width, one.height, 32, nullptr, 0, 0);
    entering_catalog = false;
    if (texture != nullptr) {
        catalog_pixels.insert_or_assign(texture, std::move(one.pixels));
        BindLogicalPixels(texture, catalog_pixels.at(texture));
        ResolveTexture(texture);
    }
    return texture;
}
