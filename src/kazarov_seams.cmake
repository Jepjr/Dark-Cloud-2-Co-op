# kazarov_seams.cmake: the include path a Kazarov unit with a seam call needs (recipes K1310 on), its own file alone. Jep, 2026-12-13.
# Kazarov's host units compile in ct_host, which has no ${PORT_DIR} among its include paths, so the one header a recipe
# includes, "coop/seam/coop_seam.hpp" (port/src/coop/seam, where build.ps1 puts src\seam), is found only through this; it is
# added after the unit's own paths, so no Kazarov header is ever shadowed. The seams' definitions are in the port's objects,
# which every target that takes ct_host's objects takes too (port/CMakeLists.txt).
set_property(SOURCE ${KZ_ROOT}/src/cpp/platform/input.cpp ${KZ_ROOT}/src/cpp/platform/arena.cpp ${KZ_ROOT}/src/cpp/platform/texture_catalog.cpp
    ${KZ_ROOT}/src/cpp/platform/audio.cpp ${KZ_ROOT}/src/cpp/gfx/renderer.cpp TARGET_DIRECTORY ct_host
    APPEND PROPERTY INCLUDE_DIRECTORIES ${PORT_DIR})
