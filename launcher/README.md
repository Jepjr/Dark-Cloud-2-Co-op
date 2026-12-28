# launcher

What a player runs from the download.

- `Play Dark Cloud 2 Co-op.bat` with `play.ps1`: on the first start it asks before fetching ChronicleTwo's scripts, asks for your
  disc image, reads it once, then starts the game.
- `upstream.ps1`: makes the game's tables and scripts from ChronicleTwo's archive at the pinned commit, and checks them.
- `THIRD-PARTY-NOTICES.txt`: the licences of what the download holds.
- `Set up Steam.bat` and `steam-setup.ps1`: only if you want to join through Steam. Asks first, then puts Valve's
  `steam_api64.dll` beside the game.
