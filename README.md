<div align="center">

# Dark Cloud 2 Co-op

[![Release](https://img.shields.io/github/v/release/Jepjr/Dark-Cloud-2-Co-op?style=flat-square)](https://github.com/Jepjr/Dark-Cloud-2-Co-op/releases)
[![Downloads](https://img.shields.io/github/downloads/Jepjr/Dark-Cloud-2-Co-op/total?style=flat-square)](https://github.com/Jepjr/Dark-Cloud-2-Co-op/releases)
[![ChronicleTwo](https://img.shields.io/badge/ChronicleTwo-d81b691-blue?style=flat-square)](https://github.com/TheMoonPeople/ChronicleTwo/commit/d81b691b00f38214c9a2bc49ad9d091a663b7807)
[![Disc](https://img.shields.io/badge/disc-PAL%20%7C%20USA-orange?style=flat-square)](#dark-cloud-2-co-op)
[![Platform](https://img.shields.io/badge/platform-Windows-lightgrey?style=flat-square)](#dark-cloud-2-co-op)
[![Players](https://img.shields.io/badge/players-2-green?style=flat-square)](#known-issues)

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/G0E62AMQIX)

</div>

---

Online co-op for Dark Cloud 2 (Dark Chronicle in Europe), for two players, on two PCs or in split screen on one. It is built on
[ChronicleTwo](https://github.com/TheMoonPeople/ChronicleTwo), the PC port that TheMoonPeople are making from their
decompilation of the game.

I think a lot of people have divisive opinions on Dark Cloud 2 but it's the one I played first and have nostalgia for. It lends itself better to co-op than Dark Cloud 1 since both characters are more developed than DC1s roster. It also has the most room for improvement since it has more systems that can be developed that have mixed criticisms.

## Features

<table>
<tr><td colspan="2" align="center" valign="top"><img src="https://github.com/user-attachments/assets/6f2966c3-9a03-4fd3-8e71-9d7b5f611a50" alt="fight" width="100%"><br>I fight on the same floor as my friend.</td></tr>
<tr><td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/15eee3fa-6b90-49a0-b5d1-091d5c16317e" alt="lobby" width="100%"><br>My friend joins with a code and makes a profile, and we each pick a hero and clothes.</td>
    <td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/22435057-9d2e-41ef-ba15-abddf7b84422" alt="items" width="100%"><br>I hand items straight into my friend's bag.</td></tr>
<tr><td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/c853c35f-ef6b-4b87-91cd-747a3c39547d" alt="swap" width="100%"><br>I ask to swap heroes, and we both change.</td>
    <td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/66db2849-3584-420d-8796-d90e4a9c064f" alt="revive" width="100%"><br>I pick my friend up with a Resurrection Powder.</td></tr>
<tr><td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/20cde4cb-72d8-487f-9a79-fe7aef011d80" alt="georama" width="100%"><br>I build a town with my friend at the same time.</td>
    <td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/b3d1486a-aafe-4e5e-9803-764cfdebf4f3" alt="two places" width="100%"><br>I run to a shop while my friend fights in a dungeon.</td></tr>
<tr><td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/4e84f249-e2b1-4454-ab34-b5b71f41cbeb" alt="spheda" width="100%"><br>I play Spheda with my friend, each with our own ball.</td>
    <td width="50%" align="center" valign="top"><img src="https://github.com/user-attachments/assets/75976da0-f279-46a0-ab2c-dd9acd1c499c" alt="fishing" width="100%"><br>I fish beside my friend, each with a rod.</td></tr>
</table>

- Go your own ways in one world. One of you can be walking around Palm Brinks while the other is down a dungeon floor, and you meet up again by going to the same place. Nobody waits while a friend opens a chest or talks to someone.
- Your friend can join a game you have already started.
- Play on one PC too: a second controller joins and the screen splits.
- One of you is Max and the other Monica, each with your own bag, menus and camera. Digging through your inventory doesn't pause anyone else.
- Fight through a floor side by side. What either of you uncovers goes on both maps, with your friend's arrow on it.
- Go down, and your friend can stand over you with a Resurrection Powder. A **!** over their head shows when they can.
- Swap heroes partway through a game if you both agree.
- Pass things to your friend straight from the Items page, or ask for something of theirs.
- Keep building in Sindain while your friend is off somewhere else, and they find the new parts standing when they walk back in. Or build together and see where your friend points, the part in their hand, and their brush, shovel and hammer.
- Fish or play Spheda at the same time, or on your own, with Monica as well as Max. Your aquarium and rod points stay yours.
- Inventions, the ideas behind them and key items count for both of you, whoever found them.

## Install

Version 0.2.0 is a proof of concept. Testing has been very light and hasn't gone very far into the game, so keep your own
copies of any saves you care about. It is meant for playing with people you trust.

You need Windows 10 or 11 (64-bit), a graphics card with Vulkan, and your own disc image: either the European disc
(SCES-51190), which has been shown to work best, or the USA disc (SCUS-97213). Everyone needs the same disc and the same
version of the mod. No game files are included.

1. Download the zip from the [Releases](https://github.com/Jepjr/Dark-Cloud-2-Co-op/releases) page and unzip it anywhere.
2. Run `Play Dark Cloud 2 Co-op.bat`.
3. The first time, it asks to download the game's tables and scripts from ChronicleTwo, about 27 MB. Type `y`, or type the
   path of a ChronicleTwo folder you already have at the same commit.
4. Choose your disc image. Reading it takes a few minutes and only happens once.

To update, close the game and copy the new download's `Dark Cloud 2 Co-op` folder over your old one. Keep a copy of
`saves` first: an older version cannot read everything a newer one saves.

Your saves, settings and logs stay in the mod's folder. The programs aren't signed, so if Windows says it protected your PC,
click **More info** and then **Run anyway**.

## Playing together

Choose **Multiplayer** on the title screen. The host picks **Host New Game** or **Host Continue** and the lobby shows a code.
Your friend picks **Join**, then **Code**, and types it in. In the lobby you each name a profile and pick a character, and your
profile keeps your bag in the host's save. In the lobby you see each hero in the clothes they wear: go down from your hero, and
left and right change the piece among those you own. The Lobby page during a game does the same.

A code has not been tried between two homes yet. Over the internet the sure way is a VPN such as Tailscale and **Join** by
**IP address**, which also works on a home network. If a code gets no answer, the host can press Select in the lobby and type
in the code on the friend's screen. While you host, the game asks your router to open its port; to stop that, put
`{ "netplay_upnp": false }` in `coop_settings.json` in the mod's folder.

**Join** > **Steam** lists the Steam friends who are hosting, so nobody types a code. Each of you first runs `Set up Steam.bat` in the
`launcher` folder once and has Steam open; the host turns Steam on in the lobby (Triangle, then Steam). It has not been tried between
two real accounts yet.

For split screen, press Start on a second controller in the lobby when it says so. During a game, open **Lobby** in
the game menu first.

**Quit Game**, the last row of the game menu, takes you back to the title. When a friend quits, everyone else plays on, in
split screen too; when the host quits, the game ends for everyone. If the host's game crashes or loses its connection, each friend is told and goes to the title. Quitting saves nothing: you go on from your last save or
autosave.

A friend on another version of the mod is told which version each of you has.

In the game, L3 asks to swap heroes. On the Items page, R1 turns to your friend's bag. In town, Select opens Georama.

If you go down in a dungeon, press Triangle to call for help; your friend revives you by pressing Cross beside you. A door with
a story scene still to come asks your friend first, and leaving a dungeon floor asks them whether to come along.

If your game closes or crashes, join your friend again from the title: you skip the lobby and are back as the same character,
with your bag as the host's game has it. If it closed on a dungeon floor and the host
is still on it, you come back beside them.

## Known issues

- If your game closes during the buggy chase, you wait in the lobby until the chase is over.
- On a Steam Deck the picture stops for about a tenth of a second when you open or leave the aquarium, and up to a third of a second when you change character while playing alone.

To report a problem, open an [issue](https://github.com/Jepjr/Dark-Cloud-2-Co-op/issues) and attach `log.txt` and the `logs`
folder from every player, and `saves\crashes` if the game closed.

## Plans

I'm already developing separately but compatibly the Monster Badge mod which will work to both improve the monster badge system and give room for players 3 and 4. I also want to make a separate Georama mod to improve town liveliness, personality, and impact.

## Building

The co-op code is in [`src/`](src) and the changes to ChronicleTwo are in [`recipes/`](recipes), 474 recipe files that the
build applies to its own copy of the port. 0.2.0 is built against ChronicleTwo `d81b691` (named in `upstream.pin`) with the
Kazarov commit that one carries, `584cd2e`. The build scripts and the 85 game tests, which run the game without a window, are not
in this repository, so you can't build it from here.

## Credits

ChronicleTwo and its engine, Kazarov, are by TheMoonPeople. I direct the project and the code is written with Claude Code. The
commit history here was tidied up from the working one. Up to 0.1.0, each commit holds its files as they were at that release;
since then, each commit holds the files as they were when that change was merged. A commit's author date is the day it was
merged.

If you'd like to support the project: [![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/G0E62AMQIX)

<sub>Dark Cloud 2 is © Sony Interactive Entertainment and Level-5. This is a fan project, not affiliated with either.</sub>
