# src

The co-op layer, in C++. One folder is one module, and `modules.toml` says which modules each may include: the list only points
downward, and the build checks it. The game reaches co-op only through the calls listed in `seam/seams.tsv`.

| Modules | What they do |
|---|---|
| `core`, `seam` | Shared small types; the doors between the game and co-op |
| `wire`, `transport`, `session` | Packets, sockets, and the lockstep session; no game code in them |
| `state` | The game's state as bytes, for a player who arrives |
| `players` | Each player's character, bag, menus and rules |
| `sync-items`, `sync-story`, `sync-world` | What players in different places share |
| `view`, `lobby`, `link` | What a player sees; joining; the session on the game's frame |
| `split`, `present` | Split screen (not offered in 0.1) |
| `mod-host` | Co-op's side of the door for other mods (`mods/door/door.hpp`); only in a build with a mod |
| `testhooks` | What the automated test runs drive and read |
| `fixmath` | The same math results on every PC (from musl and others, with their notices) |
| `helper` | The Steam helper (not offered in 0.1) |

Each folder's own `README.md` says what its files are for, where it has one.
