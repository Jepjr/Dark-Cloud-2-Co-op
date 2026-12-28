// icon_sheet_pixels.ipp: a picture's recoloured copy made whole on co-op's reader thread (icon_sheets.ipp) by the port's own routines, the last
// line of the port's mg_texture.cpp (recipe 2563): those routines are that file's own. It looks at what it is handed alone: no texture of the
// game's, none of its tables. Jep, 2026-12-27.
void CoopRecolour(std::vector<std::vector<std::uint8_t>> &levels, std::vector<std::vector<std::uint8_t>> &logical, std::vector<std::vector<std::uint8_t>> &baseline,
                  std::uint32_t physical_width, std::uint32_t physical_height, int width, int height, int mode) {
    CatalogPixels pixels;
    pixels.levels = std::move(levels);
    pixels.width = physical_width;
    pixels.height = physical_height;
    RecolourPixels(pixels, static_cast<MgTextureColorMode>(mode));
    mgCTexture shape; // (one of our own, for its size alone: as EnterTexture gives it)
    shape.width = static_cast<short>(width);
    shape.height = static_cast<short>(height);
    shape.tex0.TW = Log2Ceil(width);
    shape.tex0.TH = Log2Ceil(height);
    MakeLogicalPixels(&shape, pixels);
    levels = std::move(pixels.levels);
    logical = std::move(pixels.logical_levels);
    baseline = std::move(pixels.baseline);
}
