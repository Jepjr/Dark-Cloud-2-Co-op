// texture_sources.ipp: a picture's source found in this copy's data and entered from there (texture_from.hpp), out of the port's own routines
// (part of own_textures.cpp, included in place). Jep, 2026-12-29.

std::optional<coop::state::PictureFrom> coop::state::PictureFromOf(const mgCTexture *texture) {
    PictureFrom out;
    return PortPictureFile(texture, out) ? std::optional(std::move(out)) : std::nullopt;
}

coop::state::PictureSource coop::state::PictureSourceOf(const PictureFrom &from, const std::string &name, int width, int height, std::function<void()> &decode) {
    PictureSource out;
    if (from.source.ends_with(".gltf") || from.source.ends_with(".glb")) {
        if (!ModelPicture(from, out, decode)) {
            return {};
        }
    } else if (const texture_catalog::Source *const source = texture_catalog::Find(from.source); source != nullptr) {
        for (const texture_catalog::Entry &entry : source->entries) { // (two alike: the later is the one a load leaves)
            if (entry.type == "texture" && entry.name == from.name && entry.picture == from.picture && entry.block == from.group) {
                out.entry = std::make_shared<const texture_catalog::Entry>(entry);
            }
        }
        out.identity = [](const texture_catalog::Entry &of, std::size_t variant) { return datapacks::DecodeIdentity(of, variant); };
        decode = [entry = out.entry] {
            datapacks::DecodedTexture decoded;
            std::string               error;
            if (entry != nullptr && !entry->no_image) {
                datapacks::Decode(*entry, 0, decoded, error);
            }
        };
    }
    out.source = from.source;
    const std::string first = out.entry != nullptr ? PortEntryName(*out.entry) : std::string();
    const bool        same = out.entry != nullptr && out.entry->width == width && out.entry->height == height && name.starts_with(first) && name.size() < sizeof(mgCTexture::name) &&
                      name.size() - first.size() < sizeof(mgCTextureManager::name_suffix);
    return same ? out : PictureSource{};
}

bool coop::state::ModelPicture(const PictureFrom &from, PictureSource &out, std::function<void()> &decode) {
    try {
        const std::shared_ptr<void>         model(PortModel(from.source), PortModelGone);
        std::vector<texture_catalog::Entry> found;
        const ModelExtent                   extent = [&](std::string_view reference, int &width, int &height, std::string &failure) {
            try {
                return PortModelExtent(model.get(), reference, width, height);
            } catch (const std::exception &exception) {
                failure = exception.what();
                return false;
            }
        };
        for (std::size_t set = 0, sets = PortModelSets(model.get()); set < sets; ++set) {
            PortModelEntries(model.get(), set, extent, from, found);
        }
        // Two sets of one name: only where they are the same image.
        const auto paths = [](const texture_catalog::Entry &entry) {
            std::vector<std::string> all;
            for (const auto &variant : entry.variants) {
                for (const auto &level : variant.levels) {
                    all.push_back(level.path);
                }
            }
            return all;
        };
        if (found.empty() || std::any_of(found.begin(), found.end(), [&](const texture_catalog::Entry &entry) { return paths(entry) != paths(found.front()); })) {
            return false;
        }
        std::map<std::string, std::shared_ptr<void>> images; // by path, every variant's; each keeps the model's file
        for (const std::string &path : paths(found.front())) {
            if (!images.contains(path)) {
                images.emplace(path, std::shared_ptr<void>(PortModelImage(model.get(), path), PortModelImageGone));
            }
        }
        decode = [images] {
            for (const auto &[path, image] : images) {
                PortModelImageDecode(image.get());
            }
        };
        // As the port's EnterTextureSet enters one.
        out.entry = std::make_shared<const texture_catalog::Entry>(found.front());
        out.decoder = [images](const texture_catalog::Entry &entry, std::size_t variant, datapacks::DecodedTexture &decoded, std::string &failure) {
            try {
                decoded = {};
                if (entry.no_image) {
                    decoded.width = entry.width;
                    decoded.height = entry.height;
                    return true;
                }
                for (const auto &level : entry.variants.at(variant).levels) {
                    PortModelImageAppend(images.at(level.path).get(), decoded);
                }
                return true;
            } catch (const std::exception &exception) {
                failure = exception.what();
                return false;
            }
        };
        out.identity = [images](const texture_catalog::Entry &entry, std::size_t variant) {
            try {
                if (entry.no_image) {
                    return std::string("no image");
                }
                std::string identity = "levels";
                for (const auto &level : entry.variants.at(variant).levels) {
                    identity += '\n' + PortModelImageIdentity(images.at(level.path).get());
                }
                return identity;
            } catch (const std::exception &) {
                return std::string{};
            }
        };
        return true;
    } catch (const std::exception &) {
        return false; // (no such model here, or not as the peer says: refused by name)
    }
}

bool coop::state::PictureDecodes(const PictureSource &picture) {
    return picture.entry != nullptr && PortPictureDecodes(picture);
}

mgCTexture *coop::state::PictureEnter(mgCTextureManager &pool, int block, const PictureSource &picture, const std::string &name) {
    return PortPictureEnter(pool, block, picture, name.substr(PortEntryName(*picture.entry).size()));
}

std::shared_ptr<void> coop::state::PictureTaken(const mgCTexture *texture) {
    return {PortPictureTaken(texture), PortTakenGone};
}

mgCTexture *coop::state::PictureEnterTaken(mgCTextureManager &pool, int block, const std::shared_ptr<void> &taken, const std::string &name) {
    return PortEnterTaken(pool, block, taken.get(), name);
}
