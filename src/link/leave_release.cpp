// leave_release.cpp: the one leave step on the game's side, its words, and the session's end (leave_release.hpp;
// s7-leave-release). Jep, 2026-12-14.
#include "coop/link/leave_release.hpp"

#include <cstdio>
#include <iterator>
#include <string>

#include "coop/link/link.hpp"
#include "coop/lobby/seat_saves.hpp"
#include "coop/players/coop_settings.hpp"
#include "coop/players/georama_own.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/players.hpp"
#include "coop/players/records.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swing_body.hpp"
#include "coop/split/local_play.hpp"
#include "coop/session/waited_for.hpp"
#include "coop/state/anchor.hpp"
#include "coop/state/ending_save.hpp"
#include "coop/state/state_carry.hpp"
#include "coop/state/step_live.hpp"
#include "coop/sync-items/things.hpp"
#include "coop/sync-world/words.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/view.hpp"
#include "coop/core/log_line.hpp"

namespace coop::link {
namespace {

enum class Save { kNone, kAsked, kOpen }; // the last ending's save menu for a player taken there

// LOCAL, lifetime: process (it outlives the link it closes). The session's end on this copy: its link to close (an ended out
// taken, the frame that freed its first player stepped first), its title next once no word stands, the mode it asked to end,
// and where it stands for a row's lines. Nothing of the step reads it.
struct Ending {
    bool close = false;
    bool title = false;
    bool mode_left = false;
    int  stage = 0; // 0 none, 1 the link to close, 2 the title due, 3 at the title, 4 in its ending
    EndingScene scene = EndingScene::kNone; // the ending the session ends by
    bool        sent = false;               // ... it goes there from another place
    bool        plays = false;              // ... its link is closed and the ending runs, to the game's own title
    Save               save = Save::kNone;
    state::EndingPlace place; // ... where it was
    session::LeaveWhy at_exit = session::LeaveWhy::kLeft; // LeaveAtExit
    int  over = 0;  // the sessions this copy forgot (its log's count)
};
Ending g_ending;

// CONST. DC1's word for the session's end by its first player's quit (netplay g_quit_note).
constexpr const char *kHostQuitWord = "The host quit: the session has ended.";

// ... and main's for a line that is gone (lobby_talk.cpp, the same in the lobby).
constexpr const char *kHostLostWord = "The host's connection was lost.";

// The session ends here by its first player's quit, or its copy gone: its link closed at the next frame's start, then its title.
void EndedHere(const char *why) {
    g_ending.close = true;
    EndSession(why);
    g_ending.stage = 1;
}

// Each player has back in its bag what its own menu, closed by the ending, still held: this copy's save, made next, holds every bag, those
// of the players who left as well (players bags.cpp TakeBags).
void MenusItemsHome() {
    for (PlayerNo player : AllPlayers()) {
        MenuItemsHome(player);
    }
}

} // namespace

bool ReleaseOut(const session::OutCommand &out, session::Tick frame, bool ended) {
    const PlayerNo player = out.player;
    const bool     quits = session::SaidQuit(out.why);
    const bool     gone = quits || out.why == session::OutWhy::kDropped || out.why == session::OutWhy::kGaveUp;
    if (!gone) { // (a return's out before its In, a going on: still the session's player, its body and hero its own)
        coop::LogLine("link: frame %lld: player %d out (%s): nothing released, it is still the session's\n", static_cast<long long>(frame),
                      player.number(), session::OutWhyName(out.why));
        return false;
    }
    bool           taken = true; // (false: gone by its quit already, taken out of the group and then named left by its leader: said once)
    const bool            in = roster::In(player);
    const roster::Refusal refusal = roster::Apply(roster::Leave{player, quits, sync::Had().apart.Of(player) == Apart::kParted});
    taken = refusal == roster::Refusal::kNone && in; // (one that dropped and quit after: its hero is free now, and it was said gone then)
    if (quits && !taken) { // (gone before it said it quits: its copy's words since put its mods' values back in its row)
        swap::ModValuesOver(player);
    }
    coop::LogLine("link: frame %lld: player %d out (%s): the Roster's leave %s: what it held let go, its hero %s\n",
                  static_cast<long long>(frame), player.number(), session::OutWhyName(out.why),
                  refusal == roster::Refusal::kNone ? "taken" : "refused (not in)", quits ? "free" : "kept for its return");
    if (ended) {
        EndedHere("its first player quit the game: the session has ended");
    }
    return taken || ended;
}

void SayGone(const session::OutCommand &out, bool ended) {
    if (ended) {
        ShowNotice(kHostQuitWord);
    } else {
        ShowPlayerNotice(out.player, ShownName(out.player) + " has left", kRowLeft);
    }
}

void SayJoined(PlayerNo player) {
    ShowPlayerNotice(player, ShownName(player) + " has joined", kRowJoined);
}

void SayArea(PlayerNo player, bool entered) {
    ShowPlayerNotice(player, ShownName(player) + (entered ? " has entered the area" : " has left the area"), entered ? kRowJoined : kRowLeftArea);
}

void HeardEnded(const session::Lockstep &lockstep, std::optional<PlayerNo> apart) {
    if (!apart || g_ending.close || g_ending.title) {
        return;
    }
    const session::Departure &gone = lockstep.DepartureOf(*apart);
    if (gone.leave < 0 || gone.leave_why != session::LeaveWhy::kEnded) {
        return; // (a plain leave of the leader: a copy apart asks to come back, s7-join-edges)
    }
    ShowNotice(kHostQuitWord);
    EndedHere("its first player quit the game while this copy was apart: the session has ended");
}

void HeardHostLost(session::Lockstep &lockstep, PlayerNo host) {
    if (!lockstep.HostGone(host) || g_ending.close || g_ending.title) {
        return;
    }
    ShowNotice(kHostLostWord);
    EndedHere("its first player's copy is gone: the session has ended");
}

void EndingPlays(const session::Lockstep &lockstep, std::optional<PlayerNo> first, EndingScene scene) {
    if (scene == EndingScene::kNone || g_ending.close) {
        return;
    }
    if (!split::EndingPlaysHere()) {
        // (the first player here is at this same step, and comes to its movie by it: told of an ending, it would go there by the other way)
        if (!first || !lockstep.members().Now().in.Has(*first)) {
            g_ending.at_exit = scene == EndingScene::kFirst ? session::LeaveWhy::kFirstEnding : session::LeaveWhy::kLastEnding;
        }
        coop::LogLine("link: the ending plays in this PC's first game: this copy closes\n");
    }
    g_ending.scene = scene;
    g_ending.close = true;
    g_ending.stage = 1;
    coop::LogLine("link: the game's %s ending plays: the session ends here with it\n", scene == EndingScene::kFirst ? "first" : "last");
}

void HeardEnding(const session::Lockstep &lockstep, std::optional<PlayerNo> first) {
    if (g_ending.close || g_ending.title) {
        return;
    }
    for (PlayerNo player : AllPlayers()) {
        const session::Departure &gone = lockstep.DepartureOf(player);
        const bool first_ending = gone.leave_why == session::LeaveWhy::kFirstEnding, last = gone.leave_why == session::LeaveWhy::kLastEnding;
        if (gone.leave < 0 || lockstep.settings().own.Has(player) || !(first_ending || last)) {
            continue;
        }
        EndingPlays(lockstep, first, first_ending ? EndingScene::kFirst : EndingScene::kLast);
        g_ending.sent = g_ending.close;
        return;
    }
}

session::LeaveWhy LeaveAtExit() {
    return g_ending.at_exit;
}

EndingScene EndingDue() {
    return g_ending.close ? g_ending.scene : EndingScene::kNone;
}

void EndingAlone(const wire::PlayerSet &own) {
    if (!g_ending.sent) {
        MenusItemsHome(); // (its scene closed the menus; one sent there has its own open still: TakeTitle)
    }
    for (PlayerNo player : AllPlayers()) {
        if (!own.Has(player) && roster::Apply(roster::Leave{player, true}) == roster::Refusal::kNone) {
            coop::LogLine("link: the ending: player %d let go: this copy's own player goes on alone\n", player.number());
        }
    }
    g_ending.close = false;
    if (g_ending.sent) {
        EndSession("another player's game came to its ending");
        return;
    }
    ForgetNotices(); // (one the ending's scene kept unseen, "Left Area": never over the ending's last picture)
    g_ending.plays = true;
    g_ending.stage = 4;
}

EndingScene EndingSentTo() {
    return g_ending.plays && g_ending.sent ? g_ending.scene : EndingScene::kNone;
}

bool EndingSaves() {
    if (EndingSentTo() != EndingScene::kLast || g_ending.save != Save::kNone) {
        return false;
    }
    g_ending.save = Save::kAsked;
    state::EndingSaveOpen(g_ending.place);
    return true;
}

bool EndingSaveAsked() {
    return g_ending.save == Save::kAsked;
}

void WaitingWord(const session::Lockstep &lockstep, std::optional<PlayerNo> apart) {
    const wire::PlayerSet waited = session::WaitedFor(lockstep, apart, kWaitingWordMs);
    WaitedPlayers         rows{};
    for (PlayerNo player : AllPlayers()) {
        rows[static_cast<std::size_t>(player.row())] = waited.Has(player);
    }
    SayWaitingNotice(rows);
}

void EndSession(const char *why) {
    g_ending.title = true;
    g_ending.mode_left = false;
    g_ending.stage = 2;
    coop::LogLine("link: the session ends on this copy (%s): its title next, once no word stands\n", why);
}

bool SessionCloseDue() {
    return g_ending.close;
}

void SessionClosed() {
    g_ending.close = false;
    g_ending.stage = 2;
}

bool TitleDue(int mode) {
    if (g_ending.plays && g_ending.sent) {
        const bool up = g_ending.save != Save::kNone && state::EndingSaveUp(g_ending.place);
        if (up) {
            g_ending.save = Save::kOpen;
        } else if (g_ending.save == Save::kOpen) {
            g_ending.save = Save::kNone;
            state::EndingSaveExit();
        }
        return false;
    }
    if (!g_ending.title || g_ending.close || g_ending.mode_left || NoticeUp() || !state::AreaMode(mode)) {
        return false;
    }
    g_ending.mode_left = true;
    if (g_ending.sent && g_ending.scene == EndingScene::kLast) {
        g_ending.place = state::EndingPlaceNow(mode); // (its save there names this place: DC1 DCO-320)
    }
    coop::LogLine("link: the session over: this copy's mode %d ends for its title\n", mode);
    return true;
}

bool TakeTitle(int *loop_no, INIT_LOOP_ARG *arg) {
    if (g_ending.plays) { // (its ending's own end: the game's own next mode there is its title)
        if (state::AreaMode(*loop_no)) {
            return false;
        }
        SessionForget(loop_no, arg);
        coop::LogLine("link: the ending is over: the title next\n");
        return true;
    }
    if (!g_ending.title || g_ending.close || (!g_ending.mode_left && g_ending.sent)) {
        return false; // (a mode that ends by itself meanwhile, by a way out, ends for the title too: no place of the host's is loaded or saved again)
    }
    ModeExitPad();
    if (g_ending.sent) {
        MenusItemsHome(); // (its place's end closed the menu, after its link)
        state::EndingMode(loop_no, arg, g_ending.scene == EndingScene::kFirst);
        g_ending.title = g_ending.mode_left = false;
        g_ending.plays = true;
        g_ending.stage = 4;
        return true;
    }
    SessionForget(loop_no, arg);
    coop::LogLine("link: the session over: the title next\n");
    return true;
}

void RecordsStart() {
    static constexpr WholeRecord kStateRecords[] = {
        {"g_fades", Lifetime::kFloor, ResetScriptFades},
    };
    AddWholeRecords(kStateRecords, static_cast<int>(std::size(kStateRecords)));
    sync::Start();
    sync::StartThings();
    state::SetTownBuilt(AnyoneBuilds); // (who builds is players'; state and sync-items include none of it)
    sync::SetTownBuilt(AnyoneBuilds);
    state::SetFishingServed(FishingServed); // (what a fishing has loaded is players')
    state::SetSwingRuns(AnySwingByLead);
    sync::SetTownReloads(TownReloads);
    sync::SetSharedAquarium(SharedAquarium); // (where the shared aquarium is is players'; sync-items includes none of it)
    sync::SetBagBoard([](PlayerNo player) { // (the bags are players' too)
        const std::optional<LiveBag> bag = LiveBagOf(player);
        return bag ? std::span<unsigned char>(bag->board, PlayerUserData::kPlaces * PlayerUserData::kPlaceBytes) : std::span<unsigned char>{};
    });
    SetFishTable(FishTable{sync::FishFind, sync::FishIdOf, sync::FishChanged, sync::FishLeft, sync::FishMoved, sync::FishTimeBy}); // (the table is sync-items'; an act names a fish by it)
    lobby::SeatSavesStart(); // (a seat past the first on this PC: its seat's last profile's saves, at the title already)
}

void SessionForget(int *loop_no, INIT_LOOP_ARG *arg) {
    g_ending = Ending{.stage = 3, .over = g_ending.over + 1};
    ForgetNotices(); // (one a menu kept unseen past its limit: never in the next game)
    (void)TakeQuitAsked(); // (nor a quit whose menu ended with the session)
    StartPlayersSession(); // (every record as a session's start has it: every player out, the place emptied)
    state::TitleMode(loop_no, arg);
    coop::LogLine("link: the session is forgotten: the next one starts as at this copy's boot (%d over)\n", g_ending.over);
}

bool EndingRuns() {
    return g_ending.close || g_ending.plays || g_ending.title;
}

int EndingStage() {
    return g_ending.stage;
}

} // namespace coop::link
