# Mods

Each folder is a mod of its own for ChronicleTwo, built into the game's program. None needs another, and none needs anything outside this folder.

- `door\`: one header, `door.hpp`. By it a mod says which of its values and acts must be alike on every screen that plays. It needs nothing else.
- `monster-badges\`: the monster badges as characters of their own.

A mod's folder holds `src\` (its code, included as `mods/<name>/<file>`), `recipes\` (its hooks in the game's files, each made on ChronicleTwo's own file) and its page.
