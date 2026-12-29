// party_rows.cpp: under the status of the player this copy draws, a row for every other player, and every player's arrow on
// the floor map (plan.md stage 6; mockup 5, debug\notes\mockups\party-rows, the owner's approval SD 113; DC1's coop_partyhud.cpp).
// Jep, 2026-12-08.
// A row, in player order: the player's face, its name in its colour and, when it is where the view's player is, the game's
// own life row at kLifeScale; else the name of the place it is in, in the game's words. The game's own HUD is not moved and
// nothing of it is covered: the rows start under the status board and keep left of the weapons and the map. A town has no
// board, so the rows sit where it would be. Everything is drawn through ui_native (the game's own parts), and each box is
// kept for the rows' numbers (PartyRowsShown).
// What ails a player stands at the end of its name's line as the status board's own icons, all of them (mockup party-ailments); a long name
// is cut short before them. The board has the drawn player's own icons where the first row begins: the rows start lower while it shows any.
// A notice about a player (notices.hpp; mockup 8) stands in the place of its name, in white, for its time.
// Who plays Spheda where the view's player is has its count under its life bar: hits used of its par, and its ball while it plays (mockup spheda-hits).
// For any count: one row a player but the view's, sized by kMaxPlayers.
#include <chrono>
#include <cstdio>
#include <string>

#include "coop/core/log_line.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/downs.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/players/roster.hpp"
#include "coop/players/shot.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/notices.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"
#include "coop/split/panes.hpp"

namespace coop {
namespace {

// CONST. The mockup's layout in the HUD's own places (the game's 2D space, 512 by 480; the frames are 1280 by 960).
constexpr float kLeft = 23.0f;       // a row's left, which its parts are placed from
constexpr float kTopFloor = 70.0f;   // the first row on a floor: under the status board's tray
constexpr float kTopTown = 10.0f;    // ... in a town, where the board would be
constexpr float kPitch = 38.0f;      // from one row to the next (76 pixels, as the mockup's: 10 free between two rings)
constexpr float kFaceX = 10.8f, kFaceY = 14.0f; // the middle of the face and its ring
constexpr float kNameX = 29.0f, kNameY = 2.0f;
constexpr float kLifeX = 26.8f, kLifeY = 17.8f, kLifeScale = 0.6f; // the game's life row at 0.6 (DC1's was 0.75)
constexpr float kPlaceX = 29.0f, kPlaceY = 17.0f;
constexpr float kAilmentsRight = 171.0f, kAilmentsY = 4.0f; // the ailment icons end over the life bar's end (a place of the screen, whole)
constexpr float kNameGap = 2.0f;                            // between a cut name and the first of them
constexpr float kOwnAilments = 33.0f;                       // how much lower the rows start while the board shows the drawn player's own
constexpr float kLargeMapLeft = 176.0f;                     // what the large map may fill starts here (dng_main.cpp, automap.cpp Draw)
// The ring touches nothing of its row, the screen's edges or the row under it, however many rows there are.
constexpr ui::Box kRing = ui::RingBox(kLeft + kFaceX, kFaceY, ui::PortraitSize::Row); // (from a row's top)
static_assert(kRing.x >= 0.0f && kTopTown + kRing.y >= 0.0f && kRing.h < kPitch);
static_assert(kRing.x + kRing.w < kLeft + kLifeX && kRing.x + kRing.w < kLeft + kNameX && kRing.x + kRing.w < kLeft + kPlaceX);
static_assert(kAilmentsRight < kLargeMapLeft && kTopFloor + kOwnAilments + kRing.y >= ui::kOwnAilmentsBottom);
constexpr float kBoardSlide = 80.0f; // how far the status board slides in (DrawMainUnitStatusBord: 80 * rate - 72)

// LOCAL, lifetime: process. What the last frame drew (the rows' numbers) and a test's word for where a player is. This
// copy's own: nothing of the step reads it.
struct PartyState {
    PartyShown                 shown;
    std::optional<PlayerPlace> choice[kMaxPlayers];
    PlayerFace                 kept_face[kMaxPlayers]{}; // each player's while in, for its row's last word once it left (its hero is free then)
};
PartyState g_party;

PartyBox Kept(const ui::Box &box) {
    return {box.x, box.y, box.w, box.h};
}

std::optional<PlayerPlace> PlaceOf(PlayerNo player) {
    const std::optional<PlayerPlace> &choice = g_party.choice[static_cast<std::size_t>(player.row())];
    return choice && roster::In(player) ? choice : WhereIs(player);
}

// A name cut to the room it has before the ailment icons.
std::string CutTo(std::string name, float room) {
    while (!name.empty() && ui::TextWidth(name.c_str(), ui::TextSize::Name) > room) {
        name.pop_back(); // (a letter of a name is one byte, as in ready_box.cpp)
    }
    return name;
}

// Whether the status board shows icons of the drawn player's own (a floor's alone: a town has no board).
bool BoardShowsAilments(PlayerNo view) {
    const std::optional<PlayerVitals> own = VitalsOf(view);
    return own && own->ailments != 0;
}

void DrawRows(PlayerNo view) {
    const std::optional<PlayerPlace> here = PlaceOf(view);
    const bool                       floor = CurrentPlace() == Place::kDungeon;
    const float                      first = kTopFloor + (floor && BoardShowsAilments(view) ? kOwnAilments : 0.0f);
    float                            top = floor ? first - kBoardSlide * (1.0f - ui::StatusBoardRate()) : kTopTown;
    ui::HudScope                     corner;
    bool                             any = false;
    const bool                       letters = ui::LettersReady();
    for (PlayerNo player : AllPlayers()) {
        PartyRowShown &row = g_party.shown.rows[static_cast<std::size_t>(player.row())];
        row = {};
        const bool               in = roster::In(player);
        std::optional<RowNotice> word = RowNoticeOf(player);
        if (!word && in && !InPlace(player) && RevivedFromAnywhere(player)) { // (nobody walks past it there: its row says it, called or not)
            word = RowNotice{kRowHelp, 1.0f};
        }
        if (player == view || !(in || word)) { // (a player who left keeps its row for its word's time: its face and the word)
            continue;
        }
        if (split::InMyWindow(player)) { // (its own pane is beside this one: the owner's decision 164)
            continue;
        }
        const std::optional<PlayerPlace>  place = in ? PlaceOf(player) : std::nullopt;
        const std::optional<PlayerVitals> vitals = in && place == here ? VitalsOf(player) : std::nullopt;
        row.drawn = true;
        const PlayerFace face = in ? FaceNow(player) : g_party.kept_face[static_cast<std::size_t>(player.row())];
        row.face_chr = face.chr_no;
        const ui::PortraitShown portrait = ui::Portrait(kLeft + kFaceX, top + kFaceY, ui::PortraitSize::Row, face);
        row.face = Kept(portrait.face);
        row.ring = Kept(portrait.ring);
        // (with the life bar alone, and none on a player who is down, as in DC1; while a word stands in the name's place they wait)
        if (vitals && vitals->hp > 0 && !word) {
            row.ailments_at = Kept(ui::Ailments(kAilmentsRight, top + kAilmentsY, vitals->ailments));
            row.ailments = row.ailments_at.w > 0.0f ? vitals->ailments : 0;
        }
        const std::string name = word                  ? std::string(word->words)
                                 : row.ailments != 0 && letters ? CutTo(ShownName(player), row.ailments_at.x - kNameGap - (kLeft + kNameX))
                                                       : ShownName(player);
        std::snprintf(row.name_text, sizeof row.name_text, "%s", name.c_str());
        row.name = !letters ? PartyBox{} : Kept(ui::Text(kLeft + kNameX, top + kNameY, row.name_text, word ? ui::kWhite : PlayerColour(player), ui::TextSize::Name,
                                 word ? word->fade : 1.0f));
        if (word && letters && RowNoticeOf(player)) {
            RowNoticeDrawn(player, row.name.x, row.name.y, row.name.w, row.name.h);
        }
        if (vitals) {
            row.hp = vitals->hp;
            row.hp_max = vitals->hp_max;
            row.life = Kept(ui::LifeRow(kLeft + kLifeX, top + kLifeY, kLifeScale, vitals->hp, vitals->hp_max));
            if (const std::optional<HitsSeen> hits = floor ? HitsSeenOf(player) : std::nullopt; hits) {
                const ui::HitCountShown count = ui::HitCount(kLeft + kLifeX, top + kLifeY, kLifeScale, hits->hits, hits->par, hits->color);
                row.hits = Kept(count.count);
                row.ball = Kept(count.ball);
                row.hits_used = hits->hits;
                row.hits_par = hits->par;
                row.ball_sheet = count.sheet;
                row.ball_color = count.ball.drawn() ? *hits->color : -1;
            }
        } else if (place) {
            std::snprintf(row.place_text, sizeof row.place_text, "%s", ui::PlaceTitle(place->Named()));
            row.place = !letters ? PartyBox{} : Kept(ui::Text(kLeft + kPlaceX, top + kPlaceY, row.place_text, ui::kWhite, ui::TextSize::Words));
        }
        top += kPitch;
        any = true;
    }
    g_party.shown.view = view;
    g_party.shown.frames += any ? 1 : 0;
}

} // namespace

// The face a player's row shows: the hero it plays; who is no hero has the Character page's Monster Transform picture until its monster's own face is there.
int FaceOf(PlayerNo player) {
    const std::optional<Character> character = roster::CharacterOf(player);
    return character ? character->OwnBody().chr_no() : -1;
}

PlayerFace FaceNow(PlayerNo player) {
    const CUserDataManager *const  user = GetUserDataMan();
    const std::optional<Character> character = roster::CharacterOf(player);
    return {FaceOf(player), user != nullptr && character && !character->Person() ? MonsterToLoad(player, *user) : kNoMonster};
}

bool NotAlone(PlayerNo view) {
    for (PlayerNo player : AllPlayers()) {
        if (player != view && roster::In(player)) {
            return true;
        }
    }
    return false;
}

void PartyPicturesFrame() {
    ui::PicturesStep(ViewPlayer().has_value());
}

const PartyShown &PartyRowsShown() {
    return g_party.shown;
}

void SetPartyPlaceChoice(PlayerNo player, std::optional<PlayerPlace> place) {
    g_party.choice[static_cast<std::size_t>(player.row())] = place;
}

} // namespace coop

using namespace coop;

void CoopSeamViewPartyRows(int shown) {
    ReadyBoxesDraw();
    TradeBoxesDraw(shown != 0);
    AlongBoxesDraw(shown != 0); // (the questions' boxes are drawn where the rows are: over the HUD, under the game's windows)
    DownBoxesDraw(shown != 0);
    ItemsBetweenDraw(shown != 0);
    NoticesDraw(shown != 0);    // (the words' clock and a line of the session's; a player's word is drawn in its row below)
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view) { // the plain game
        return;
    }
    ++g_party.shown.asked;
    for (PlayerNo player : AllPlayers()) {
        if (roster::In(player)) {
            g_party.kept_face[static_cast<std::size_t>(player.row())] = FaceNow(player);
        }
    }
    if (shown == 0) {
        for (PartyRowShown &row : g_party.shown.rows) {
            row = {};
        }
        return;
    }
    PaneWordsDraw();
    const auto began = std::chrono::steady_clock::now();
    DrawRows(*view);
    if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(); ms > 5.0) {
        coop::LogLine("view: the party's rows took %.1f ms of a frame\n", ms); // (something made as it is first drawn)
    }
}

void CoopSeamViewMapArrows(int start) {
    const std::optional<PlayerNo> view = ViewPlayer();
    if (!view || !NotAlone(*view)) {
        return;
    }
    if (start == 0) {
        ui::PlayerColourOut();
        return;
    }
    const std::optional<PlayerPlace> here = PlaceOf(*view);
    for (PlayerNo player : AllPlayers()) { // the others first: the view's own arrow, the game's, is drawn last, on top
        const bool there = player != *view && roster::In(player) && PlaceOf(player) == here && BodyOf(player) != nullptr;
        g_party.shown.arrow[static_cast<std::size_t>(player.row())] = there || player == *view;
        if (there) {
            ui::MapArrow(BodyOf(player), player);
        }
    }
    ++g_party.shown.arrow_frames;
    ui::PlayerColourIn(*view);
}
