# state_layout.cmake: the fixed layout a raw copy of the state needs (s8-raw-copy; DC1's recipe 0002, DC_FIXED_LAYOUT). Jep, 2026-12-15.
# Two copies of one build hold the game's memory at one address: the exe at its own preferred base (0x140000000: above 4 GiB, as
# upstream's arena.cmake wants, so a pointer cut to 32 bits still faults) and each arena at an address made from its owner's place in
# the exe (Kazarov's arena.cpp ArenaPinLayout, above 16 TiB). upstream loads cmake\*.cmake in name order, so this comes after its
# arena.cmake, and lld takes the last of --dynamicbase and --disable-dynamicbase. The link map names every global's place and size:
# debug\build\snapregions.py makes the state's list (darkchronicle.snapregions) from it.
if(WIN32 AND TARGET darkchronicle)
    target_link_options(darkchronicle PRIVATE -Wl,--disable-dynamicbase -Wl,-Map=darkchronicle.map)
endif()
