/* ms_names.c: the Microsoft runtime's own names for functions the library has (README.md). Jep, 2026-12-09.
 * Rust's standard library on Windows calls hypot by the name _hypot (and hypotf by _hypotf), and a C file written for MSVC may
 * call _copysign, _nextafter or _logb: each is the standard function by another name, here the library's. */
#include <math.h>

double _hypot(double x, double y)
{
	return hypot(x, y);
}

float _hypotf(float x, float y)
{
	return hypotf(x, y);
}

double _copysign(double x, double y)
{
	return copysign(x, y);
}

double _nextafter(double x, double y)
{
	return nextafter(x, y);
}

double _logb(double x)
{
	return logb(x);
}
