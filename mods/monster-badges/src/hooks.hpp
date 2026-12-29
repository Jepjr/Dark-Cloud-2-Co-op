// hooks.hpp: the mod's hooks, called from the game's files by its recipes; the one header a recipe of the mod's includes. Jep, 2026-12-26.
// A hook goes in beside the game's line and changes no line: one that must read something else than the game does hands the line after it another
// pointer or number.
#pragma once

class CActionChara;
class CEffectScriptMan;
class CUserDataManager;
class CMonsterBox;
class CGameDataUsed;
class MOS_CHANGE_PARAM;
class COMMON_GAGE;
class ClsMes;
struct CHARA_DATA;
class CScene;
class mgCMemory;

// Run (main.cpp), once the log's file is open.
void HookBadgesStart();

// badges.cpp. RunScript (actionchara.cpp), before (1) and after (0) it runs the body's script; a floor's effects just loaded (dng_main.cpp).
void HookBadgesFormScript(CActionChara *body, int before);
void HookBadgesFloorEffects(CEffectScriptMan *effects);

// character.cpp. The badges a game has: a new game's or a loaded one's (Owned: two to begin with), after more health was eaten (Grow), one held
// already is not made anew (Held), nor the box with any in it (KeepBox).
void HookBadgesOwned(CUserDataManager *user);
void HookBadgesGrow(CUserDataManager *user);
bool HookBadgesHeld(const MOS_CHANGE_PARAM *badge);
void HookBadgesKeepBox(CUserDataManager *user, CMonsterBox **box);
// A badge's own life where the game reads Monica's: asked (OwnLife, Health), of a fighter, of the item page and the hints (LifeAs, and LifeBack
// once the game's line has healed it), of the badge a page shows (ShownAs), of the character page's pick (PageLife).
bool         HookBadgesOwnLife(int chara_no);
COMMON_GAGE *HookBadgesHealth(CUserDataManager *user);
void         HookBadgesFighterLife(CUserDataManager *user, COMMON_GAGE **life);
void         HookBadgesLifeAs(CUserDataManager *user, CHARA_DATA **hero);
void         HookBadgesLifeBack(CUserDataManager *user, const CHARA_DATA *hero);
void         HookBadgesShownAs(const MOS_CHANGE_PARAM *badge, CHARA_DATA **hero);
void         HookBadgesPageLife(CUserDataManager *user, int select, COMMON_GAGE **life);
// No time limit: the gauge the game runs down is always full, and nothing runs it down.
void HookBadgesNoTimeLimit(COMMON_GAGE **gauge);
void HookBadgesRefresh(CUserDataManager *user, float *drain);
// Who may change to a badge: whoever has one, with Monica there or not, with the box or not.
void HookBadgesParty(CUserDataManager *user, int *party);
void HookBadgesAlive(CUserDataManager *user, int chara_no, int *alive);
void HookBadgesNoBoxNeeded(CUserDataManager *user, CGameDataUsed **box_item);
void HookBadgesMayChange(int party, int allowed, int *mask);
bool HookBadgesTakesPlace(int change);
int  HookBadgesQuickChange(int change);
bool HookBadgesFell(ClsMes *mes, int message);

// town.cpp. As a place begins, once the game has said who may be changed to there; round the game's change of a badge into Monica at a dungeon's end; a town's load of the body that walks it; who a town's script is told
// is played; a script about to load motions into a character; a town's control of who plays, which runs while the town is theirs; a town's end.
void HookBadgesTownAllows(CUserDataManager *user);
void HookBadgesLeaveDungeon(CUserDataManager *user, int before);
void HookBadgesTownBegins(mgCMemory *memory, mgCMemory *stacks, int textures);
void HookBadgesTownHero(CUserDataManager **user);
void HookBadgesSceneHero(CScene *scene, int chara_no);
void HookBadgesTownPlays(CScene *scene, CUserDataManager *user);
void HookBadgesTownEnds(CScene *scene, CUserDataManager *user);
