/* features.h: the two words of musl's src/include/features.h its math files use (README.md). Jep, 2026-12-09.
 * hidden: musl's internal symbols' visibility; a COFF executable exports nothing, so it is empty here. weak_alias: musl's
 * old names for a function (drem for remainder); none is wanted, so it makes nothing. */
#ifndef COOP_FIXMATH_FEATURES_H
#define COOP_FIXMATH_FEATURES_H

#define hidden
#define weak_alias(old, new)

#endif
