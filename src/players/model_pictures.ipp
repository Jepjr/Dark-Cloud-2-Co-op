// model_pictures.ipp: a model's picture files read and decoded where the port keeps them, by the port's own routines (body_files.cpp's thread
// calls it), the last line of the port's model_assets.cpp (recipe 2400): those routines are that file's own. Jep, 2026-12-25.
#include "coop/seam/coop_seam.hpp"

// How many of the model's pictures are files of their own and are read now; one that cannot be read is left to the frame, which says why.
int CoopReadPictures(const std::filesystem::path &gltf) {
    int read = 0;
    try {
        const auto document = model_assets::Read(gltf);
        for (std::size_t index = 0; index < document->asset.images.size(); ++index) {
            // (a picture inside the model's file came with it; its key is written into the document, on the game's thread alone)
            if (model_assets::EmbeddedBytes(*document, index).reference.empty()) {
                continue;
            }
            try {
                int width = 0;
                int height = 0;
                model_assets::ImageExtent(*document, index, width, height);
                read += model_assets::SourcePixels(model_assets::ResolveImage(*document, index)) != nullptr ? 1 : 0;
            } catch (const std::exception &) {
            }
        }
    } catch (const std::exception &) {
    }
    return read;
}
