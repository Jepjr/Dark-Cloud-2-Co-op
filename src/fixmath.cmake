# fixmath.cmake: the game's math library (src/fixmath, README.md there; design-principles D1, plan.md K13). Jep, 2026-12-09.
# musl 1.2.5's math, in C, made into one static library and linked through ct_options, as transport.cmake links ws2_32:
# every target that takes the port's objects (the game, its tests) gets it. It defines the C names the game, Luau and the
# Rust crates call (sin, cosf, atan2, pow, ...), and lld takes a name from the first library that has it: this one, before
# the runtime's import library the driver adds last. So the step's math is this code on every PC, never ucrtbase.dll's,
# which picks its code by the CPU (its FMA3 path gives other last bits). dllshape refuses an exe that still imports one.
# C files: the port's glob takes *.cpp only, so the library is never compiled as the layer's or the game's objects.
# Its options: its own include\ first (the math.h, fenv.h and features.h musl's files see; PRIVATE, never the game's),
# -fno-builtin (the compiler may not swap a call in it for itself), no LTO (the game's link cannot drop or rewrite it),
# -ffp-contract=off (no fused multiply-add), no -march (the x86-64 baseline, SSE2: it runs on any CPU the game runs on, and
# an instruction set changes no result of IEEE arithmetic), -w (musl's own text).
if(WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    enable_language(C)
    file(GLOB coop_fixmath_sources CONFIGURE_DEPENDS ${PORT_DIR}/coop/fixmath/*.c)
    add_library(coop_fixmath STATIC ${coop_fixmath_sources})
    target_include_directories(coop_fixmath BEFORE PRIVATE ${PORT_DIR}/coop/fixmath/include ${PORT_DIR}/coop/fixmath)
    target_compile_options(coop_fixmath PRIVATE -std=c11 -ffp-contract=off -fno-builtin -fno-lto -fno-fast-math
        -ffunction-sections -fdata-sections -w)
    target_link_libraries(ct_options INTERFACE coop_fixmath)
endif()
