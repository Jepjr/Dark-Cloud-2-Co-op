@echo off
rem Dark Cloud 2 Co-op: split screen, two players in one window on this PC. It starts one window, and in it a game for each player.
rem Two controllers: one each, in order. One controller: the second player's; the first plays on the keyboard.
rem The first player chooses Multiplayer and hosts or joins; the second presses Start at the title and comes along. Closing the window
rem ends both games. "Split screen.bat" stacked puts one player over the other; side by side without it. The disc's data: see play.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0play.ps1" -Split -Layout "%~1"
set rc=%errorlevel%
if not "%rc%"=="0" if not defined DC2_PLAY_TEST pause
exit /b %rc%
