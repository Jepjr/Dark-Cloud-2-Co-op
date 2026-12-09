@echo off
rem Dark Cloud 2 Co-op: sets up what Steam joins need (Valve's steam_api64.dll beside the game), asking first; No by default.
rem Only when you run it: the launcher and the game never download or install anything. See steam-setup.ps1 beside this file.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0steam-setup.ps1"
set rc=%errorlevel%
if not defined DC2_STEAM_SETUP_ANSWERS pause
exit /b %rc%
