// turn_pictures.ipp: the arena lifetime of every character's pictures (state arena_turns.ipp), the last line of the port's
// model_assets.cpp (recipe 2192): the map is that file's own. Jep, 2026-12-24.
#include "coop/seam/coop_seam.hpp"

void CoopTurnPictures(CoopValueFields &fields) {
    for (auto &[character, images] : model_assets::character_images) {
        for (auto &image : images) {
            fields.Lifetime(image.lifetime);
        }
    }
}
