// shot.cpp: Spheda, a ball for each player (shot.hpp; s10-spheda-two). Jep, 2026-12-25.
// DC1's answer, followed: each player's game of its own beside the others' (coop_fishing.cpp). DC2 differs: a shot is an event script, so it
// runs in its player's event slot, and the ball is two models of the floor's scene, drawn once a ball; and a ball in the hole ends nobody
// else's try, for the fewest hits count, not who was first (Jep, 12-26).
#include "coop/players/shot.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/body_files.hpp"
#include "coop/players/event_program.hpp"
#include "coop/players/event_slot.hpp"
#include "coop/players/game_api.hpp"
#include "coop/players/pads.hpp"
#include "coop/players/players.hpp"
#include "coop/players/rod.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/swing_body.hpp"
#include "coop/players/story_call.hpp"
#include "coop/players/taker.hpp"
#include "coop/players/valley_tries.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/checksum.hpp"

namespace coop {
namespace {

// The course's scene characters (minigame.luau set_up_sphida_course: the ball in its two colours, the pin's two parts).
constexpr int kBalls[] = {8, 9}, kPins[] = {10, 11}, kCourse[] = {8, 9, 10, 11};
constexpr int kLastCharacter = DNG_CHARA_SLOT_EVENT + DNG_CHARA_EVENT_NUM;
constexpr int kMedalGiven = 128;      // DNG_FLOOR_SAVE.flag, by minigame.luau finish_sphida_round: this floor's Spheda medal is in the purse
constexpr int kValleyTalk = 500, kValleyExit = 520; // s17's Monica, who asks whether to stop, and its way out: each takes everyone on
constexpr int kMonicas[] = {13, 14};  // s17's Monica in the scene, and what she holds
constexpr int kRoundFade = 30; // s17.luau finish_round, before the question
constexpr float kChestApart = 24.0f; // two chests nearer than this stand in one another

struct BallModel {
    float at[4]{}, turn[4]{};
    int   active = 0;
};

// What CSphida holds of one player's play.
struct Ball {
    CPowGage  gage;
    int       play = 0, minimap = 0, line = 0, panel = 0;
    float     line_at[5][4]{};
    float     at[4]{};
    int       color = 0, par = 0;
    float     map_at[4]{};
    int       map_level = 0;
    float     spin_x = 0.0f, spin_y = 0.0f;
    int       club = 0;
    float     carry = 0.0f;
    int       last = 0;
    int       rounds = 0; // Balance Valley's, of the par used up (the script counts them in the place's local counter 0)
    int       hits = 0; // not the game's, which counts down alone: how many of the par went, a miss and a moved ball among them, as it takes them
    BallModel model[2];
};

enum class Hole { kNone, kIn, kChest }; // not in; in, its prize to come; its prize stands

// SHARED, lifetime: floor. By the player's row, seated or not: its ball on this floor's course, as it lies while it is not in, and as it lay
// before the shot that runs; whether it is in the hole, and the pin as its player sees it (the script takes it away as the ball drops in, and
// the others play on to it); and its count, which its friends see on after the course. Whoever comes later finds the course's own start there.
// Summed: the player part "ball"; sum: carried.
struct BallRow {
    Ball now, before;
    Hole hole = Hole::kNone;
    bool pins[2] = {true, true};
    int  holed_hits = 0;               // with its ball in the hole: the hits it went in with
    valley::Try ended = valley::Try::kOpen; // Balance Valley's: its try is over, and it waits for the others'
    valley::Asks asks = valley::Asks::kNot;  // ... its par is used up: it goes to Monica's question, or waits for a friend at it
    int  last_hits = 0, last_par = 0;  // ... of the course that is gone (0: none, or no hit)
};
BallRow g_balls[kMaxPlayers];
// SHARED, lifetime: floor. Whether the rows are this floor's course's; the ball it lays down for each; the fewest hits a ball went in with
// (0: none yet), which outlives the course. Summed: the world part "course"; sum: carried.
struct Course {
    bool stands = false;
    Ball laid;
    int  best = 0;
    valley::Try way = valley::Try::kOpen; // Balance Valley's: the scene of everyone's tries is asked, as this end of one
};
Course g_course;
// SHARED, lifetime: tick. Whose ball is in the game's values, and the floor's own meanwhile; whose step of Spheda runs.
struct BallHeld {
    std::optional<PlayerNo> of, steps;
    std::optional<ShooterBodyIn> *starts = nullptr; // the shot this step begins: its script runs to its first wait in it
    bool                    symbols = false; // the small map's marks are drawn, a ball at a time
    bool                    aside = false;   // WithBallsAside runs: the pin is drawn already
    Ball                    floor;
    bool                    pins[2] = {true, true};
};
BallHeld g_ball_in;
// LOCAL, lifetime: process. The player this copy seats, for the day it plays on alone.
std::optional<PlayerNo> g_ball_here;

bool FadesOut() {
    return DngMainScene->fade.mode == FADE_MODE_OUT; // (black too, until something fades in)
}

// Another's shot is at the question of a round (s17.luau ask_retry_after_miss), or on its way there.
bool FriendAsks(PlayerNo player) {
    for (PlayerNo asks : AllPlayers()) {
        if (asks != player && Shoots(asks) && g_balls[asks.row()].asks == valley::Asks::kAsks) {
            return true;
        }
    }
    return false;
}

Ball BallThere() {
    const CSphida &sphida = *GetSphidaPtr();
    Ball           ball;
    ball.gage = sphida.pow_gage;
    ball.play = sphida.play_flag;
    ball.minimap = sphida.minimap_flag;
    ball.line = sphida.mm_line_flag;
    ball.panel = sphida.status_flag;
    std::copy_n(&sphida.mm_line_pos[0][0], 20, &ball.line_at[0][0]);
    std::copy_n(sphida.ball_pos, 4, ball.at);
    ball.color = sphida.ball_col;
    ball.par = sphida.par_count;
    std::copy_n(sphida.map_view_pos, 4, ball.map_at);
    ball.map_level = sphida.mini_level;
    ball.spin_x = sphida.spin_mark_pos_x;
    ball.spin_y = sphida.spin_mark_pos_y;
    ball.club = sphida.club_no;
    ball.carry = sphida.carry;
    ball.last = sphida.last_challenge;
    ball.rounds = ValleyHere() ? GetLocalCnt(0) : 0;
    for (int i = 0; i < 2; ++i) {
        if (CCharacter2 *model = DngMainScene->GetCharacter(kBalls[i]); model != nullptr) {
            model->GetPosition(ball.model[i].at);
            model->GetRotation(ball.model[i].turn);
            ball.model[i].active = DngMainScene->IsActive(SCENE_DATA_CHARA, kBalls[i]);
        }
    }
    return ball;
}

void Show(int slot, bool active) {
    if (active) {
        DngMainScene->SetActive(SCENE_DATA_CHARA, slot);
    } else {
        DngMainScene->ResetActive(SCENE_DATA_CHARA, slot);
    }
}

void PutBall(const Ball &ball) {
    CSphida &sphida = *GetSphidaPtr();
    sphida.pow_gage = ball.gage;
    sphida.play_flag = ball.play;
    sphida.minimap_flag = ball.minimap;
    sphida.mm_line_flag = ball.line;
    sphida.status_flag = ball.panel;
    std::copy_n(&ball.line_at[0][0], 20, &sphida.mm_line_pos[0][0]);
    std::copy_n(ball.at, 4, sphida.ball_pos);
    sphida.ball_col = ball.color;
    sphida.par_count = ball.par;
    std::copy_n(ball.map_at, 4, sphida.map_view_pos);
    sphida.mini_level = ball.map_level;
    sphida.spin_mark_pos_x = ball.spin_x;
    sphida.spin_mark_pos_y = ball.spin_y;
    sphida.club_no = ball.club;
    sphida.carry = ball.carry;
    sphida.last_challenge = ball.last;
    if (ValleyHere()) {
        SetLocalCnt(0, ball.rounds);
    }
    for (int i = 0; i < 2; ++i) {
        if (CCharacter2 *model = DngMainScene->GetCharacter(kBalls[i]); model != nullptr) {
            float at[4], turn[4];
            std::copy_n(ball.model[i].at, 4, at);
            std::copy_n(ball.model[i].turn, 4, turn);
            model->SetPosition(at);
            model->SetRotation(turn);
            Show(kBalls[i], ball.model[i].active != 0);
        }
    }
}

bool CourseHere() {
    const CSphida *sphida = GetSphidaPtr();
    return sphida != nullptr && sphida->play_flag != 0 && sphida->omake_mode == 0; // (the bonus course is the title's Extras: no session is there)
}

// The ball that is in, as the game has it now, with the hits its par went down by since it came in.
Ball BallInNow() {
    const Ball &was = g_balls[g_ball_in.of->row()].now;
    Ball        ball = BallThere();
    ball.hits = ball.par > was.par ? 0 : was.hits + was.par - ball.par; // (a new round's par: counted from nothing)
    return ball;
}

// The floor's course is new to the rows: every row's ball is the one the game laid down, with its par.
void StandCourse() {
    Ball ball = BallThere();
    for (BallRow &row : g_balls) {
        row = BallRow{};
        row.now = row.before = ball;
    }
    g_course.laid = ball;
    ball.model[0].active = ball.model[1].active = 0; // (outside a player's part no ball is in: WithBallsAside draws each)
    PutBall(ball);
    g_course.stands = true;
    LogLine("players: a Spheda course stands: a ball and %d shots for each player", ball.par);
}

void ForgetCourse() {
    for (PlayerNo player : AllPlayers()) {
        const std::optional<HitsSeen> seen = HitsSeenOf(player);
        BallRow                      &row = g_balls[player.row()];
        row = BallRow{};
        if (seen && seen->hits > 0) {
            row.last_hits = seen->hits;
            row.last_par = seen->par;
        }
    }
    g_course.stands = false;
}

// The course is over for everyone: its characters go as the shot's script lets them go (event_func.cpp _DELETE_CHARA).
void CloseCourse(const char *why) {
    BallOut();
    for (int slot : kCourse) {
        if (const int block = DngMainScene->GetCharaTexb(slot); block >= 0) {
            mgTexManager.DeleteBlock(block);
        }
        DngMainScene->DeleteChara(slot);
    }
    GetSphidaPtr()->play_flag = 0;
    ForgetCourse();
    LogLine("players: the Spheda course is over: %s", why);
}

// The scene all their tries end in, the gifts and the next floor: s17's own event of a shot, once more, as the place's (AsAnswered).
void AskWayOn(PlayerNo player, valley::Try ended) {
    if (g_course.way != valley::Try::kOpen) {
        return;
    }
    g_course.way = ended;
    LogLine("players: every try in the valley is over: the way on opens by player %d's (%s)", player.number(), ended == valley::Try::kIn ? "in the hole" : "not in");
    for (PlayerNo each : AllPlayers()) { // (finish_round's last lines, for every hero of the scene: one who began no try too)
        if (InPlace(each)) {
            HandsAsPlaceHas(each);
        }
    }
    AskFloorEvent(player, SPHIDA_EVENT_SHOT);
}

void WayOnSettles() {
    if (!ValleyHere() || AskedNow().event) {
        return;
    }
    valley::Row rows[kMaxPlayers];
    for (PlayerNo player : AllPlayers()) {
        const BallRow &row = g_balls[player.row()];
        rows[player.row()] = {InPlace(player), row.now.hits > 0 || row.now.rounds > 0 || Shoots(player), row.ended};
    }
    if (const std::optional<valley::WayOn> way = valley::OpensFor(rows)) {
        AskWayOn(way->of, way->ended);
    }
}

// This copy plays on alone (no session holds its player any more): the game's one ball is that player's.
void GoOnAlone() {
    const PlayerNo here = g_ball_here.value_or(*PlayerNo::FromRow(0));
    BallOut();
    const Ball ball = g_balls[here.row()].now;
    if (const valley::Try ended = g_balls[here.row()].ended; ended != valley::Try::kOpen) { // (it waited for who is gone)
        AskWayOn(here, ended);
        return;
    }
    if (ball.play == 0) {
        CloseCourse("this copy goes on alone, its player has no ball left");
        return;
    }
    PutBall(ball);
    ForgetCourse();
}

void CourseSettles() {
    if (!CourseHere()) {
        if (g_course.stands) {
            ForgetCourse();
        }
        return;
    }
    if (!g_course.stands) {
        StandCourse();
        return;
    }
    bool any = false;
    for (PlayerNo player : AllPlayers()) {
        // (Who drops comes back to its ball; who quits gives its number up, and whoever has that next begins at the course's start.)
        if (roster::Of(player).said_quit) {
            g_balls[player.row()] = BallRow{g_course.laid, g_course.laid};
        }
        const BallRow &row = g_balls[player.row()];
        any = any || (InPlace(player) && (row.now.play != 0 || row.ended != valley::Try::kOpen || Shoots(player)));
    }
    if (!any) {
        CloseCourse("nobody here has a ball left");
        return;
    }
    WayOnSettles();
}

void BallPart(PlayerNo player, state::Fields &fields) {
    const Ball     ball = g_ball_in.of == player ? BallInNow() : g_balls[player.row()].now;
    const BallRow &row = g_balls[player.row()];
    const int      hole = static_cast<int>(row.hole), ended = static_cast<int>(row.ended), asks = static_cast<int>(row.asks);
    fields.Field("play", &ball.play, sizeof ball.play);
    fields.Field("at", ball.at, sizeof ball.at);
    fields.Field("color", &ball.color, sizeof ball.color);
    fields.Field("par", &ball.par, sizeof ball.par);
    fields.Field("last", &ball.last, sizeof ball.last);
    fields.Field("hits", &ball.hits, sizeof ball.hits);
    fields.Field("hole", &hole, sizeof hole);
    fields.Field("rounds", &ball.rounds, sizeof ball.rounds);
    fields.Field("ended", &ended, sizeof ended);
    fields.Field("asks", &asks, sizeof asks);
    fields.Field("holed_hits", &row.holed_hits, sizeof row.holed_hits);
    fields.Field("last_hits", &row.last_hits, sizeof row.last_hits);
    fields.Field("last_par", &row.last_par, sizeof row.last_par);
    fields.Field("gage", &ball.gage.count, sizeof ball.gage.count);
    fields.Field("gage_state", &ball.gage.state, sizeof ball.gage.state);
}

void CoursePart(state::Fields &fields) {
    const int stands = g_course.stands ? 1 : 0, way = static_cast<int>(g_course.way);
    fields.Field("stands", &stands, sizeof stands);
    fields.Field("way", &way, sizeof way);
    fields.Field("best", &g_course.best, sizeof g_course.best);
}

} // namespace

bool OwnShots() {
    return OwnEvents() && CurrentPlace() == Place::kDungeon;
}

bool ValleyHere() {
    if (CurrentPlace() != Place::kDungeon || DngMainScene == nullptr) {
        return false;
    }
    const char *const map = DngMainScene->GetMapName(DngMainScene->active_map);
    return map != nullptr && std::string_view(map) == "s17";
}

bool ValleysOwn(int slot) {
    return std::ranges::find(kMonicas, slot) != std::end(kMonicas) && ValleyHere();
}

bool IsSphedaEvent(int event_no) {
    return event_no == SPHIDA_EVENT_SHOT || event_no == SPHIDA_EVENT_NEAR_BALL || event_no == SPHIDA_EVENT_NEAR_BALL_LAST;
}

bool IsSpheda(PlayerNo player) {
    return IsSphedaEvent(EventNumber(player));
}

bool Shoots(PlayerNo player) {
    return EventNumber(player) == SPHIDA_EVENT_SHOT;
}

std::optional<PlayerNo> ShooterNow() {
    for (PlayerNo player : AllPlayers()) {
        if (Shoots(player)) {
            return player;
        }
    }
    return std::nullopt;
}

bool HasBall(PlayerNo player) {
    return g_course.stands && InPlace(player) && g_balls[player.row()].now.play != 0;
}

void BallIn(PlayerNo player) {
    if (!g_course.stands || g_ball_in.of || GetSphidaPtr() == nullptr) {
        return;
    }
    const BallRow &row = g_balls[player.row()];
    g_ball_in.floor = BallThere();
    PutBall(row.now);
    for (int i = 0; i < 2 && !g_ball_in.aside; ++i) {
        g_ball_in.pins[i] = DngMainScene->IsActive(SCENE_DATA_CHARA, kPins[i]) != 0;
        Show(kPins[i], row.pins[i] || !IsSpheda(player)); // (its try over, the pin the others play to is there for it too)
    }
    g_ball_in.of = player;
}

void BallOut() {
    if (!g_ball_in.of) {
        return;
    }
    if (!g_course.stands || GetSphidaPtr() == nullptr) {
        g_ball_in.of.reset();
        return;
    }
    BallRow &row = g_balls[g_ball_in.of->row()];
    row.now = BallInNow();
    g_ball_in.of.reset();
    PutBall(g_ball_in.floor);
    for (int i = 0; i < 2 && !g_ball_in.aside; ++i) {
        row.pins[i] = DngMainScene->IsActive(SCENE_DATA_CHARA, kPins[i]) != 0;
        Show(kPins[i], g_ball_in.pins[i]);
    }
}

bool AsBallOf(PlayerNo player, const std::function<void()> &work) {
    if (!HasBall(player)) {
        return false;
    }
    const std::optional<PlayerNo> held = g_ball_in.of;
    if (held == player) {
        work();
        return true;
    }
    BallOut();
    BallIn(player);
    work();
    BallOut();
    if (held) {
        BallIn(*held);
    }
    return true;
}

void WithBallsAside(const std::function<void()> &once) {
    if (!g_course.stands) {
        return;
    }
    const std::optional<PlayerNo> in = g_ball_in.of;
    bool                          shown[kLastCharacter]{};
    for (int slot = kPins[0]; slot < kLastCharacter; ++slot) {
        shown[slot] = DngMainScene->IsActive(SCENE_DATA_CHARA, slot) != 0;
        if (shown[slot]) {
            Show(slot, false);
        }
    }
    g_ball_in.aside = true;
    for (PlayerNo player : AllPlayers()) {
        if (player != in) {
            AsBallOf(player, once);
        }
    }
    g_ball_in.aside = false;
    for (int slot = kPins[0]; slot < kLastCharacter; ++slot) {
        if (shown[slot]) {
            Show(slot, true);
        }
    }
}

void SphedaSteps(CSphida *sphida, const std::function<void(PlayerNo, const std::function<void()> &)> &with_camera) {
    if (sphida == nullptr) {
        return;
    }
    CourseSettles();
    if (!g_course.stands) {
        return;
    }
    EachMemberPass(
        [&](std::optional<PlayerNo> player) {
            if (!player) {
                return;
            }
            if (IsResident(*player)) {
                g_ball_here = player;
            }
            BallIn(*player);
            g_ball_in.steps = player;
            const auto camera = DngMainScene->active_camera;
            {
                std::optional<ShooterBodyIn> starts;
                g_ball_in.starts = &starts;
                with_camera(*player, [&] { sphida->Step(); });
                g_ball_in.starts = nullptr;
            }
            g_ball_in.steps.reset();
            if (HasEvent(*player)) {
                EventBegunInStep(*player, camera); // (the slot, and the ball with it, goes out with the pass)
            } else {
                DngMainScene->active_camera = camera; // (a press that started nothing had named the event's)
                BallOut();
            }
        },
        [](PlayerNo player) { return HasBall(player) && !AskedNow().event && EventCanStart(player) && !EventJustEnded(player); }); // (the press that shut the last words begins no shot)
}

void SphedaAlone() {
    if (g_course.stands && GetSphidaPtr() != nullptr && DngMainScene != nullptr) {
        GoOnAlone();
    }
}

bool SphedaStarting() {
    return g_ball_in.steps.has_value();
}

bool SphedaStarts(int event_no) {
    const PlayerNo player = *g_ball_in.steps;
    if (!IsSphedaEvent(event_no)) {
        return false;
    }
    if (event_no == SPHIDA_EVENT_SHOT) { // (the one bank its script enters, with its models: sphida_shot)
        ReadBanksAhead({"snd2/mon/en_900.sound.json"}, "a Spheda shot's");
    }
    NoteBallBefore(player);
    if (!BeginEventInStep(player, event_no)) {
        return false;
    }
    g_ball_in.starts->emplace(player); // (Balance Valley's script asks who shoots, and with what, before its first wait)
    return true;
}

void NoteBallBefore(PlayerNo player) {
    g_balls[player.row()].before = BallInNow();
    g_balls[player.row()].asks = valley::Asks::kNot;
}

void SphedaTicked(PlayerNo player) {
    if (!g_course.stands || g_ball_in.of != player) {
        return;
    }
    CSphida &sphida = *GetSphidaPtr();
    sphida.red_mark.draw_request = 0; // (the event's own step of Spheda asks the ball's mark, which the field's draw would show)
    // The script hides the ball in both colours on the tick it is in the hole, and at no other but as the par is used up
    // (d01_1.luau sphida_shot; s17.luau consume_par_stroke, whose course is played on).
    if (BallRow &row = g_balls[player.row()]; Shoots(player) && row.hole == Hole::kNone && sphida.play_flag != 0 && sphida.par_count > 0 && !DngMainScene->IsActive(SCENE_DATA_CHARA, kBalls[0]) &&
        !DngMainScene->IsActive(SCENE_DATA_CHARA, kBalls[1])) {
        row.hole = Hole::kIn;
        row.holed_hits = BallInNow().hits + 1; // (the par goes down for it as the shot ends: minigame.luau consume_sphida_shot)
        LogLine("players: player %d's ball is in the hole", player.number());
    }
}

bool TryEnds(PlayerNo player) {
    if (!g_course.stands || g_ball_in.of != player || !Shoots(player) || !ValleyHere()) {
        return false;
    }
    BallRow       &row = g_balls[player.row()];
    const CSphida &sphida = *GetSphidaPtr();
    row.ended = valley::EndOf({.holed = row.hole != Hole::kNone, .playing = sphida.play_flag != 0, .par = sphida.par_count, .goes_out = FadesOut(),
                               .rounds_before = row.before.rounds, .rounds = GetLocalCnt(0)});
    return row.ended != valley::Try::kOpen;
}

bool RoundWaits(PlayerNo player) {
    BallRow &row = g_balls[player.row()];
    if (g_ball_in.of != player || row.asks != valley::Asks::kWaits) {
        return false;
    }
    if (FriendAsks(player)) {
        return true;
    }
    row.asks = valley::Asks::kAsks;
    DngMainScene->fade.FadeOut(kRoundFade, 0.0f, 0.0f, 0.0f); // (the script's own, from here: it counts the frames of it as it goes on)
    LogLine("players: player %d's question of another round comes now", player.number());
    return false;
}

void RoundAsks(PlayerNo player) {
    BallRow &row = g_balls[player.row()];
    if (!g_course.stands || g_ball_in.of != player || !Shoots(player) || !ValleyHere() || row.asks != valley::Asks::kNot || Holed(player) || GetSphidaPtr()->par_count > 0 || !FadesOut()) {
        return;
    }
    row.asks = FriendAsks(player) ? valley::Asks::kWaits : valley::Asks::kAsks;
    if (row.asks == valley::Asks::kWaits) {
        DngMainScene->fade.ResetFade(); // (it sees the valley till then)
        LogLine("players: player %d waits, seeing the valley, for a friend at the question of another round", player.number());
    }
}

bool TryHolds(PlayerNo player, int event_no) {
    if ((event_no != kValleyTalk && event_no != kValleyExit) || !ValleyHere()) {
        return false;
    }
    for (PlayerNo shoots : AllPlayers()) {
        if (shoots != player && IsSpheda(shoots)) {
            story_call::NoteWaits(shoots, player);
            LogLine("players: player %d's press on the valley's event %d asks nothing: player %d shoots", player.number(), event_no, shoots.number());
            return true;
        }
    }
    return false;
}

bool WayOnAsked(int event_no) {
    return event_no == SPHIDA_EVENT_SHOT && g_course.way != valley::Try::kOpen;
}

std::shared_ptr<void> AnswersAhead(const CRunScript &script, int event_no) {
    return WayOnAsked(event_no) ? std::make_shared<ShotAnswers>(&script, event_no, g_course.way == valley::Try::kIn ? 1 : 2) : nullptr;
}

void AsAnswered(int event_no, const std::function<void()> &start) {
    if (!WayOnAsked(event_no)) {
        start();
        return;
    }
    const ShotAnswers answers(&EventScript, event_no, g_course.way == valley::Try::kIn ? 1 : 2);
    if (!answers.ok) {
        LogLine("players: the valley's script has no shot to answer: no way on by it");
        return;
    }
    SetLocalCnt(0, g_course.way == valley::Try::kTenth ? valley::kRounds - 1 : 0); // (the script counts this one, and asks no more at the tenth)
    DngMainScene->fade.FadeOut(1, 0.0f, 0.0f, 0.0f); // (its scenes begin on the black a shot ends with)
    DngMainScene->fade.alpha = 128.0f;
    start();
}

void SphedaCut(PlayerNo player) {
    if (!g_course.stands || g_ball_in.of != player) {
        return;
    }
    BallRow &row = g_balls[player.row()];
    if (ValleyHere()) {
        for (int slot : kMonicas) { // (a shot hides her)
            if (CCharacter2 *const monica = DngMainScene->GetCharacter(slot); monica != nullptr) {
                Show(slot, true);
                if (GetLocalCnt(0) > row.before.rounds) { // (the question's motions lie in this event's memory)
                    monica->DeleteExtMotion();
                }
            }
        }
    }
    if (row.ended != valley::Try::kOpen) { // (it is no cut: its try is over)
        GetSphidaPtr()->play_flag = 0;
        for (int slot : kBalls) {
            Show(slot, false);
        }
        return;
    }
    if (row.hole == Hole::kChest) { // (its prize stands: its try is done)
        GetSphidaPtr()->play_flag = 0;
        return;
    }
    row.hole = Hole::kNone;
    for (int slot : kPins) {
        Show(slot, true);
    }
    row.now = row.before;
    PutBall(row.before);
}

std::optional<BallSeen> BallSeenOf(PlayerNo player) {
    if (!g_course.stands || g_balls[player.row()].now.play == 0) {
        return std::nullopt;
    }
    const Ball &ball = g_balls[player.row()].now;
    return BallSeen{{ball.at[0], ball.at[1], ball.at[2]}, ball.color, ball.par, static_cast<float>(ball.gage.count)};
}

std::optional<HitsSeen> HitsSeenOf(PlayerNo player) {
    const BallRow &row = g_balls[player.row()];
    if (!g_course.stands) {
        return row.last_hits > 0 ? std::optional(HitsSeen{row.last_hits, row.last_par, std::nullopt}) : std::nullopt;
    }
    const Ball ball = g_ball_in.of == player ? BallInNow() : row.now;
    const bool holed = row.hole != Hole::kNone;
    const int  hits = holed ? row.holed_hits : ball.hits;
    if (hits == 0 && !Shoots(player)) {
        return std::nullopt;
    }
    return HitsSeen{hits, ball.hits + ball.par, holed || ball.play == 0 ? std::nullopt : std::optional(ball.color)};
}

bool Holed(PlayerNo player) {
    return g_balls[player.row()].hole != Hole::kNone;
}

int FewestHits() {
    return g_course.best;
}

void ResetBall(PlayerNo player) {
    g_balls[player.row()] = BallRow{};
}

void ResetCourse() {
    g_course = Course{};
}

void ResetBallIn() {
    g_ball_in = BallHeld{};
}

void ShotStart() {
    state::AddPlayerPart("ball", BallPart);
    state::AddWorldPart("course", CoursePart);
}

} // namespace coop

using namespace coop;

// _DELETE_CHARA (event_func.cpp), first: 1 keeps the course's characters as one player's shot ends. The script lets them go when its player's
// par is used up or its ball is in the hole; the others may have a ball still, and the course goes when nobody has (CourseSettles).
int CoopSeamScriptCharaKept(int slot) {
    return g_course.stands && EventScriptOf() && IsSpheda(*EventScriptOf()) && std::ranges::find(kCourse, slot) != std::end(kCourse) ? 1 : 0;
}

// _POST_TREASURE_BOX (event_func.cpp), before the chest stands: the prize of a ball in the hole, whose try is done with it. The fewest
// of the tries are the floor's. A chest stands at the pin already: this one's place is a free one beside it.
void CoopSeamSphedaPrize(float *position) {
    const std::optional<PlayerNo> player = EventScriptOf();
    if (!player || g_ball_in.of != player || !Shoots(*player) || g_balls[player->row()].hole != Hole::kIn) {
        return;
    }
    g_balls[player->row()].hole = Hole::kChest;
    const int hits = g_balls[player->row()].holed_hits;
    if (g_course.best == 0 || hits < g_course.best) {
        g_course.best = hits;
    }
    if (TreasureBoxMan->CheckArea(position, kChestApart) == 0 &&
        !FreeSpotBeside(*player, position, 0.0f, position, kChestApart)) {
        LogLine("players: no free spot beside the chest at the pin: player %d's prize stands on it", player->number());
    }
    LogLine("players: player %d's prize stands at %.1f,%.1f,%.1f: %d hits, the floor's fewest %d", player->number(), static_cast<double>(position[0]),
            static_cast<double>(position[1]), static_cast<double>(position[2]), hits, g_course.best);
}

// _GET_FLOOR_INFO (event_func.cpp), how often the floor's hole was played, last: as a shot ends, its ball done, the script reads it for the
// floor's one medal, which goes with the first time (minigame.luau finish_sphida_round). Another ball may have gone in since this one, so the
// first time is while no medal was given.
void CoopSeamSphedaCount(int *times, int flag) {
    const std::optional<PlayerNo> player = EventScriptOf();
    if (!OwnShots() || !player || !Shoots(*player) || GetSphidaPtr() == nullptr || GetSphidaPtr()->play_flag != 0) {
        return;
    }
    *times = (flag & kMedalGiven) != 0 ? std::max(*times, 2) : 1;
}

// _GET_ACTIVE_CHR_NO and _GET_EQUIP_ITEMNO (event_func.cpp), last: a shot's script asks for the one hero the game lets play, and what that one wears
// (minigame.luau check_sphida_club). Whoever shoots by the lead is that one, with its own club; any other script has the game's own answer.
static bool AsksOfSwinger() {
    return EventScriptOf() && Shoots(*EventScriptOf()) && SwingsByLead(*EventScriptOf());
}

void CoopSeamSphedaHero(int *chr_no) {
    if (AsksOfSwinger()) {
        *chr_no = USER_CHARA_MAX;
    }
}

void CoopSeamSphedaClub(int *item_no) {
    if (AsksOfSwinger()) {
        *item_no = rod::Slot()->item_no;
    }
}

// CSphida::DrawMiniMapSymbol, first: 1 when it was drawn for each ball, the shot's line for the ball that is in alone.
int CoopSeamSphidaSymbols(CSphida *sphida, CMiniMapSymbol *symbol) {
    if (g_ball_in.symbols || !g_course.stands) {
        return 0;
    }
    g_ball_in.symbols = true; // (the draws below come through here again)
    const std::optional<PlayerNo> in = g_ball_in.of;
    for (PlayerNo player : AllPlayers()) {
        AsBallOf(player, [&] {
            const int line = sphida->mm_line_flag;
            sphida->mm_line_flag = player == in ? line : 0;
            sphida->DrawMiniMapSymbol(symbol);
            sphida->mm_line_flag = line;
        });
    }
    g_ball_in.symbols = false;
    return 1;
}
