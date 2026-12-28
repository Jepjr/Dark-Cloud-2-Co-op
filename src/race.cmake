# race.cmake: whether ChronicleTwo's fish race can be run (s11-fish-race-closed; src\view\race_closed.cpp). Jep, 2026-12-26.
# The pin's own gyorace.cpp answers, not a note: while sgLoopGyoRace is the stub that ends the program, view's race_closed.cpp is
# built with COOP_GYORACE_UNWRITTEN and the race host's entry is closed. Once upstream writes the loop the definition is gone
# and the race opens by itself. A pin with no such routine at all stops the build: somebody has to look.
set(coop_gyorace ${PORT_DIR}/object/subgame/gyorace.cpp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${coop_gyorace})
file(READ ${coop_gyorace} coop_gyorace_text)
if(coop_gyorace_text MATCHES "sgLoopGyoRace\\(SubGameInfo[^;{)]*\\)[ \t\r\n]*{[ \t\r\n]*Ps2Unimplemented")
    set_property(SOURCE ${PORT_DIR}/coop/view/race_closed.cpp APPEND PROPERTY COMPILE_DEFINITIONS COOP_GYORACE_UNWRITTEN)
elseif(NOT coop_gyorace_text MATCHES "sgLoopGyoRace\\(SubGameInfo[^;{]*{")
    message(FATAL_ERROR "race.cmake: ${coop_gyorace} has no sgLoopGyoRace: see src/view/race_closed.cpp")
endif()
