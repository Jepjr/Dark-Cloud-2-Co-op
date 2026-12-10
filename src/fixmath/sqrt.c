/* sqrt.c: sqrt and sqrtf by the SSE instructions, as musl's src/math/x86_64/sqrt.c and sqrtf.c do (README.md). Jep,
 * 2026-12-09. IEEE 754 defines the square root correctly rounded, so every x86-64 CPU gives the same bits; the game calls
 * these only for a negative or NaN argument (clang inlines sqrtsd and calls the function to set errno), and musl sets none. */
#include <math.h>

#if !defined(__x86_64__)
#error the game's math library is built for x86-64 only (fixmath.cmake)
#endif

double sqrt(double x)
{
	__asm__ ("sqrtsd %1, %0" : "=x"(x) : "x"(x));
	return x;
}

float sqrtf(float x)
{
	__asm__ ("sqrtss %1, %0" : "=x"(x) : "x"(x));
	return x;
}
