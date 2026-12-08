// arrival_document.hpp: whether the document the game builds now is an arrival's (anchor.hpp MakeAnchor) or a save file's
// (DCO2-NEW-coop-s10-menu-ended-hand: what a menu has off its bag goes in the anchor by itself, and into a save by its bracket).
// Its own unit: players asks it, and needs nothing else of the anchor's. Jep, 2026-12-23.
#pragma once

namespace coop::state {

// Whether the document the game builds now is MakeAnchor's, no save's.
bool TakingAnchor();

// MakeAnchor's, around the one call that builds its document, however that ends. The scope is no argument: the game's own
// SaveSlotWriteAutosave (port/src/platform/memcard.cpp:2242) is between MakeAnchor and the image it builds, and takes none.
class ArrivalDocument {
public:
    ArrivalDocument();
    ~ArrivalDocument();
    ArrivalDocument(const ArrivalDocument &) = delete;
    ArrivalDocument &operator=(const ArrivalDocument &) = delete;
};

} // namespace coop::state
