@echo off
rem Dark Cloud 2 Co-op: starts the game. The first time it asks for your own disc image and reads it (a few minutes). See play.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0launcher\play.ps1"
set rc=%errorlevel%
if not "%rc%"=="0" if not defined DC2_PLAY_TEST pause
exit /b %rc%
