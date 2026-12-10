/* math.h: the <math.h> musl's files see while the game's math library compiles (README.md). Jep, 2026-12-09.
 * On the library's own include path only (fixmath.cmake: PRIVATE), never the game's or the layer's: they keep the toolchain's
 * math.h and reach these functions by its declarations, at the link. Here: the functions the library defines, with the
 * signatures the toolchain's math.h gives them (long is 32 bits on Windows), and the macros musl's files use, from the
 * compiler's builtins (each a bit test or a constant: no call and no CPU-dependent path). No errno: musl's math_errhandling
 * is MATH_ERREXCEPT. */
#ifndef COOP_FIXMATH_MATH_H
#define COOP_FIXMATH_MATH_H

#include <features.h> /* (as musl's math.h: remainder.c names weak_alias with this header alone) */

typedef float  float_t;
typedef double double_t;

#define HUGE_VALF   __builtin_huge_valf()
#define HUGE_VAL    __builtin_huge_val()
#define INFINITY    __builtin_inff()
#define NAN         __builtin_nanf("")

#define FP_NAN       0
#define FP_INFINITE  1
#define FP_ZERO      2
#define FP_SUBNORMAL 3
#define FP_NORMAL    4

#define FP_ILOGBNAN (-1-0x7fffffff)
#define FP_ILOGB0   FP_ILOGBNAN

#define MATH_ERRNO      1
#define MATH_ERREXCEPT  2
#define math_errhandling 2

#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, (x))
#define isinf(x)      __builtin_isinf(x)
#define isnan(x)      __builtin_isnan(x)
#define isnormal(x)   __builtin_isnormal(x)
#define isfinite(x)   __builtin_isfinite(x)
#define signbit(x)    __builtin_signbit(x)

#define M_PI_2 1.57079632679489661923 /* pi/2 */

double acos(double);
float  acosf(float);
double acosh(double);
float  acoshf(float);
double asin(double);
float  asinf(float);
double asinh(double);
float  asinhf(float);
double atan(double);
float  atanf(float);
double atan2(double, double);
float  atan2f(float, float);
double atanh(double);
float  atanhf(float);
double cbrt(double);
float  cbrtf(float);
double ceil(double);
float  ceilf(float);
double copysign(double, double);
float  copysignf(float, float);
double cos(double);
float  cosf(float);
double cosh(double);
float  coshf(float);
double exp(double);
float  expf(float);
double exp2(double);
float  exp2f(float);
double expm1(double);
float  expm1f(float);
double fabs(double);
float  fabsf(float);
double fdim(double, double);
float  fdimf(float, float);
double floor(double);
float  floorf(float);
double fma(double, double, double);
double fmax(double, double);
float  fmaxf(float, float);
double fmin(double, double);
float  fminf(float, float);
double fmod(double, double);
float  fmodf(float, float);
double frexp(double, int *);
float  frexpf(float, int *);
double hypot(double, double);
float  hypotf(float, float);
int    ilogb(double);
int    ilogbf(float);
double ldexp(double, int);
float  ldexpf(float, int);
long long llrint(double);
long long llrintf(float);
long long llround(double);
long long llroundf(float);
double log(double);
float  logf(float);
double log10(double);
float  log10f(float);
double log1p(double);
float  log1pf(float);
double log2(double);
float  log2f(float);
double logb(double);
float  logbf(float);
long   lrint(double);
long   lrintf(float);
long   lround(double);
long   lroundf(float);
double modf(double, double *);
float  modff(float, float *);
double nextafter(double, double);
float  nextafterf(float, float);
double pow(double, double);
float  powf(float, float);
double remainder(double, double);
float  remainderf(float, float);
double remquo(double, double, int *);
float  remquof(float, float, int *);
double rint(double);
float  rintf(float);
double round(double);
float  roundf(float);
double scalbln(double, long);
float  scalblnf(float, long);
double scalbn(double, int);
float  scalbnf(float, int);
double sin(double);
float  sinf(float);
double sinh(double);
float  sinhf(float);
double sqrt(double);
float  sqrtf(float);
double tan(double);
float  tanf(float);
double tanh(double);
float  tanhf(float);
double trunc(double);
float  truncf(float);

#endif
