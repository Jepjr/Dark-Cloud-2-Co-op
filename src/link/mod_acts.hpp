// mod_acts.hpp: another mod's acts as the lockstep's commands and back (state mod_door.hpp; link_tick.ipp says and takes them).
// Jep, 2026-12-21. Game-free, so mod-selftest.cpp takes an act from one copy to another through these very lines.
#pragma once

#include <vector>

#include "coop/session/command.hpp"
#include "coop/state/mod_values.hpp"

namespace coop::link {

static_assert(mods::kActBytes == session::kModActBytes, "a mod's act is one command");

inline void ModActsAsCommands(const mods::SaidActs &acts, std::vector<session::Command> &commands) {
    for (int i = 0; i < acts.count && i < mods::SaidActs::kMost; ++i) {
        const mods::SaidAct &act = acts.list[static_cast<std::size_t>(i)];
        commands.push_back(session::Make(session::ModCommand{act.id, act.size, act.bytes}));
    }
}

// Whether the command is a mod's act: taken then with the player's others (a sender says at most kMost a frame).
inline bool TakeModAct(const session::Command &command, mods::SaidActs &acts) {
    const std::optional<session::ModCommand> mod = session::AsMod(command);
    if (mod && acts.count < mods::SaidActs::kMost) {
        acts.list[static_cast<std::size_t>(acts.count++)] = mods::SaidAct{mod->id, mod->size, mod->bytes};
    }
    return mod.has_value();
}

} // namespace coop::link
