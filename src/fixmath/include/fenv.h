/* fenv.h: the <fenv.h> musl's lrint.c sees while the game's math library compiles (README.md). Jep, 2026-12-09.
 * Empty on purpose: with no FE_INEXACT, lrint takes musl's own plain branch (rint, then the conversion), so the library reads
 * and writes no floating-point status flag and imports nothing of the runtime's fenv. The flags never change a result. */
#ifndef COOP_FIXMATH_FENV_H
#define COOP_FIXMATH_FENV_H
#endif
