// build_id.hpp: which build this is, for the Hello (design-principles C5: build and release). Jep, 2026-12-09.
//   kRelease      the release a player names: build\version.txt's line in a release build (debug\build\build.ps1 -ReleaseBuild,
//                 DC1's Get-ReleaseVersion), "dev" in every other. build.ps1 writes its definition beside kBuildCommit's.
//   kBuildCommit  our repository's commit the build was made from (40 hex digits; "-dirty" after it for a -NoCopy build of
//                 uncommitted inputs). build.ps1 writes its one definition, port\src\coop\core\build_id.cpp, into each export:
//                 a build made without it does not link. The commit, not the exe's bytes: two PCs build the same source into
//                 exes that differ only by the build paths compiled in (m1a-samebin, 12-06), and those step alike.
#pragma once

namespace coop {

extern const char     kRelease[];
extern const char     kBuildCommit[];

} // namespace coop
