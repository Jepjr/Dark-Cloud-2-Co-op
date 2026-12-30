// model_texture_from.ipp: a picture that a model brings in its own file, asked of the port's own routines (texture_from.hpp): the last line of the
// port's model_assets.cpp (recipe 3151), as those are that file's own. Plain functions only, as texture_from.ipp. Jep, 2026-12-29.
#include "coop/state/texture_from.hpp"

namespace {

struct CoopModel {
    std::shared_ptr<model_assets::Document> document;
};

const model_assets::Document &CoopDocument(const void *model) {
    return *static_cast<const CoopModel *>(model)->document;
}

} // namespace

void *coop::state::PortModel(const std::string &source) {
    auto document = model_assets::Read(source);
    return new CoopModel{std::move(document)};
}

void coop::state::PortModelGone(void *model) {
    delete static_cast<CoopModel *>(model);
}

std::size_t coop::state::PortModelSets(const void *model) {
    return model_assets::Resources(CoopDocument(model)).at("texture_sets").size();
}

bool coop::state::PortModelExtent(const void *model, std::string_view reference, int &width, int &height) {
    model_assets::ImageExtent(CoopDocument(model), model_assets::ImageIndex(reference), width, height);
    return true;
}

void coop::state::PortModelEntries(const void *model, std::size_t set, const ModelExtent &extent, const PictureFrom &from, std::vector<texture_catalog::Entry> &out) {
    const model_assets::Document &document = CoopDocument(model);
    const auto                    kept = document.texture_sets.find(set);
    const bool                    has = kept != document.texture_sets.end() && kept->second;
    texture_catalog::Source       read;
    std::string                   error;
    if (!has && !texture_catalog::DecodeEmbeddedSet(model_assets::Resources(document).at("texture_sets").at(set).at("document"), document.relative, extent, read, error)) {
        return;
    }
    for (const texture_catalog::Entry &entry : has ? kept->second->entries : read.entries) {
        if (entry.type == "texture" && entry.name == from.name && entry.picture == from.picture && entry.block == from.group) {
            texture_catalog::Entry one = entry;
            out.push_back(std::move(one));
        }
    }
}

void *coop::state::PortModelImage(const void *model, const std::string &path) {
    return new model_assets::ImageSource(model_assets::ResolveImage(CoopDocument(model), model_assets::ImageIndex(path)));
}

void coop::state::PortModelImageGone(void *image) {
    delete static_cast<model_assets::ImageSource *>(image);
}

void coop::state::PortModelImageDecode(const void *image) {
    model_assets::SourcePixels(*static_cast<const model_assets::ImageSource *>(image));
}

void coop::state::PortModelImageAppend(const void *image, datapacks::DecodedTexture &decoded) {
    model_assets::AppendCanvas(*model_assets::SourcePixels(*static_cast<const model_assets::ImageSource *>(image)), decoded);
}

std::string coop::state::PortModelImageIdentity(const void *image) {
    return model_assets::SourceIdentity(*static_cast<const model_assets::ImageSource *>(image));
}
