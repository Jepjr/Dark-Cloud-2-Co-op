// georama_own.hpp: each player's own Georama editor (s9-georama-own; DC1's coop_georama_own.cpp: SaveEditor, LoadEditor). Jep, 2026-12-19.
// The game has one editor and says that it is open in the town's one loop mode (EditLoop_Mode), which the walk, the talk, the menu and
// the draw read too. Here the town's loop mode stays the walk's; the mode a player builds in is that player's record, a line of the
// swap set as the editor's own statics are (editmode.cpp, swap_set.cpp), and is the town's only around a pass of that player's
// (BuilderPass), in which the game's own editor runs.
#pragma once

#include <optional>

#include "coop/core/player_types.hpp"
#include "coop/players/place_anime.hpp"
#include "coop/players/player_table.hpp"

class CEditMap;
class CScene;

namespace coop {

// Whether each builder here has an editor of its own: members in a town. False: the plain game.
bool OwnEditors();
// The player builds (its record's mode: the editor, the wait before its parts menu, or that menu).
bool Builds(PlayerNo player);
// The angle of the player's edit camera on this copy, for its pad's read (PlayerInput.yaw: pads.cpp): while it builds, its stick is turned by
// the view it builds in. Nothing: it does not build, or the town has no edit camera.
std::optional<float> BuilderYaw(PlayerNo player);
// The town is being built by anyone (or, with one editor, is in the Georama mode).
bool AnyoneBuilds();
// The player's parts menu is its own (s9-georama-parts-menu): its copy alone opens, runs and draws it, the town walks on, and what it
// does to the world is the player's acts. False: the game's one menu, which holds the town (a lone member).
bool OwnPartsMenu(PlayerNo player);
// The player's own parts menu is open, or about to open on its copy, or its answer is on its way (its record's mode, on every copy).
bool InPartsMenu(PlayerNo player);
// How many other builders have that part in hand (each keeps one of those held for itself: DC1's ReserveBuildersHeld).
int PartsInHandBeside(PlayerNo player, int part);
// The own parts menu's acts (ActKind). kParts: so many of a part made (c.no 0) or scrapped (1): the part in quantity, the count a.no +
// 100 * b.no. kPay: so many of an item out of the builder's bag, or a scrap's given back (a.hero 1): the item a.no + 100 * b.no, the count
// quantity + 256 * c.no. kGeoStone: what the open told the player of: which (GeoStone) and the group of kGeoBits places in a.no (which + 4
// * group), the town or dungeon in b.no, the group's bits in quantity and c.no. kPartsAnswer, kPartsPaint: the close's answer: its end code
// (c.no), part (quantity, kPartNone none) and count (a.no + 100 * b.no); or the brush's colour (a, b, c) and paint (quantity, kPartNone none).
enum class GeoStone : unsigned char { kRequest, kCondition, kTold, kFloor };
inline constexpr int kGeoBits = 15;
inline constexpr int kPartNone = 255;
inline constexpr int kActColour = 150; // (a colour to 255 in a place's slot and hero: no + 150 * hero)
void RunPartsAct(PlayerNo player, const PlayerAct &act, bool &refused);
// The builder whose parts menu holds the town now or is about to (the game's one menu): nothing when none does.
std::optional<PlayerNo> PartsMenuOf();
// In the passing builder's pass: its parts menu is the next the town opens.
void TakePartsMenu();

// Inside a pass of the player's (a step pass, or a view pass: draw): the town as that player's editor has it, for as long as this
// lives: its mode in the loop mode, the edit camera as the place's active one, its camera before, its focused part. After: what the pass left is the player's record, and the town is as it was. Nothing for a walker that
// stays one, for no player, or without OwnEditors.
class BuilderPass {
public:
    explicit BuilderPass(std::optional<PlayerNo> player, bool draw = false);
    ~BuilderPass();
    BuilderPass(const BuilderPass &) = delete;
    BuilderPass &operator=(const BuilderPass &) = delete;

private:
    std::optional<PlayerNo> player_;
    bool                    draw_ = false;
    int                     mode_ = 0; // the town's, put back
    int                     active_ = 0;
    int                     before_ = 0;
    int                     focus_ = -1;
    float                   projection_ = 0.0f;
    int                     part_ = -1; // the part in hand as the pass began, and how many of it the pass may not count
    int                     cut_ = 0;
    int                     stock_ = 0; // ... and how many of it were in stock
    bool                    looks_ = false; // (the looks' in was called)
    std::optional<EditorIn> editor_;
};

// What this copy's screen has one of and the editor of any builder writes in its step (its cursor models, the town's message window): the
// view's, round each step pass of a builder's (ViewStart).
struct BuilderLooks {
    void (*in)(PlayerNo player) = nullptr;
    void (*out)() = nullptr;
};
void SetBuilderLooks(BuilderLooks looks);

// The place's start binds the record and the edit camera (bodies.cpp BindPlaceFields); the record registry's lines (start.cpp).
void BindBuilder();
void ResetBuilder();
void ResetBuilderView(PlayerNo player);
// The leave step's: what the leaver built is told by the game's own end of the mode, if it left with the mode open and nobody else has it open.
void LeaveEditor(PlayerNo player);
// The player is stepped out of the place (bodies.cpp StepOut) in the wait after its build: the lock of its control for that wait is given back now, for
// its end asks only who is in the place (CoopSeamTownEditLock). A part in its hand is free for the others until it is back.
void BuilderGoes(PlayerNo player);
// The part the player has in hand and where its editor's cursor holds it (its PartsInfoID, ePartsCurNowPos), while the game would draw it:
// it builds in this town, its editor open or before its parts menu (the game's IsEditMode in its pass). part -1: none. pulse: how often this
// copy has run the game's draw of it (DrawEditCursorParts' own count, which stands while the game draws no part: a row's proof).
struct Hand {
    int   part = -1;
    int   pulse = 0;
    float at[4]{};
};
Hand HandOf(PlayerNo player);
// Its hands are empty and the game shows it its pointer, the blue cone (DrawEditCursor's own rule): its editor open as for HandOf, no part, brush,
// shovel or hammer in hand and no river being laid.
bool Points(PlayerNo player);

// The player's editor over a state its copy takes (back_to_build.hpp; town-build-meets). KeptEditorOf: as it is now, as the act that opens it again (nothing: it
// does not build). EditorMidWork: its last press is under way still (a river's piece going down): no state goes in before its end. EditorIsOfHere: the act is
// of the town here; EditorMayOpen: the mode may be opened now.
std::optional<PlayerAct> KeptEditorOf(PlayerNo player);
bool                     EditorMidWork(PlayerNo player);
bool                     EditorIsOfHere(const PlayerAct &act);
bool                     EditorMayOpen();
// The act in the player's pass: the town's next turn into the mode (view CoopSeamTownEditSwitch) is the player's, by the game's own lines, as if it had pressed
// (EditorAsked), and after it its editor is as it was kept (EditorTurned, in that turn's BuilderPass).
void AskEditorBack(PlayerNo player, const PlayerAct &act);
bool EditorAsked(PlayerNo player);
void EditorTurned(PlayerNo player);

// The town's map as the Georama has it; nullptr: the scene's is none.
CEditMap *EditMapOf(CScene *scene);
// A house's window (town_box.ipp) keeps the town as a build does (CoopSeamTownEditKeep), and its end has told what changed: another still open starts
// from here. HouseWindowCut: it ends before its end, so the game's own lines of a build's end tell it, as LeaveEditor.
void HouseWindowTold(PlayerNo player);
void HouseWindowCut(PlayerNo player);

// In a draw's BuilderPass of the player's: the projection its editor set in its last step (the pass puts the world's back).
void DrawBuilderProjection(PlayerNo player);

} // namespace coop
