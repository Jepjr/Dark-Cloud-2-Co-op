present: split screen's game side (plan.md stage 11): a view's copy of each picture its game shows, put into split's ring;
includes core, seam, split; the game only through game_api.hpp (Kazarov's renderer context, the clock). Reads and
writes no game state; only the window, which has no game, draws.
- split_view.cpp: DC2_SPLIT=<session>: offscreen on the real-time clock, every shown picture copied without waiting (DC1's K016
  readback on our own copies, fences waited by a thread of ours) and published (DCO-616's hold); its seams CoopSeamPresented,
  CoopSeamClockSet, CoopSeamRendererEnding.
  A copy the window started (DC2_SPLIT_VIEW) takes its pane's size, its controller (CoopSeamPadOpens) and the window's keys, and ends with it.
- split_window.cpp: DC2_SPLIT_WINDOW=<session>: the window itself, the exe with no game loaded (CoopSeamSplitWindow): it starts a game a pane,
  each past the first with its seat's own save folder (local-p<seat>; another while a running game has that: split TakeSeatFolder),
  takes the display settings any pane's player chose (split\display_set), lays the panes out (split\panes), draws each view's newest picture and the line between, and ends when the first pane's game does.
  A pane whose game gives no beat for 5 s keeps its last picture, darkened, with a box; one whose game ended by itself is black, with a box and the button that
  starts it again for the same player (pane-notes). A quit says Ring::Ending first, and its space goes to the others.
  A moment everyone in the window is in (split\moment) has one view across it, the other games running on unseen: MomentStep makes the change, there and back, on a dark
  picture or under a dip of 8 frames.
