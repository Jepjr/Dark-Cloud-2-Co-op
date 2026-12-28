sync-story: a story scene asks everyone before it starts (s9-ready-box; plan.md stage 9 task 6); core, wire, state, players, session, game_api.hpp.
DC1's answer: coop_worlds.cpp CoopWorldsStoryStartHeld, CoopWorldsReadyBox and PartSceneAsk over coop_ready.cpp.
- The decision is session\ready.hpp's table; this module owns the one there is (story_ready.cpp g_story), opens it and does what it came to.
- Asked now: a town's or house's door whose place has its story scene still to come (players\story_place.hpp), with anyone else in the place.
  The door event is judged once, as it has named its place and nobody has moved yet, and stands (StoryDoorHeld) until the decision.
- Not asked yet: a scene at a town's edge or gate, on a floor, behind a talk or an item.
- StoryFrame runs once for every frame the group takes, before the world's hold is judged: a place where everyone is asked is held, and
  the question is answered all the same. Every copy has the same frame's words, so every copy decides on the same frame.
- The words are commands (session kReady) and name the question by its number. The boxes and keys are view's (view\ready_box.cpp).
- Who goes in: the link's door (link\link_seams.ipp CoopSeamTownDoorTaken) by StoryGoes.
- With players in other places nothing starts: they are called (players\story_call.hpp). A yes takes its player there (YesWaysFrame, players\leave.cpp Follow),
  and what the starter asked for then begins by itself (BeginsFrame, players\leave.cpp BeginStart), whoever said yes going unasked. A starter who
  leaves the place it asked in drops it: the call ends, and who was asked is told.
