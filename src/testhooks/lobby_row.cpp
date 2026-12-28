// lobby_row.cpp: the lobby rows' two copies (debug\test\tests\test_lobby.py; s7-lobby, mockup 6). Jep, 2026-12-09. Test hook
// only: with DC2_LOBBY_ROW unset nothing here runs, and the copies play as players do (their pads from the row's input).
//   DC2_LOBBY_ROW=1          the row is on: a host listens on loopback alone (lobby SetHostLoopbackChoice: two copies on one
//                            PC, no firewall question), and the lines below are written
//   DC2_LOBBY_TYPED=<text>   what Join's name entry screen gives when answered Yes (view SetJoinTypedChoice: an input script
//                            types no text); "<t1>,<t2>": each copy its own, an empty one none (the entry starts as a player's)
//   DC2_LOBBY_TYPED_FILE=<path>  the same, read from the file once it is there (the host's code, which the row learns from
//                            the host's line while the copies run)
//                            "<path>,<path>": one after the other, each read once (a row that joins twice: "typed read 2")
//   DC2_LOBBY_STUN=<127.0.0.1:port>  a STUN server of the row's own on this PC: each copy's lobby asks it for its internet address
//                            (link SetStunServerChoice; with none, a row's copy asks nobody)
//   DC2_LOBBY_FRIEND_FILE=<path>  the friend's code this copy, hosting or playing as the host, is given once the file is
//                            there, as its screen will give it (lobby TakeFriendCode)
//   DC2_LOBBY_CLIPBOARD=<path>  this copy's clipboard is that file's line (view SetClipboardChoice), read again as it changes: its Ctrl+V, pressed
//                            by the row as key:Left_Ctrl key:V, pastes it on a code's name entry; with no file yet it is empty. "row: lobby
//                            typed frame=<f> clipboard" as it is read, the same event as DC2_LOBBY_TYPED_FILE's
//   DC2_LOBBY_QUIT_FILE=<path>  this copy's player quits the game (link::Quit, the step of the menu's Quit Game row) once its
//                            session's link is open and the file is in its folder: "row: lobby quit frame=<f>"; the file's
//                            word is "quit" ("quit <copy>": that copy alone, of a split screen's, each time the file is there); "leave": its link closes as a closed window's does (link::Close, a plain leave: the others
//                            play on), the copy left in its place: "row: lobby leave frame=<f>"; "outvoted": it leads, and is put out to catch
//                            up as every other player has quit (link::OutvotedForTest, s14-outvoted-alone): "row: lobby outvoted frame=<f>";
//                            "cable": its cable out 3 s, both ways (link::CutForTest): "row: lobby cable frame=<f>"
//   DC2_LOBBY_PACED=1        from its first session's link on the copy runs on the real-time clock, as a player's game (headless runs
//                            flat out: a host a thousand frames on by the time its joiner's load ends, and the two copies apart
//                            by what either waits in real time: the word "The host quit")
//   DC2_LOBBY_PACED=lobby    ... and already from the copy's first lobby (a room of its own or a joined one): a row that stays in
//                            the lobby and gives the other copy a margin of frames
//   DC2_LOBBY_WAIT_PACED=<c> copy c runs on the real-time clock until its DC2_LOBBY_TYPED_FILE is read, as a player's copy waits for a
//                            friend's address (s8-drop-in: flat out, a joiner spent its whole row at its title while its host played
//                            ninety paced frames); then flat out again, to its link (DC2_LOBBY_PACED)
//   DC2_LOBBY_PROFILE=<n1,n2> what a profile's name entry gives on copy 1, 2, ... (view SetProfileTypedChoice)
//   DC2_LOBBY_MORE_MONSTERS=<c>  copy c plays with More monsters on (the port's ConfigChange, as its Game page stores it, into
//                            the copy's own config.json): its Hello differs from the host's on a step setting
//   DC2_LOBBY_EXTRA_PACK=<c>  copy c's Hello names one datapack more than the game mounted (a folder of its own
//                            with one document the disc lacks, told by the datapacks seam at the title's first frame): its Hello differs on the
//                            datapacks, which refuse a join (a step setting's value no longer does: s7-host-settings)
//   DC2_LOBBY_SCRIPTS_LATE=<c>:<n>  copy c's own scripts stay unread for its Hello until n frames after its host answered its
//                            join's ask, or, whichever copy it is, until scripts-go.txt is in its folder (a slow disk's order,
//                            no load): "row: lobby scripts frame=<f> held", "... let go"
//   DC2_LOBBY_SAY=<c>:<f>:<h> copy c (a joiner), at its frame f, says Ready on hero h as its screen's Cross says it (lobby
//                            SetMine), whatever the room it heard last: a Cross in flight while another seat's Ready on h
//                            reaches the host first ("row: lobby said frame=<f> hero=<h> ready=1")
//   DC2_LOBBY_THIRD=<c>:<f>  copy c, from its frame f, asks the host it joined as a third copy would (two copies, always:
//                            no third game copy): the joiner's own ask (link HelloAsk, this copy's Hello) from another port of
//                            its range, then once its Hello is the same, the joiner's say every 20 frames (an unnamed seat,
//                            choosing), as link's joiner side says it, and each room the host says back judged as the joiner's
//                            room is (lobby NoSeatWords): "row: lobby third frame=<f> hello same=<0|1>", "row: lobby third
//                            frame=<f> seat=<the room's yours> words=<its words, line feeds as '/'; - none>" (when it changes);
//                            a room with no seat ends its asking, as a joiner's room ends
//   DC2_LOBBY_ROOM=<n1,n2>   the room as the lobby's Start leaves it, on each copy from its start: seat c named nc with hero
//                            c - 1, ready, begun, each a new profile named to players as Start names it; copy 1 its host, the others its joiners, a copy past the names in no room (a row whose copies are linked at a
//                            moment, DC2_LINK_ROW, not through the lobby: the game menu's Multiplayer row opens on it)
//   DC2_LOBBY_DIE=<c>:<f>    copy c ends at its frame f with no word (std::_Exit: no exit handler; its exit code 0, so the
//                            harness takes it for no crash), as a crashed or killed copy: "row: lobby die frame=<f>" first
//   DC2_LOBBY_CLOSE=<c>:<f>  copy c's session closes at its frame f, once its link is open (link::Close: every orderly end of a
//                            linked copy, as Quit Game will: s7-leave-release): "row: lobby close frame=<f> held=<0|1>"
//   DC2_LOBBY_GUESTS=<n1,n1!,n2>  players nobody plays, in the host's lobby for its pictures: a step each time DC2_LOBBY_GUEST_FILE is there (which
//                            is then gone): a new name takes the next seat, on a hero in turn; a name with ! is ready; with - its seat is open again
//   DC2_LOBBY_SHOT_FILE=<path>  this copy's picture once the file is there, which is then gone: a row writes it again for the next (at a moment of the group's, never at a frame it guesses)
//   DC2_LOBBY_SHOT=<c>:<f>   copy c's picture as its frame f ends, in its own folder as shot-<f>.png: "row: lobby shot frame=<f> ok=<0|1>"
//   DC2_LOBBY_PADS<c>=<script>  copy c's presses on lobby events, never on a guess at another copy's pace (DC1 coop-sixticks:
//                            coop-anchors, PressDue): an input script (platform\input_script.hpp) with "@event <regex>" lines,
//                            installed over the copy's --input. The lines before the first anchor are at the copy's frames; at
//                            an anchor the script waits (its last lines held) until those lines are pressed and the lobby shows
//                            it: the regex found in "<kind> <words>" of the line of a kind this copy says now (title, window,
//                            join, host, room, screen, menu, costume, place, typed, internet, code, reach: the lines below without "row: lobby" and
//                            frame=). The frames after it count from there (0: the next frame). "row: lobby anchor frame=<f>
//                            n=<k>" as the k-th happens (a copy waiting says nothing: its next anchor is the one after). "row:
//                            lobby typed frame=<f> read" once DC2_LOBBY_TYPED_FILE is read (a row writes that file when the
//                            other copy is ready for this one: the anchor "typed read")
// Lines (DC2_ROW_LOG): "row: lobby player-host every=<0|1>" once at the start (where a player's copy, not a row's, would
// host: 1 every address; s7-pt1-crash); then each when what it says changes: "row: lobby title frame=<f> level=<top|multiplayer|join|friends> row=<r>
// plates=<words|...> boxes=<x,y,w,h;...> entry=<0 none|1 address|2 code|3 profile> start=<the text the entry opened with; - none>" (what the title's last frame drew:
// "(game)" a game row's own cell; the name entry open from it), "row: lobby window
// frame=<f> box=<x,y,w,h> words=<the window's words, line feeds as '/'>" (w 0: none), "row: lobby join frame=<f> stage=<s>
// asks=<n> host=<address|->", "row: lobby host frame=<f> wanted=<0|1> at=<address|-> code=<code|->", "row: lobby internet
// frame=<f> asking=<0|1> own=<code|-> strict=<0|1> friend=<code|-> stage=<none|connecting|answered|joined> port=<DC1's line for
// its port; - none>" (lobby internet.hpp, what a screen will read), "row: lobby room
// frame=<f> role=<none|host|joiner> seat=<n> mine=<profile>,<new 0|1>,<hero>,<ready 0|1> seats=<state:name:hero|...> start=<0|1>
// begun=<0|1> profiles=<the room's list, a,b> loaded=<0|1 Host Continue's save held> refused=<this copy's
// Readies refused> names=<each player's shown name, players ShownName: the start's profile or Player <n>, a|b|...>", "row: lobby place frame=<f> loop=<the
// mode> map=<its map>" (the game's mode and map as they change), "row: lobby screen frame=<f> row=<r> words=<profile>|<hero> dim=<0|1> seats=<words|...> plate=<line>
// window=<words> tabs=<boxes> bars=<boxes> seatboxes=<boxes> windowbox=<box> mode=<m> phase=<p> wait=<w> choices=<n> panel=<0|1> states=<boxes>
// title=<Select Character|Select Costume> titlebox=<box> tabletters=<texels of a word in the tabs' plate> headerbox=<box> header=<the host's second line; - none>" (what the lobby's last frame drew; the Select Costume screen's mode, load phase and
// wait; the Profile row's choices; whether the Connection panel is open, its rows then the words and boxes above; the seats' state words).
// "row: lobby code frame=<f> open=<0|1> step=<fades|takes|asks> text=<text|-> caret=<n>" (a code on the name entry screen: Join > Code's or
// the friend's; takes: it takes keys; asks: its question is up). "row: lobby costume frame=<f> mode=<m> phase=<p>
// chara=<0 Max|1 Monica> open=<0|1> circles=<n>" (the Select Costume screen at its last draw, the lobby's or the game's own;
// open: the lobby has it; circles: the Circles the page opened from the game menu took).
// "row: lobby menu frame=<f> on=<0|1> lit=<0|1> word=<box> bottom=<x,y> help=<30|1|0> helpwin=<msg:<n>|words:<text>>" (the
// game menu's Multiplayer row as its last frame drew it: the cursor on it, whether it opens, its words' box, the bottom game
// row's place, the help line it put; the menu's help window as it stands).
// "row: lobby settings frame=<f> more_monsters=<0|1>" (the step's value in force: the port's Config, the session's while linked).
// "row: lobby link frame=<f> with=<0|1>" (linked, arrived and no frame behind its group: 1).
// "row: lobby options frame=<f> at=<title|game> plain=<0|1> vib=<v> message=<v> fast=<v>" (the options the title holds for its
// games, on the title, else the save's own; plain: byte for byte the game's defaults, InitSV_CONFIG_OPTION).
// "row: lobby reach frame=<f> door=<the map it leads to|-> house=<0|1>" (the door Cross would open where this copy's first player
// stands now, by the game's own check, CMap::GetEvent; -: none, or no walk to press in, a fade or an event. Only while the next
// stretch of presses waits for it: "@event reach ...").
// "row: lobby kept frame=<f> menu=<0|1..> debug=<0|1>" (what a session that ended may leave on its copy, s7-second-session-crash:
// the player whose own menu this copy holds open, view MenuOwner, 0 none; the retail debug mode's flag, DebugFlag).
// "row: lobby link frame=<f> with=<0|1>" (linked, arrived and no frame behind its group: 1).
// "row: lobby options frame=<f> at=<title|game> plain=<0|1> vib=<v> message=<v> fast=<v>" (the options the title holds for its
// games, on the title, else the save's own; plain: byte for byte the game's defaults, InitSV_CONFIG_OPTION).
// "row: lobby pads frame=<f> seats=<player>:<pad>:<buttons hex>|..." (each player this copy seats, the pad it plays from and
// the buttons its step's input holds: test_pads.py).
// Once the lobby's Start opened the link (s8-join), its lines as the link rows have them (link_row.cpp LinkLines), the frame the
// lobby row's own: "row: link tick=<f> frame=<lockstep frame> total=<sum>", "row: link desync ...", "row: link wait ms=<w>
// tick=<f>", the host's "row: link offer ..." and "row: link anchor ...", the joiner's "row: link arrived ..." and "row: link
// arrival over ...".
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "coop/link/hello_ask.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/link.hpp"
#include "coop/link/outside_door.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/room.hpp"
#include "coop/players/leave.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/testhooks/game_api.hpp"
#include "coop/testhooks/players_row.hpp"
#include "coop/testhooks/sleep_probe.hpp"
#include "coop/view/view.hpp"
#include "coop/wire/datagram.hpp"
#include "coop/wire/writer.hpp"

namespace {

// DC2_LOBBY_PADS<c>, one stretch of it: the anchor it waits for (none for the first) and its lines, frames from the anchor.
struct PressPart {
    std::optional<std::regex> anchor;
    InputScript               script;
    long long                 last = 0; // its last line's frame
    bool                      for_reach = false; // its anchor is a "reach" one
};

// LOCAL, lifetime: process. The row's own bookkeeping: what it read of its environment and the lines it said last.
struct LobbyRow {
    bool        configured = false;
    bool        on = false;
    std::string title, window, join, host, internet, code, room, screen, menu, costume, pads, place, settings, options, link_now;
    std::string clipboard_file, clipboard; // DC2_LOBBY_CLIPBOARD, and its line last read
    std::string friend_file; // DC2_LOBBY_FRIEND_FILE, until read
    std::string kept, reach;
    std::string typed_file; // DC2_LOBBY_TYPED_FILE, until read (the ones after the first behind it, a comma each)
    int         typed_reads = 0;
    std::string quit_file;  // DC2_LOBBY_QUIT_FILE, until it is there
    bool        paced = false;      // DC2_LOBBY_PACED, until its first session's link is open
    bool        paced_lobby = false; // ... =lobby: or its first lobby
    bool        wait_paced = false; // DC2_LOBBY_WAIT_PACED, this copy's, until its typed file is read
    std::string typed;      // ... and its line once read
    std::vector<PressPart> presses;        // DC2_LOBBY_PADS<c>, split at its anchors
    std::size_t            press_next = 0; // the next part to install
    long long              press_end = 0;  // the frame of the installed part's last line
    long long   say_frame = -1; // DC2_LOBBY_SAY: the frame this copy says a Ready, and its hero
    int         say_hero = -1;
    long long   die_frame = -1;   // DC2_LOBBY_DIE: the frame this copy ends with no word
    long long   close_frame = -1; // DC2_LOBBY_CLOSE: the frame this copy's session closes
    long long   shot_frame = -1;  // DC2_LOBBY_SHOT: the frame of this copy's picture
    std::string guests, guest_file; // DC2_LOBBY_GUESTS: the steps not taken yet
    std::string shot_file;        // DC2_LOBBY_SHOT_FILE, until it is there
    long long   bodies_said = -1; // the linked frame of the last "row: lobby bodies"
    bool        player_every = false; // where a player's copy hosts, read before the row's loopback choice: every address
    long long   scripts_late = -1;    // DC2_LOBBY_SCRIPTS_LATE: frames after the host's answer still held (-1: not held)
    std::string scripts;
    bool        extra_pack = false;   // DC2_LOBBY_EXTRA_PACK names this copy: told once the title draws
    std::FILE  *log = stderr;
    // DC2_LOBBY_THIRD: the third copy's ask from this copy (its frame, its Hello ask, then its Endpoint, its last room's line)
    long long                            third_at = -1;
    std::unique_ptr<coop::link::HelloAsk> third_ask;
    std::unique_ptr<coop::transport::Endpoint> third_endpoint;
    coop::transport::Address             third_host;
    long                                 third_frames = 0;
    std::string                          third_said;
    long long                            gap_from_ms = -1; // the last frame's end on the link, not in a load (-1: none)
    long long                            gap_load_ms = 0;  // ... and the link's load milliseconds then
    coop::testhooks::WorkDone            gap_work;         // ... and this process's work then (sleep_probe.hpp)
};
LobbyRow g_lobby_row;

// DC2_LOBBY_ROOM: the host's room with every named seat taken, ready and begun; a joiner's as it heard it.
void SeatRoom(const std::string &list) {
    std::vector<std::string> names;
    for (std::size_t at = 0; at <= list.size();) {
        const std::size_t comma = std::min(list.find(',', at), list.size());
        names.push_back(list.substr(at, comma - at));
        at = comma + 1;
    }
    const int copy = coop::testhooks::ThisCopy();
    if (names.empty() || static_cast<int>(names.size()) > coop::kMaxPlayers || copy > static_cast<int>(names.size())) {
        return; // (a copy past the names is in no room: the game menu's Multiplayer row shut)
    }
    coop::lobby::RoomOpenHost(names[0], {});
    std::string why;
    for (int seat = 1; seat <= static_cast<int>(names.size()); ++seat) {
        if (seat > 1) {
            coop::lobby::RoomSeat();
        }
        coop::lobby::RoomTake(seat, {names[static_cast<std::size_t>(seat - 1)], true, seat - 1, true}, &why);
    }
    if (copy > 1) {
        const coop::session::LobbyRoom heard = coop::lobby::RoomFor(copy);
        coop::lobby::RoomOpenJoiner();
        coop::lobby::RoomHeard(heard);
        coop::lobby::SetMine({names[static_cast<std::size_t>(copy - 1)], true, copy - 1, true});
    } else {
        coop::lobby::SetMine({names[0], true, 0, true});
    }
    coop::link::NameRoomProfiles(coop::lobby::Room().room); // (as the lobby's Start does, before anyone joins)
    coop::lobby::RoomBegun(true);
}

#include "coop/testhooks/lobby_guests.ipp"

void ReadPresses(const char *text) {
    std::vector<std::string> parts(1), anchors;
    std::istringstream       lines{std::string(text)};
    for (std::string line; std::getline(lines, line);) {
        if (line.rfind("@event ", 0) == 0) {
            anchors.push_back(line.substr(7));
            parts.emplace_back();
        } else {
            parts.back() += line + '\n';
        }
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        PressPart   part;
        std::string why;
        if (!InputScriptParse(parts[i], part.script, why)) {
            std::fprintf(stderr, "row: lobby pads part %zu: %s\n", i, why.c_str());
            std::_Exit(2); // (a row's own mistake: said, never pressed in part)
        }
        if (i != 0) {
            part.anchor.emplace(anchors[i - 1]);
            part.for_reach = anchors[i - 1].rfind("reach ", 0) == 0;
        }
        for (const InputScriptStep &step : part.script.steps) {
            part.last = std::max<long long>(part.last, step.frame);
        }
        g_lobby_row.presses.push_back(std::move(part));
    }
}

// True when a line the lobby says now has the anchor.
bool Shows(const std::regex &anchor) {
    const LobbyRow &r = g_lobby_row;
    for (const auto &[kind, words] : {std::pair{"title", &r.title}, std::pair{"window", &r.window}, std::pair{"join", &r.join},
                                      std::pair{"host", &r.host}, std::pair{"room", &r.room}, std::pair{"screen", &r.screen},
                                      std::pair{"menu", &r.menu}, std::pair{"costume", &r.costume}, std::pair{"place", &r.place},
                                      std::pair{"typed", &r.typed}, std::pair{"internet", &r.internet}, std::pair{"code", &r.code},
                                      std::pair{"options", &r.options}, std::pair{"link", &r.link_now}, std::pair{"kept", &r.kept},
                                      std::pair{"reach", &r.reach}}) {
        if (!words->empty() && std::regex_search(std::string(kind) + " " + *words, anchor)) {
            return true;
        }
    }
    return false;
}

// Once a frame, after the frame's lines: the next stretch of presses, once the one before is pressed and the lobby shows its anchor.
void PressFrame(long long frame) {
    LobbyRow &r = g_lobby_row;
    if (r.press_next >= r.presses.size()) {
        return;
    }
    const PressPart &part = r.presses[r.press_next];
    if (part.anchor && (frame < r.press_end || !Shows(*part.anchor))) {
        return;
    }
    const long long from = part.anchor ? frame + 1 : 0;
    InputScript     script = part.script;
    for (InputScriptStep &step : script.steps) {
        step.frame += from;
    }
    InputScriptInstall(std::move(script));
    InputScriptApply(frame);
    r.press_end = from + part.last;
    if (r.press_next++ != 0) {
        std::fprintf(r.log, "row: lobby anchor frame=%lld n=%zu\n", frame, r.press_next - 1);
        std::fflush(r.log);
    }
}

void Configure() {
    if (g_lobby_row.configured) {
        return;
    }
    g_lobby_row.configured = true;
    const char *row = std::getenv("DC2_LOBBY_ROW");
    g_lobby_row.on = row != nullptr && *row != 0 && *row != '0';
    if (!g_lobby_row.on) {
        return;
    }
    g_lobby_row.player_every = !coop::lobby::HostLoopback(); // (a player's copy's choice, before the row's)
    coop::lobby::SetHostLoopbackChoice(true);
    if (const char *typed = std::getenv("DC2_LOBBY_TYPED"); typed != nullptr) { // "<text>" every copy's; "<c1>,<c2>" each its own
        const std::string list(typed);
        std::string       mine = list;
        if (list.find(',') != std::string::npos) {
            std::size_t at = 0;
            for (int copy = 1; copy < coop::testhooks::ThisCopy() && at != std::string::npos; ++copy) {
                at = list.find(',', at);
                at = at == std::string::npos ? at : at + 1;
            }
            mine = at == std::string::npos ? std::string() : list.substr(at, list.find(',', at) == std::string::npos ? std::string::npos : list.find(',', at) - at);
        }
        if (!mine.empty()) { // (an empty item: this copy's entries start as a player's do)
            coop::SetJoinTypedChoice(mine);
        }
    }
    if (const char *file = std::getenv("DC2_LOBBY_TYPED_FILE"); file != nullptr) {
        g_lobby_row.typed_file = file;
    }
    if (const char *stun = std::getenv("DC2_LOBBY_STUN"); stun != nullptr) {
        coop::link::SetStunServerChoice(stun);
    }
    if (const char *file = std::getenv("DC2_LOBBY_CLIPBOARD"); file != nullptr) {
        g_lobby_row.clipboard_file = file;
        coop::SetClipboardChoice("");
    }
    if (const char *file = std::getenv("DC2_LOBBY_FRIEND_FILE"); file != nullptr) {
        g_lobby_row.friend_file = file;
    }
    if (const char *file = std::getenv("DC2_LOBBY_QUIT_FILE"); file != nullptr) {
        g_lobby_row.quit_file = file;
    }
    if (const char *guests = std::getenv("DC2_LOBBY_GUESTS"), *file = std::getenv("DC2_LOBBY_GUEST_FILE"); guests != nullptr && file != nullptr) {
        g_lobby_row.guests = guests, g_lobby_row.guest_file = file;
    }
    if (const char *file = std::getenv("DC2_LOBBY_SHOT_FILE"); file != nullptr) {
        g_lobby_row.shot_file = file;
    }
    if (const char *paced = std::getenv("DC2_LOBBY_PACED"); paced != nullptr && (*paced == '1' || std::strcmp(paced, "lobby") == 0)) {
        g_lobby_row.paced = true;
        g_lobby_row.paced_lobby = *paced != '1';
    }
    if (const char *wait = std::getenv("DC2_LOBBY_WAIT_PACED"); wait != nullptr && std::atoi(wait) == coop::testhooks::ThisCopy()) {
        g_lobby_row.wait_paced = true;
        ClockSetUnbounded(false);
    }
    if (const char *profiles = std::getenv("DC2_LOBBY_PROFILE"); profiles != nullptr) {
        std::string list(profiles), name;
        for (int copy = 1, at = 0; copy <= coop::testhooks::ThisCopy(); ++copy) {
            const std::size_t comma = list.find(',', static_cast<std::size_t>(at));
            name = list.substr(static_cast<std::size_t>(at), comma == std::string::npos ? std::string::npos : comma - static_cast<std::size_t>(at));
            at = comma == std::string::npos ? static_cast<int>(list.size()) : static_cast<int>(comma) + 1;
        }
        if (!name.empty()) { // (none for this copy: its entry's own text stands)
            coop::SetProfileTypedChoice(name);
        }
    }
    if (const char *say = std::getenv("DC2_LOBBY_SAY"); say != nullptr) { // "<copy>:<frame>:<hero>"
        int copy = 0, hero = -1;
        long long at = -1;
        if (std::sscanf(say, "%d:%lld:%d", &copy, &at, &hero) == 3 && copy == coop::testhooks::ThisCopy()) {
            g_lobby_row.say_frame = at;
            g_lobby_row.say_hero = hero;
        }
    }
    if (const char *third = std::getenv("DC2_LOBBY_THIRD"); third != nullptr) { // "<copy>:<frame>"
        int       copy = 0;
        long long at = -1;
        if (std::sscanf(third, "%d:%lld", &copy, &at) == 2 && copy == coop::testhooks::ThisCopy()) {
            g_lobby_row.third_at = at;
        }
    }
    for (const auto &[name, frame] : {std::pair{"DC2_LOBBY_DIE", &g_lobby_row.die_frame}, std::pair{"DC2_LOBBY_CLOSE", &g_lobby_row.close_frame},
                                     std::pair{"DC2_LOBBY_SHOT", &g_lobby_row.shot_frame}}) {
        int       copy = 0;
        long long at = -1;
        if (const char *text = std::getenv(name); text != nullptr && std::sscanf(text, "%d:%lld", &copy, &at) == 2 && copy == coop::testhooks::ThisCopy()) {
            *frame = at; // "<copy>:<frame>"
        }
    }
    const std::string pads = "DC2_LOBBY_PADS" + std::to_string(coop::testhooks::ThisCopy());
    if (const char *presses = std::getenv(pads.c_str()); presses != nullptr && *presses) {
        ReadPresses(presses);
    }
    if (const char *room = std::getenv("DC2_LOBBY_ROOM"); room != nullptr && *room) {
        SeatRoom(room);
    }
    if (const char *extra = std::getenv("DC2_LOBBY_EXTRA_PACK"); extra != nullptr && std::atoi(extra) == coop::testhooks::ThisCopy()) {
        g_lobby_row.extra_pack = true;
    }
    if (const char *late = std::getenv("DC2_LOBBY_SCRIPTS_LATE"); late != nullptr) { // "<copy>:<frames>"
        int       copy = 0;
        long long frames = -1;
        if (std::sscanf(late, "%d:%lld", &copy, &frames) == 2 && copy == coop::testhooks::ThisCopy()) {
            g_lobby_row.scripts_late = frames;
            coop::lobby::HoldScriptsForTest(true);
        }
    }
    if (const char *more = std::getenv("DC2_LOBBY_MORE_MONSTERS"); more != nullptr && std::atoi(more) == coop::testhooks::ThisCopy()) {
        Config config = ConfigGet();
        config.more_monsters = true;
        ConfigChange(config);
    }
    if (const char *log = std::getenv("DC2_ROW_LOG"); log != nullptr && *log) {
        if (std::FILE *file = std::fopen(log, "a"); file != nullptr) {
            g_lobby_row.log = file;
        }
    }
    std::fprintf(g_lobby_row.log, "row: lobby player-host every=%d\n", g_lobby_row.player_every ? 1 : 0);
    std::fflush(g_lobby_row.log);
}

// The line, said when its words (after the frame) change.
void SayChanged(std::string &last, const char *kind, long long frame, const std::string &words) {
    if (words == last) {
        return;
    }
    last = words;
    std::fprintf(g_lobby_row.log, "row: lobby %s frame=%lld %s\n", kind, frame, words.c_str());
    std::fflush(g_lobby_row.log);
}

std::string BoxText(const coop::SettingsBox &box) {
    char text[64];
    std::snprintf(text, sizeof text, "%.0f,%.0f,%.0f,%.0f", box.x, box.y, box.w, box.h);
    return text;
}

// The door Cross would open where this copy's first player stands. (Read only: CScene::GetMapEvent notes what it found for its scene.)
std::string ReachWords() {
    CScene *const scene = GetMainScene();
    CMap         *maps[4]{};
    if (scene != nullptr && coop::FieldAlone()) {
        for (coop::PlayerNo player : coop::AllPlayers()) {
            CActionChara *const body = coop::OwnRow(player).seat ? coop::BodyOf(player) : nullptr;
            if (body == nullptr) {
                continue;
            }
            float at[4]{};
            body->GetPosition(at);
            for (int no = 0, count = scene->GetActiveMap(maps, 4); no < count; ++no) {
                MapEventInfo            info{};
                const CFuncPoint *const point = maps[no]->GetEvent(at, MAP_EVENT_CHECK_ACTION, &info);
                if (point != nullptr && (point->event.flag & FUNC_EVENT_DOOR) != 0) {
                    return std::string("door=") + point->event.target + " house=" + std::to_string(InInterior() != 0 ? 1 : 0);
                }
            }
            break;
        }
    }
    return "door=- house=" + std::to_string(InInterior() != 0 ? 1 : 0);
}

const char *LevelName(coop::TitleLevel level) {
    switch (level) {
        case coop::TitleLevel::kTop:
            return "top";
        case coop::TitleLevel::kMultiplayer:
            return "multiplayer";
        case coop::TitleLevel::kJoin:
            return "join";
        case coop::TitleLevel::kFriends:
            return "friends";
    }
    return "?";
}

const char *StageName(coop::lobby::JoinStage stage) {
    switch (stage) {
        case coop::lobby::JoinStage::kNone:
            return "none";
        case coop::lobby::JoinStage::kFinding:
            return "finding";
        case coop::lobby::JoinStage::kAsking:
            return "asking";
        case coop::lobby::JoinStage::kNoAnswer:
            return "no-answer";
        case coop::lobby::JoinStage::kRefused:
            return "refused";
        case coop::lobby::JoinStage::kSame:
            return "same";
        case coop::lobby::JoinStage::kUnread:
            return "unread";
        case coop::lobby::JoinStage::kNoSeat:
            return "no-seat";
        case coop::lobby::JoinStage::kOver:
            return "over";
        case coop::lobby::JoinStage::kGivenUp:
            return "given-up";
    }
    return "?";
}

const char *FriendName(coop::lobby::FriendStage stage) {
    constexpr const char *kNames[] = {"none", "connecting", "answered", "joined"};
    return kNames[static_cast<int>(stage)];
}

// The first line of the first file of `paths` (a comma between two) once the row has written it whole, and that file forgotten; "" before.
std::string LineOf(std::string &paths) {
    const std::string now = paths.substr(0, paths.find(','));
    std::string       line;
    if (std::ifstream file(now); !now.empty() && std::getline(file, line) && !file.eof()) { // (its line feed there: whole)
        paths.erase(0, now.size() + 1);
        while (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        return line;
    }
    return "";
}

const char *RoleName(coop::lobby::RoomRole role) {
    return role == coop::lobby::RoomRole::kHost ? "host" : role == coop::lobby::RoomRole::kJoiner ? "joiner" : "none";
}

std::string Joined(const std::vector<std::string> &names) {
    std::string text;
    for (const std::string &name : names) {
        text += (text.empty() ? "" : ",") + name;
    }
    return text;
}

// Each player's shown name (players ShownName: the start's profile, or Player <n>), a|b|...
std::string Names() {
    std::string text;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        text += (text.empty() ? "" : "|") + coop::ShownName(player);
    }
    return text;
}

std::string Slashed(std::string text) {
    for (char &c : text) {
        c = c == '\n' ? '/' : c;
    }
    return text;
}

// DC2_LOBBY_THIRD: once a frame from its frame, while this copy has joined a host (its join's host) and the ask has not been
// answered with no seat: the third copy's ask, its say and its rooms (the joiner's own path: link join_ask.cpp, lobby_talk.cpp).
#include "coop/testhooks/lobby_third.ipp"

} // namespace

namespace {
void Shot(long long frame) {
    std::vector<std::uint8_t>   pixels;
    std::uint32_t               width = 0, height = 0;
    const char                 *log = std::getenv("DC2_ROW_LOG");
    const std::filesystem::path path = std::filesystem::path(log != nullptr ? log : "").parent_path() / ("shot-" + std::to_string(frame) + ".png");
    const bool ok = (gfx::ReadbackTexture(gfx::kPreviousFrame, pixels, width, height) || gfx::ReadbackFrame(pixels, width, height)) &&
                    gfx::WritePng(path, pixels.data(), width, height);
    std::fprintf(g_lobby_row.log, "row: lobby shot frame=%lld ok=%d\n", frame, ok ? 1 : 0);
    std::fflush(g_lobby_row.log);
}
} // namespace

namespace {
// Every 30th frame of the link's: who of the session stands in the place this copy is in, with a model, and where: "row: lobby bodies
// frame=<f> 1=<hero>@<x>,<y>,<z> 2=none" (s14-own-body-returns: a body that did not load is in no sum, so equal sums do not show it).
void BodiesLine(long long at) {
    if (at < 0 || at % 30 != 0 || at == g_lobby_row.bodies_said) {
        return;
    }
    g_lobby_row.bodies_said = at;
    std::string line;
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (!coop::roster::In(player)) {
            continue;
        }
        CActionChara *const body = coop::BodyOf(player);
        char                one[80];
        if (body != nullptr && body->CObjectFrame::frame != nullptr) {
            float pos[4]{};
            body->GetPosition(pos);
            std::snprintf(one, sizeof one, " %d=%d@%.1f,%.1f,%.1f", player.number(), coop::BodyChrOf(player), pos[0], pos[1], pos[2]);
        } else {
            std::snprintf(one, sizeof one, " %d=none", player.number());
        }
        line += one;
    }
    std::fprintf(g_lobby_row.log, "row: lobby bodies frame=%lld%s\n", at, line.c_str());
    std::fflush(g_lobby_row.log);
}
} // namespace

void coop::testhooks::LobbyRowStart() {
    Configure();
}

void coop::testhooks::LobbyRowFrame(long long frame) {
    CardRowFrame(frame);
    SteamRowFrame(frame);
    BootRowFrame(frame); // (the boot cards row, before the title: boot_row.cpp)
    Configure();
    if (!g_lobby_row.on) {
        return;
    }
    const TitleShown &title = TitleRowsShown();
    SayChanged(g_lobby_row.settings, "settings", frame, "more_monsters=" + std::to_string(ConfigGet().more_monsters ? 1 : 0));
    if (title.frames > 0 && g_lobby_row.extra_pack) { // (after the game mounted its own: the seam's list is whole)
        g_lobby_row.extra_pack = false;
        // (a document the disc does not have; as long a name as the window's words hold, so its line is past the screen until it is fitted)
        const std::filesystem::path pack = std::filesystem::current_path() / "more datapacks than the host";
        std::error_code             error;
        std::filesystem::create_directories(pack / "gameplay" / "row", error);
        if (std::FILE *file = std::fopen((pack / "gameplay" / "row" / "extra.json").string().c_str(), "wb"); file != nullptr) {
            std::fputs("{\"row\": 1}\n", file);
            std::fclose(file);
        }
        RowTellPack(pack);
        std::fprintf(g_lobby_row.log, "row: lobby extra-pack frame=%lld\n", frame);
        std::fflush(g_lobby_row.log);
    }
    if (title.frames > 0) {
        std::string plates, boxes;
        for (int r = 0; r < title.rows && r < kTitleRowsMost; ++r) {
            plates += (r ? "|" : "") + std::string(title.words[r]);
            boxes += (r ? ";" : "") + BoxText(title.plate[r]);
        }
        SayChanged(g_lobby_row.title, "title", frame,
                   "level=" + std::string(LevelName(title.level)) + " row=" + std::to_string(title.row) + " plates=" + plates + " boxes=" + boxes +
                       " entry=" + std::to_string(title.entry) + " start=" + (title.entry != 0 && title.entry_start[0] ? std::string(title.entry_start) : std::string("-")));
        SayChanged(g_lobby_row.window, "window", frame, "box=" + BoxText(title.window) + " words=" + Slashed(title.window_words));
    }
    const lobby::JoinNow &join = lobby::Join();
    SayChanged(g_lobby_row.join, "join", frame,
               "stage=" + std::string(StageName(join.stage)) + " asks=" + std::to_string(join.asks) + " host=" + (join.host.empty() ? "-" : join.host));
    if (g_lobby_row.scripts_late >= 0) {
        SayChanged(g_lobby_row.scripts, "scripts", frame, "held");
        if (std::filesystem::exists("scripts-go.txt") || (join.answered && g_lobby_row.scripts_late-- == 0)) {
            g_lobby_row.scripts_late = -1;
            lobby::HoldScriptsForTest(false);
            SayChanged(g_lobby_row.scripts, "scripts", frame, "let go");
        }
    }
    if (const std::string held = LineOf(g_lobby_row.clipboard_file); !held.empty() && held != g_lobby_row.clipboard) {
        g_lobby_row.clipboard = held;
        SetClipboardChoice(held);
        g_lobby_row.typed = "clipboard";
        std::fprintf(g_lobby_row.log, "row: lobby typed frame=%lld clipboard\n", frame);
        std::fflush(g_lobby_row.log);
    }
    if (const std::string typed = LineOf(g_lobby_row.typed_file); !typed.empty()) {
        coop::SetJoinTypedChoice(typed);
        SayChanged(g_lobby_row.typed, "typed", frame, ++g_lobby_row.typed_reads > 1 ? "read " + std::to_string(g_lobby_row.typed_reads) : "read");
        if (std::exchange(g_lobby_row.wait_paced, false)) { // DC2_LOBBY_WAIT_PACED: flat out again, as a headless copy runs
            ClockSetUnbounded(true);
        }
    }
    if (const std::string code = LineOf(g_lobby_row.friend_file); !code.empty()) {
        lobby::TakeFriendCode(code);
    }
    const lobby::RoomNow &room = lobby::Room();
    std::string           seats;
    for (int s = 0; s < kMaxPlayers; ++s) {
        const session::LobbySeat &seat = room.room.seats[static_cast<std::size_t>(s)];
        const char *state = seat.state == session::SeatState::kOpen ? "open" : seat.state == session::SeatState::kReady ? "ready" : "choosing";
        seats += (s ? "|" : "") + std::string(state) + ":" + seat.name + ":" + std::to_string(seat.hero);
    }
    SayChanged(g_lobby_row.room, "room", frame,
               "role=" + std::string(RoleName(room.role)) + " seat=" + std::to_string(room.room.yours) + " mine=" + room.mine.profile + "," +
                   std::to_string(room.mine.new_profile ? 1 : 0) + "," + std::to_string(room.mine.hero) + "," + std::to_string(room.mine.ready ? 1 : 0) +
                   " seats=" + seats + " start=" + std::to_string(room.room.start ? 1 : 0) + " begun=" + std::to_string(room.begun ? 1 : 0) +
                   " profiles=" + Joined(room.room.profiles) + " loaded=" + std::to_string(ContinueLoaded() ? 1 : 0) +
                   " refused=" + std::to_string(room.refused) + " names=" + Names());
    if (g_lobby_row.say_frame >= 0 && frame >= g_lobby_row.say_frame && room.role == lobby::RoomRole::kJoiner) {
        g_lobby_row.say_frame = -1; // DC2_LOBBY_SAY: a Cross in flight, said before this copy heard the room that answers it
        session::LobbySay say = room.mine;
        say.hero = g_lobby_row.say_hero;
        say.ready = true;
        lobby::SetMine(say);
        std::fprintf(g_lobby_row.log, "row: lobby said frame=%lld hero=%d ready=1\n", frame, say.hero);
    }
    ThirdFrame(frame);
    const std::optional<PlayerNo> menu_owner = MenuOwner();
    SayChanged(g_lobby_row.kept, "kept", frame,
               "menu=" + std::to_string(menu_owner ? menu_owner->number() : 0) + " debug=" + std::to_string(DebugFlag != 0 ? 1 : 0));
    if (g_lobby_row.press_next < g_lobby_row.presses.size() && g_lobby_row.presses[g_lobby_row.press_next].for_reach) {
        SayChanged(g_lobby_row.reach, "reach", frame, ReachWords());
    } else {
        g_lobby_row.reach.clear();
    }
    SayChanged(g_lobby_row.place, "place", frame, "loop=" + std::to_string(PortLoopNo) + " map=" + std::to_string(InitArg.map_no));
    std::string pads; // each player this copy seats: its number, its pad and the buttons its step's input holds this tick
    for (coop::PlayerNo player : coop::AllPlayers()) {
        if (const std::optional<coop::Seat> &seat = coop::OwnRow(player).seat) {
            char word[32];
            std::snprintf(word, sizeof word, "%s%d:%d:%04x", pads.empty() ? "" : "|", player.number(), seat->pad_index(),
                          static_cast<unsigned>(coop::TickRow(player).pad.buttons) & 0xffffu);
            pads += word;
        }
    }
    if (!pads.empty()) {
        SayChanged(g_lobby_row.pads, "pads", frame, "seats=" + pads);
    }
    const LobbyShown &screen = LobbyScreenShown();
    if (screen.frames > 0 && LobbyScreenOpen()) {
        std::string seat_words, tabs, bars, seat_boxes;
        for (int s = 0; s < kMaxPlayers; ++s) {
            seat_words += (s ? "|" : "") + std::string(screen.seat_words[s]);
            seat_boxes += (s ? ";" : "") + BoxText(screen.seat[s]);
        }
        for (int t = 0; t < 3; ++t) {
            tabs += (t ? ";" : "") + BoxText(screen.tab[t]);
        }
        std::string states;
        for (int s = 0; s < kMaxPlayers; ++s) {
            states += (s ? ";" : "") + BoxText(screen.state[s]);
        }
        std::string slots; // each seat's slot: hero, model drawn, another seat's, locked in, box, its card's name
        for (int s = 0; s < kMaxPlayers; ++s) {
            const coop::SlotShown &slot = screen.slot[s];
            slots += (s ? "|" : "") + std::to_string(slot.hero) + ":" + std::to_string(slot.model ? 1 : 0) + ":" + std::to_string(slot.held ? 1 : 0) + ":" +
                     std::to_string(slot.locked ? 1 : 0) + ":" + BoxText(slot.box) + ":" + BoxText(slot.name);
        }
        bars = BoxText(screen.bar[0]) + ";" + BoxText(screen.bar[1]);
        SayChanged(g_lobby_row.screen, "screen", frame,
                   "row=" + std::to_string(screen.row) + " words=" + screen.words[0] + "|" + screen.words[1] + " dim=" + std::to_string(screen.hero_dim ? 1 : 0) +
                       " seats=" + seat_words + " plate=" + screen.plate + " window=" + Slashed(screen.window_words) + " tabs=" + tabs + " bars=" + bars +
                       " seatboxes=" + seat_boxes + " windowbox=" + BoxText(screen.window) +
                       " mode=" + std::to_string(screen.mode) + " phase=" + std::to_string(screen.phase) + " wait=" + std::to_string(screen.wait) +
                       " choices=" + std::to_string(screen.choices) + " panel=" + std::to_string(screen.panel ? 1 : 0) + " states=" + states + " slots=" + slots +
                       " title=" + screen.title + " titlebox=" + BoxText(screen.title_box) + " tabletters=" + std::to_string(screen.tab_lettering) +
                       (screen.layout[0] == 0 ? std::string() : " layout=" + std::string(screen.layout) + " layoutboxes=" + BoxText(screen.layout_tab) + ";" + BoxText(screen.layout_bar)) +
                       " headerbox=" + BoxText(screen.header_box) + " header=" + (screen.header[0] != 0 ? screen.header : "-"));
    }
    int costume_mode = -1, costume_phase = -1, costume_chara = -1;
    LobbyCostumeLast(costume_mode, costume_phase, costume_chara);
    if (costume_mode >= 0) {
        SayChanged(g_lobby_row.costume, "costume", frame,
                   "mode=" + std::to_string(costume_mode) + " phase=" + std::to_string(costume_phase) + " chara=" + std::to_string(costume_chara) + " open=" + std::to_string(LobbyScreenOpen() ? 1 : 0) +
                       " circles=" + std::to_string(LobbyInGameCircles()));
    }
    const MenuRowShown &menu = MenuRowShownNow();
    if (menu.frames > 0) {
        SayChanged(g_lobby_row.menu, "menu", frame,
                   "on=" + std::to_string(menu.on ? 1 : 0) + " lit=" + std::to_string(menu.lit ? 1 : 0) + " word=" + BoxText(menu.word) +
                       " bottom=" + std::to_string(static_cast<int>(menu.bottom.x)) + "," + std::to_string(static_cast<int>(menu.bottom.y)) +
                       " help=" + std::to_string(menu.help) + " helpwin=" + Slashed(menu.help_window));
    }
    const CodeEntryNow code = CodeEntryShown();
    SayChanged(g_lobby_row.code, "code", frame,
               "open=" + std::to_string(code.open ? 1 : 0) + " step=" + (!code.open ? "-" : code.asks ? "asks" : code.takes ? "takes" : "fades") +
                   " text=" + (code.text.empty() ? "-" : code.text) + " caret=" + std::to_string(code.caret));
    const bool linked = link::Linked();
    // Not while catching up: PaceBehind puts back the clock it found, so a joiner paced here in its catch-up ran flat out from then on.
    const bool in_lobby = g_lobby_row.paced_lobby && lobby::Room().role != lobby::RoomRole::kNone;
    if (g_lobby_row.paced && (linked || in_lobby) && !coop::PacedBehind()) { // DC2_LOBBY_PACED
        g_lobby_row.paced = false;
        ClockSetUnbounded(false);
    }
    const link::Now now = link::Status();
    SayChanged(g_lobby_row.link_now, "link", frame, linked && !now.arriving && !now.behind ? "with=1" : "with=0");
    const bool        at_title = PortLoopNo == LOOP_TITLE && TitleInfo != nullptr;
    const CSaveData  *save = GetSaveData();
    if (const SV_CONFIG_OPTION *o = at_title ? &TitleInfo->config : save != nullptr ? &save->config : nullptr; o != nullptr) {
        SV_CONFIG_OPTION plain;
        InitSV_CONFIG_OPTION(&plain);
        SayChanged(g_lobby_row.options, "options", frame,
                   std::string(at_title ? "at=title" : "at=game") + " plain=" + (std::memcmp(o, &plain, sizeof plain) == 0 ? "1" : "0") + " vib=" +
                       std::to_string(o->vibration) + " message=" + std::to_string(o->message_speed) + " fast=" + std::to_string(o->fast_time));
    }
    const lobby::HostNow &host = lobby::Host();
    SayChanged(g_lobby_row.host, "host", frame,
               "wanted=" + std::to_string(host.wanted ? 1 : 0) + " at=" + (host.at.empty() ? "-" : host.at) + " code=" + (host.code.empty() ? "-" : host.code));
    const lobby::InternetNow &internet = lobby::Internet();
    SayChanged(g_lobby_row.internet, "internet", frame,
               "asking=" + std::to_string(internet.asking ? 1 : 0) + " own=" + (internet.own_code.empty() ? "-" : internet.own_code) +
                   " strict=" + std::to_string(internet.strict ? 1 : 0) + " friend=" + (internet.friend_code.empty() ? "-" : internet.friend_code) +
                   " stage=" + FriendName(internet.friend_stage) + " port=" + (internet.port_line.empty() ? "-" : internet.port_line));
    if (g_lobby_row.close_frame >= 0 && frame >= g_lobby_row.close_frame && link::Linked()) { // DC2_LOBBY_CLOSE: its session ends
        g_lobby_row.close_frame = -1;
        const link::Closed closed = link::Close("the row's close (as Quit Game)");
        std::fprintf(g_lobby_row.log, "row: lobby close frame=%lld held=%d\n", frame, closed.held ? 1 : 0);
        std::fflush(g_lobby_row.log);
    }
    if (!g_lobby_row.quit_file.empty() && link::Linked() && std::filesystem::exists(g_lobby_row.quit_file)) { // DC2_LOBBY_QUIT_FILE
        std::string word;
        int         copy = 0;
        {
            std::ifstream file(g_lobby_row.quit_file);
            file >> word >> copy;
        }
        if (copy != 0) { // ("quit <copy>": of the games of one window that copy's alone, which takes the file away and may be told so again)
            if (word == "quit" && copy == coop::testhooks::ThisCopy() && std::filesystem::remove(g_lobby_row.quit_file)) {
                std::fprintf(g_lobby_row.log, "row: lobby quit frame=%lld\n", frame);
                std::fflush(g_lobby_row.log);
                (void)link::Quit();
            }
        } else if (word == "outvoted" && link::OutvotedForTest()) {
            g_lobby_row.quit_file.clear();
            std::fprintf(g_lobby_row.log, "row: lobby outvoted frame=%lld\n", frame);
            std::fflush(g_lobby_row.log);
        } else if (word == "cable") { // (the link lost, not left: nothing in or out for 3 s)
            g_lobby_row.quit_file.clear();
            std::fprintf(g_lobby_row.log, "row: lobby cable frame=%lld\n", frame);
            std::fflush(g_lobby_row.log);
            link::CutForTest(3000);
        } else if (word == "leave" || word == "quit") { // (else the row is still writing it)
            g_lobby_row.quit_file.clear();
            std::fprintf(g_lobby_row.log, "row: lobby %s frame=%lld\n", word.c_str(), frame);
            std::fflush(g_lobby_row.log);
            if (word == "leave") {
                (void)link::Close("the row's closed window");
            } else {
                (void)link::Quit();
            }
        }
    }
    if (g_lobby_row.die_frame >= 0 && frame >= g_lobby_row.die_frame) { // DC2_LOBBY_DIE: this copy ends with no word
        std::fprintf(g_lobby_row.log, "row: lobby die frame=%lld\n", frame);
        std::fflush(g_lobby_row.log);
        std::_Exit(0); // (no exit handler: no Leave, no closed word, nothing flushed but the row's own lines, said and flushed above)
    }
    if (g_lobby_row.shot_frame >= 0 && frame >= g_lobby_row.shot_frame) {
        g_lobby_row.shot_frame = -1;
        Shot(frame);
    }
    if (!g_lobby_row.shot_file.empty() && std::filesystem::exists(g_lobby_row.shot_file)) { // DC2_LOBBY_SHOT_FILE
        std::error_code gone;
        if (std::filesystem::remove(g_lobby_row.shot_file, gone); gone) { // (once, where it cannot be taken away)
            g_lobby_row.shot_file.clear();
        }
        Shot(frame);
    }
    if (const link::Now now = link::Status(); now.linked && !now.loading) {
        BodiesLine(static_cast<long long>(now.next) - 1);
    }
    GuestStep();
    PressFrame(frame);
    // Each frame end's wall gap of 50 ms or more on the link, this copy's own loads left out (a load is a load in single player too,
    // as link_row.cpp's "row: link gap"): "row: lobby gap ms=<g> frame=<f> work_ms=<this thread's> kernel_ms=<the process's in the
    // kernel> all_ms=<the process's work> faults=<page faults>" (s8-drop-in: the host's frames through a friend's join; link_row's words).
    // And on the lobby's screen, before any link (a slot's hero changes with no load: lobby-slots).
    if (const link::Now now = link::Status(); (now.linked && !now.loading) || LobbyScreenOpen()) {
        const long long wall = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const coop::testhooks::WorkDone work = coop::testhooks::WorkNow();
        if (const long long gap = wall - g_lobby_row.gap_from_ms - (now.load_ms - g_lobby_row.gap_load_ms); g_lobby_row.gap_from_ms >= 0 && gap >= 50) {
            const coop::testhooks::WorkDone &was = g_lobby_row.gap_work;
            const double share = work.clock > was.clock ? static_cast<double>(work.cycles - was.cycles) / static_cast<double>(work.clock - was.clock) : 0;
            std::fprintf(g_lobby_row.log, "row: lobby gap ms=%lld frame=%lld work_ms=%ld kernel_ms=%lld all_ms=%lld faults=%lu\n", gap, frame,
                         std::lround(share * static_cast<double>(wall - g_lobby_row.gap_from_ms)), work.kernel_ms - was.kernel_ms,
                         work.process_ms - was.process_ms, work.faults - was.faults);
        }
        g_lobby_row.gap_from_ms = wall;
        g_lobby_row.gap_load_ms = now.load_ms;
        g_lobby_row.gap_work = work;
    } else {
        g_lobby_row.gap_from_ms = -1;
    }
    coop::testhooks::LinkLines(frame, [](const std::string &line) { // the lobby's link: its frames summed, a desync, the offer
        std::fprintf(g_lobby_row.log, "%s\n", line.c_str());
        std::fflush(g_lobby_row.log);
    });
}
