/* atomic.h: the one thing musl's fma.c takes from musl's src/internal/atomic.h (README.md). Jep, 2026-12-09.
 * a_clz_64: the count of leading zero bits of a nonzero 64-bit value, as musl's generic one (fma.c calls it with r != 0). */
#ifndef COOP_FIXMATH_ATOMIC_H
#define COOP_FIXMATH_ATOMIC_H

#include <stdint.h>

static inline int a_clz_64(uint64_t x)
{
	return __builtin_clzll(x);
}

#endif
