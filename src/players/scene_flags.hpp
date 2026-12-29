// scene_flags.hpp: the save flags a talk's script turned for the scene it was about to go on in (event_slot.cpp, talk_end.ipp). Jep, 2026-12-29.
// A script marks such a scene in the save and then asks for its script, in the same resume (Palm Brinks' ticket) or in the next one (the camera of its first
// house): resumes that turn flags and change nothing else the save keeps. Where the talk is cut and that script never comes, those flags go back, or the scene
// is lost. A resume that gives or takes something marks that, and its flags stay.
// Game-free: built into debug\build\selftest\scene-flags-selftest.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace coop {

template <std::size_t kWords> struct SceneFlags {
    using Flags = std::array<std::uint32_t, kWords>;
    Flags last{}, before_last{}; // the flags each of the script's last two resumes turned, a bit each

    // After each resume: the flags round it, and whether it changed anything else the save keeps.
    constexpr void Resumed(const Flags &before, const Flags &after, bool more) {
        before_last = more ? Flags{} : last;
        for (std::size_t i = 0; i < kWords; ++i) {
            last[i] = more ? 0u : before[i] ^ after[i];
        }
    }
    // Whether that flag goes back as the script asked for does not come.
    constexpr bool Turned(std::size_t flag) const { return ((last[flag / 32] ^ before_last[flag / 32]) >> flag % 32 & 1u) != 0; }
};

} // namespace coop
