// face_table.hpp: where a monster's face is, for face_draw.cpp: the numbers of the approved sheet (debug\build\monster_pictures.py FACES, CLOSER,
// OTHER). By the model's name. A model with no line is cut by the rule alone (face_draw.cpp), so one added later needs none. Jep, 2026-12-26.
#pragma once

namespace coop::faces {

// Two steps, in 196ths of a square: the head on the front view, then the face on the turned head. The middle and the half side.
struct FormCrop {
    const char *model;
    float       x, y, half;
    float       near_x, near_y, near_half;
};
inline constexpr FormCrop kFormCrops[] = {
    {"e201a", 80, 75, 38, 104, 102, 86}, // Sewer Rat
    {"e201b", 90, 78, 38, 104, 98, 88}, // Beach Rat
    {"e06a", 119, 48, 36, 118, 92, 76}, // Ram
    {"e201c", 88, 78, 38, 110, 98, 88}, // Castle Eater
    {"e206c", 90, 98, 28, 132, 108, 58}, // Rifle Wolf
    {"e63a", 98, 48, 38, 128, 88, 76}, // Savage Ram
    {"e201d", 85, 68, 42, 108, 104, 86}, // Death Mouse
    {"e206b", 91, 100, 28, 128, 104, 62}, // Red Fox
    {"e206d", 92, 95, 27, 126, 100, 62}, // Smiling Wolf
    {"e63b", 96, 45, 32, 106, 90, 88}, // Bandou
    {"e203a", 98, 60, 36, 112, 100, 88}, // Froggy
    {"e203b", 98, 60, 36, 112, 100, 88}, // Geron
    {"e203c", 98, 60, 36, 112, 100, 88}, // Gamal
    {"e72b", 112, 88, 42, 102, 90, 84}, // Moon Goyone
    {"e203d", 98, 60, 36, 112, 100, 88}, // Putos
    {"e24b", 118, 80, 46, 106, 94, 88}, // Mariner
    {"e216a", 100, 65, 62, 100, 90, 92}, // Himarra
    {"e216b", 102, 65, 62, 98, 90, 92}, // Balalla
    {"e216c", 100, 65, 64, 100, 90, 94}, // Stormflower
    {"e10c", 109, 50, 46, 110, 92, 82}, // Mallone
    {"e216d", 102, 65, 60, 100, 90, 92}, // Mandora
    {"e10d", 110, 45, 48, 106, 90, 78}, // Scarecrow
    {"e49a", 99, 50, 36, 98, 106, 84}, // Bomber Head
    {"e49b", 98, 52, 36, 102, 98, 84}, // Triple Cracker
    {"e49c", 102, 48, 36, 100, 98, 84}, // Danger Bomb
    {"e49d", 99, 47, 46, 98, 92, 96}, // Sweet Dynamite
    {"e207a", 96, 100, 60, 76, 84, 80}, // Baron Balloon
    {"e215a", 97, 100, 60, 74, 86, 80}, // Flotsam Balloon
    {"e207c", 98, 100, 60, 78, 84, 84}, // Count Balloon
    {"e05b", 100, 50, 24, 108, 92, 62}, // Guardia
    {"e207d", 96, 105, 60, 66, 74, 76}, // Duke Balloon
    {"e05c", 101, 67, 22, 104, 76, 74}, // Dark Keeper
    {"e221a", 95, 73, 38, 132, 104, 80}, // Spider Lady
    {"e221b", 97, 73, 38, 132, 104, 80}, // Shiva
    {"e221c", 97, 73, 38, 132, 104, 80}, // Spider Lady
    {"e26c", 96, 85, 32, 112, 80, 72}, // Miss Gourgon
    {"e221d", 97, 73, 38, 132, 104, 80}, // Bambamchoo
    {"e26d", 96, 102, 30, 112, 84, 74}, // Mrs. Gourgon
    {"e114a", 97, 60, 60, 122, 92, 78}, // Wind Gemron
    {"e112a", 97, 60, 60, 122, 92, 78}, // Ice Gemron
    {"e113a", 97, 62, 60, 122, 92, 78}, // Thunder Gemron
    {"e111a", 97, 62, 60, 122, 92, 78}, // Fire Gemron
    {"e115a", 97, 62, 60, 122, 92, 78}, // Holy Gemron
    {"e213a", 97, 58, 56, 124, 92, 88}, // Pixie
    {"e213b", 97, 58, 56, 124, 92, 88}, // Sylph
    {"e213c", 97, 58, 56, 124, 92, 88}, // Faerie
    {"e213d", 97, 58, 56, 124, 92, 88}, // Imp
    {"e03a", 92, 38, 36, 120, 62, 66}, // Skeleton Soldier
    {"e119a", 98, 34, 38, 102, 76, 82}, // Hornhead
    {"e01a", 95, 38, 36, 112, 92, 88}, // Master Jacket
    {"e27c", 78, 40, 36, 102, 90, 90}, // Whitebeard
    {"e01d", 95, 38, 36, 122, 66, 66}, // Rare Jacket
    {"e27d", 90, 35, 32, 106, 80, 74}, // Oyakata
    {"e45a", 111, 35, 38, 98, 96, 88}, // Club
    {"e46a", 104, 35, 38, 98, 92, 90}, // Diamond
    {"e44a", 100, 35, 46, 98, 96, 92}, // Heart
    {"e47a", 98, 62, 42, 98, 118, 78}, // Spade
    {"e48a", 100, 40, 48, 112, 90, 84}, // Joker
};

// A monster the rule cuts wrong: a model, or a family (its name without the last letter). The middle and half side in 196ths of the whole monster's
// square on the turned view (half 0: the rule's cut stays), its turn in degrees, and the action it is seen in and the moment of it.
struct HandCrop {
    const char *model;
    float       x, y, half;
    float       turn = 25.0f;
    const char *action = nullptr; // (nullptr: idle)
    float       moment = 0.3f;
};
inline constexpr HandCrop kHandCrops[] = {
    {"a_yellow", 110, 100, 45},
    {"atora_yellow", 110, 100, 45},
    {"atora_blue", 110, 100, 45},
    {"atora_red", 110, 100, 45},
    {"b01a_buggy", 98, 88, 88},
    {"b01a_macho", 100, 42, 46},
    {"b02a", 98, 98, 94},
    {"b05a", 107, 38, 31},
    {"b06a", 100, 48, 50},
    {"b07a", 128, 48, 40},
    {"b08a", 0, 0, 0, -5},
    {"b09a", 0, 0, 0, -5},
    {"b10a", 0, 0, 0, -5},
    {"b11a", 105, 48, 38},
    {"b12a", 98, 42, 42},
    {"b14a", 104, 64, 62},
    {"b16a_fire", 98, 98, 60},
    {"b17a", 96, 24, 22},
    {"e103", 146, 88, 57},
    {"e108", 115, 60, 42},
    {"e111", 132, 98, 58},
    {"e112", 132, 98, 58},
    {"e113", 132, 98, 58},
    {"e114", 132, 98, 58},
    {"e115", 132, 98, 58},
    {"e117", 98, 92, 50},
    {"e202", 91, 50, 42},
    {"e204d", 95, 60, 58},
    {"e206a", 107, 103, 46},
    {"m_e206a", 107, 103, 46},
    {"e208a_n", 92, 57, 44},
    {"e214", 126, 75, 64},
    {"e218", 87, 40, 44},
    {"e222", 106, 66, 64},
    {"e224", 108, 62, 64},
    {"e225", 107, 58, 58},
    {"e226", 110, 70, 60},
    {"e227", 98, 96, 94},
    {"e252", 82, 42, 42},
    {"e253", 76, 50, 42},
    {"e253e", 90, 72, 44},
    {"e25", 128, 118, 62},
    {"e27a", 92, 46, 42},
    {"e27b", 86, 48, 46},
    {"e33d", 95, 58, 58},
    {"e40", 85, 66, 58},
    {"e40c", 98, 78, 62},
    {"e440_jamming", 40, 50, 44},
    {"p00_04a", 40, 50, 44},
    {"e440_sourcer", 98, 98, 98},
    {"e50", 114, 42, 42},
    {"e60", 98, 46, 44},
    {"e75a", 80, 92, 60},
    {"e75b", 90, 112, 56},
    {"e77", 98, 98, 96},
    {"p00_23a", 148, 45, 44},
    {"polm", 98, 98, 94},
    {"p00_10a", 104, 110, 36, 25, "fire_missile", 0.5f},
};

} // namespace coop::faces
