# launcher

What a player runs from the download.

- `Play Dark Cloud 2 Co-op.bat` with `play.ps1`: on the first start it asks before fetching ChronicleTwo's scripts, asks for your
  disc image, reads it once, then starts the game.
- `Split screen.bat` starts through `play.ps1` too, so both find the disc's data in the same place.
- `upstream.ps1`: makes the game's tables and scripts from ChronicleTwo's archive at the pinned commit, and checks them.
- `THIRD-PARTY-NOTICES.txt`: the licences of what the download holds.
- `Split screen.bat`, `Set up Steam.bat` and `steam-setup.ps1`: for a later version. They are not in the download.
