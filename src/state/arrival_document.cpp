// arrival_document.cpp: see arrival_document.hpp. Jep, 2026-12-23.
#include "coop/state/arrival_document.hpp"

namespace coop::state {
namespace {

// LOCAL, lifetime: tick (set and read inside one MakeAnchor call; none nests: one thread, one document a call).
bool g_taking_anchor = false;

} // namespace

bool TakingAnchor() {
    return g_taking_anchor;
}

ArrivalDocument::ArrivalDocument() {
    g_taking_anchor = true;
}

ArrivalDocument::~ArrivalDocument() {
    g_taking_anchor = false;
}

} // namespace coop::state
