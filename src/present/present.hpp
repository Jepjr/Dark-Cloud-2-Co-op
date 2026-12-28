// present.hpp: the present module's face (README.md). Jep, 2026-12-20.
#pragma once

#include <string>

namespace coop::split {
class Ring;
}

namespace coop {

// split_view.cpp: this copy as a split screen view (DC2_SPLIT=<session>): the session's ring once its first picture was shown,
// and its view there; nullptr and -1 otherwise.
split::Ring *SplitViewRing();
int          SplitViewIndex();
// A copy with a window of its own becomes the first view of a ring it opens (hand_over.cpp): its place in the ring; its renderer turned
// offscreen, its pictures the ring's from then on (between two frames alone); and its place given up before that.
bool BecomeView(const std::string &session);
void GoOffscreen();
void LeaveView();

} // namespace coop
