// present.hpp: the present module's face (README.md). Jep, 2026-12-20.
#pragma once

namespace coop::split {
class Ring;
}

namespace coop {

// split_view.cpp: this copy as a split screen view (DC2_SPLIT=<session>): the session's ring once its first picture was shown,
// and its view there; nullptr and -1 otherwise.
split::Ring *SplitViewRing();
int          SplitViewIndex();

} // namespace coop
