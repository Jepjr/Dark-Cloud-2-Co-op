@echo off
rem Dark Cloud 2 Co-op: split screen, two players in one window on this PC. It starts one window, and in it a game for each player.
rem Two controllers: one each, in order. One controller: the second player's; the first plays on the keyboard.
rem The first player chooses Multiplayer and hosts; the second presses Start at the title and joins. Closing the window ends both games.
rem "Split screen.bat" stacked puts one player over the other; side by side without it. The disc is USA, or PAL when only that is there.
setlocal
set DC2_SPLIT_WINDOW=new
set DC2_SPLIT_LAYOUT=%~1
set DC2_RENDER_THREAD=off
set mod=%~dp0..
set data=%mod%\..\..\usa\data
if not exist "%data%\" set data=%mod%\..\..\pal\data
if not exist "%mod%\darkchronicle.exe" (
  echo The game was not found in the folder above this one.
  pause
  exit /b 1
)
start "" /d "%mod%" "%mod%\darkchronicle.exe" --data "%data%" --save "%mod%\saves"
