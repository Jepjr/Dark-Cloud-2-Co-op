// ground_carry.hpp: Balance Valley's ground sinks and rises by the weight of what is built on it (editmap2.cpp CEditMap::GroundBalance), and who
// stands on it goes with it (valley-ground). Jep, 2026-12-29.
#pragma once

namespace coop {

// A load of a place begins (true) or ends (link CoopSeamLoadStart, CoopSeamLoadEnd; one may lie in another): a town's first weighing in it moves
// the ground from where its file has it to where it stood already, under nobody.
void GroundLoads(bool begins);

} // namespace coop
