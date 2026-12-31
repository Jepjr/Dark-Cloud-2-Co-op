// player_table.hpp: the player table, co-op's own (plan.md 8.1: no game global grows), one row per player 1 to kMaxPlayers
// (design-principles A1: player 1 is row 1 of the same table). Jep, 2026-12-08.
// A player's row is split by mark and lifetime (B1: one struct per lifetime, set to {} at its start), each its own array:
//   PlayerSessionRow  SHARED, session  where a player is (PlayerAway), user data (who is in and each hero: the Roster, roster.hpp)
//   PlayerFloorRow    SHARED, floor    the body's slot in the place's scene
//   PlayerTickRow     SHARED, tick     the pad the step reads this tick
//   PlayerOwnRow      LOCAL, session   seat (the pad here the player plays from; which copy plays a player is the link's word), HUD, menu
//   PlayerOwnFloorRow LOCAL, floor     camera
// B2: a player's camera, HUD and menus are this copy's own (LOCAL): the step never reads them. What each field is for and which
// stage 6 task fills it: README.md here. The placeholders are named types with no fields yet; the task that fills one adds its
// fields there and nowhere else.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "coop/core/max_players.hpp"
#include "coop/core/player_types.hpp"
#include "coop/core/stood_at.hpp"
#include "coop/players/scene_fails.hpp"

namespace coop {

// A slot of the place's character table (CScene::chara, ChronicleTwo port\include\scenesnd.hpp:359; CScene::GetCharacter(slot)):
// where a player's body is. The hero's own body is slot 0 today (MainChara__2, census 1); stage 6 tasks 3-4 give each player's.
class BodySlot {
public:
    static constexpr int kSlots = 128; // CScene::chara's size (players\hero_game.cpp checks it against the game's header)
    static constexpr std::optional<BodySlot> FromSlot(int slot) {
        if (slot < 0 || slot >= kSlots) {
            return std::nullopt;
        }
        return BodySlot(slot);
    }
    constexpr int slot() const {
        return slot_;
    }
    friend constexpr bool operator==(BodySlot, BodySlot) = default;

private:
    constexpr explicit BodySlot(int slot) : slot_(slot) {}
    int slot_;
};

// The player's own record of the user data (design-principles B, plan.md stage 6 task 9, K7: the bag, items and gilda, per
// profile, saved with the host's save; weapons and hero stats stay the one world image). The bag: the game's item board
// (CUserDataManager::used_data: items, spare weapons, key items, materials, one board) as the game lays its places, and the
// gilda (money). It is the swap set's copy of those two fields for the player (bags.hpp): the game's own routines read and
// write it while the player's values are in the game's record. A record is found by its profile (an id, not the player's
// row: a bag saved under a profile goes to whoever plays it). Values only: nothing in a place is an address.
struct PlayerUserData {
    static constexpr int kPlaces = 150;      // the board's places (bags.cpp checks both against the game's header)
    static constexpr int kPlaceBytes = 0x6C; // a place: one CGameDataUsed
    static constexpr std::size_t kProfileBytes = 40; // a profile's name: the lobby's (session kLobbyNameBytes; link checks both)
    bool          has = false;  // the record holds a bag (the player joined; else nothing here is read)
    std::array<char, kProfileBytes> profile{}; // the profile the bag is saved under, by its name (NUL-padded; bags.hpp NameProfiles)
    std::int32_t  gilda = 0;
    std::array<unsigned char, kPlaces * kPlaceBytes> board{};
    // The item the player's own menu holds in its hand (the game's MenuCommonInfo->have_item on the copy that draws the menu),
    // as every copy's step has it: one CGameDataUsed, zeros for none (the game's Init). Its menu's acts move items in and out of
    // it (acts.cpp, DCO2-NEW-coop-s7-own-menu-acts); summed (the player's part "hand") and carried in the anchor.
    std::array<unsigned char, kPlaceBytes> hand{};
    std::uint32_t acts_run = 0; // its own menu's acts every copy's step has run (summed and carried with the hand)
    // The items its own menu has on their way between two places (the game's CMenuMoveItem::info on the copy that draws the
    // menu: the item page's Equip, Set Active Item, Unequip and Remove commands lift an item and land it frames later), as
    // every copy's step has them: whether one is on its way, how it lands (MenuMoveItemMode), the place it lands in (an
    // ActPlace's kind, slot and hero) and the item. Summed (the part "hand") and carried in the anchor with the hand.
    struct Flight {
        std::uint8_t                           active = 0;
        std::uint8_t                           mode = 0;
        std::uint8_t                           dest_kind = 0;
        std::uint8_t                           dest_no = 0;
        std::uint8_t                           dest_hero = 0;
        std::array<unsigned char, kPlaceBytes> item{};
    };
    static constexpr int kFlights = 2; // CMenuMoveItem::info
    std::array<Flight, kFlights> flights{};
    // The item its own menu's Spectrumise set aside (the game's SpectolTransBefore on the copy that draws the menu: the item
    // and count taken from its place at the break, made a spectrum in a place frames later), as every copy's step has it.
    // Summed (the part "hand") and carried in the anchor with the hand (DCO2-NEW-coop-s7-own-menu-rest).
    std::array<unsigned char, kPlaceBytes> aside{};
    // What a badge's class change of its own menu owes the player still (DCO2-NEW-coop-s10-class-reward-kept): the class is raised at one act, and its reward,
    // then the last class's item, come at a press each, so a menu that ended between them left them unpaid. Noted by kClass, settled by the press's act
    // (kClassReward, kClassItem) or, its menu ended, as what it holds goes home (acts.cpp ItemsHome). Summed and carried with the hand.
    struct ClassOwed {
        static constexpr std::uint8_t kNothing = 0, kReward = 1, kItem = 2; // (kReward: the last class's item after it)
        std::uint8_t what = kNothing;
        std::uint8_t class_level = 0; // the class it was raised to
        std::uint8_t entry = 0;       // the page's reward table's entry for the badge
        std::uint8_t item = 0;        // the last class's item's number
    };
    ClassOwed class_owed;
    // The profile's own aquarium (the game's CFishAquarium, bags.cpp checks its size), kept with its bag: in the game's record while
    // the aquarium is not shared and the player's values are in, as the bag is (the swap set's kept field "aquarium"). Decision 161.
    static constexpr std::size_t kAquariumBytes = 0x530;
    std::array<unsigned char, kAquariumBytes> aquarium{};
};
// What the step reads of the player's pad this tick (stage 6 task 5), the same on every copy: the pad's buttons and sticks as
// the game's CGamePad::UpDate left them for the player's seat (PAD_STATUS's fields, repeat and stick-as-pad applied), the same
// of the read before (the game finds presses as now and not before), and the angle of the camera the left stick is relative
// to. The keyboard and mouse reach it as the PC's first pad (the port binds them there): through the pad's buttons and sticks, and
// as the eye view's own reads of the PC (PlayerEyeView). Menu-pointer events are
// kept out of the step: the field runs with the menu pointer off (CGamePad::MenuModeOff), and a field prompt's pointer is
// the menus' (task 8). Rumble the step asks for is an output, not part of it.
struct PlayerStick {
    int lx = 0x80, ly = 0x80, rx = 0x80, ry = 0x80; // 0 to 255, 0x80 at rest (PAD_ANALOG_CENTER)
    friend constexpr bool operator==(const PlayerStick &, const PlayerStick &) = default;
};
// The camera the player's copy shows the place by, at the read: where its eye is and the point it looks at (the game's
// mgCCamera pos and ref): the place's active camera, the player's own image of it when the active camera is the control
// camera it has an image of (view\camera.cpp), else the object as the copy steps it (an event's camera). The scripts' camera
// reads answer it in the step (pads.cpp CoopSeamScriptCameraRead), as the stick is turned by yaw: the world's step never
// reads a copy's own camera (design-principles B2; s7-event-12294: the random circle's coin stopped facing each copy's own).
struct PlayerEye {
    float pos[3] = {};
    float ref[3] = {};
    friend constexpr bool operator==(const PlayerEye &, const PlayerEye &) = default;
};
// The port's first-person view reads the PC itself besides the pad (first_person_walk.cpp, cameracontrol.cpp, editctrl.cpp):
// keyboard movement (InputGetKeyboardMovement: the eye view's walk), the mouse's look (InputGetMouseLook's yaw and pitch: its
// turn, summed over the tick's reads) and the look stick (InputGetLookPad: the pad's left stick without the keyboard's
// movement, which the eye view's stick reads). Each is the player's seat's as the read takes it; keyboard and mouse are the
// PC's first port's, so a seat on another port has them at rest. In the step they answer those reads (players\eye.cpp).
struct PlayerEyeView {
    float walk_x = 0.0f, walk_y = 0.0f;       // -1 to 1
    float look_yaw = 0.0f, look_pitch = 0.0f; // radians since the tick before
    int   look_lx = 0x80, look_ly = 0x80;     // 0 to 255, 0x80 at rest
    friend constexpr bool operator==(const PlayerEyeView &, const PlayerEyeView &) = default;
};
struct PlayerInput {
    bool        read = false;  // a pad was read for the player this tick
    int         buttons = 0;   // PadButton bits held now
    int         previous = 0;  // ... on the read before
    PlayerStick stick;         // now
    PlayerStick stick_before;  // on the read before
    float       yaw = 0.0f;    // the follow camera's angle the left stick is turned by (HumanMoveIF, CharaControl); a builder's: its edit camera's
    signed char eye_reverse = 0; // the player's own option the eye view reads the stick by (the game's config eye_reverse)
    PlayerEye   eye;           // the camera its copy shows the place by (above)
    PlayerEyeView eye_view;      // its eye view's own reads of its PC
    int         pose = -1;     // the villager in the middle of its camera item's view (its scene slot; -1: none), who poses for it
};
// The player's own options where they are not this copy's (design-principles B2): nothing, the save's, which this copy's one
// options menu edits. A seat's own options menu (split screen, stage 12) sets them; until then a row does. An option the step
// reads of a player reaches it only through the player's PlayerInput (eye_reverse), as its camera does through yaw.
struct PlayerOptions {
    std::optional<signed char> eye_reverse;
};
// The hero trade's part of a player's input (trade.hpp; mockup 3): what the player said this tick about a trade, made on the
// copy that plays it and read by the step as its pad is (over a link it travels with the pad). kAsk names the game's
// character it wants (the Character page's pick; a floor's or a town's quick-change key is in the pad itself and the game's own
// request block answers it in the step).
enum class TradeSay : unsigned char { kNone, kAsk, kYes, kNo, kCancel };
struct PlayerTradeInput {
    TradeSay what = TradeSay::kNone;
    int      chr_no = -1; // kAsk: the game's character asked for
    friend constexpr bool operator==(const PlayerTradeInput &, const PlayerTradeInput &) = default;
};
// PlayerHeld: what holds the player at a tick: its own menu or its own pause open on the copy that plays it (PlayerMenu, that
// copy's own), or a question of its own up there, asked or asking (PlayerOwnRow.asked; DC1 coop_pause.cpp PauseZoneHeld), carried with its input (over a link, the frame's; unlinked, the read's), so every copy's step reads the same
// and decides the world's hold at the same frame (players.hpp WorldHeld; plan.md K6: the world holds only while every member
// of the place is held).
struct PlayerHeld {
    bool menu = false;
    bool pause = false;
    bool asked = false;
    bool away = false; // at rest as the others play on (session kHeldAway): it holds nothing, and its hero is safe (downs.cpp HeroSafe)
    bool any() const {
        return menu || pause || asked;
    }
    friend constexpr bool operator==(const PlayerHeld &, const PlayerHeld &) = default;
};
// BoxOnScreen: a box of ours is on its player's screen. It comes up by the one answer to "is this player free" alone (view boxes.cpp BoxComesUp;
// players free.hpp), so a box that brings a list of its own of what makes a player busy does not compile.
enum class Question : unsigned char;
class BoxOnScreen {
public:
    constexpr operator bool() const { return up_; }
    void Down() { up_ = false; }

private:
    friend bool BoxComesUp(PlayerNo player, Question asks, BoxOnScreen &box, bool wanted);
    bool up_ = false;
};
// PlayerTradeBox: the player's trade boxes on this copy (view\trade.cpp). said: what its box's keys said since the last pad
// read (the read moves it into the tick's row); question: the asked's Yes/No is up for the player here, so its seat's read
// is the question's and the step is handed a pad at rest, as for its menu (and for an asker while its ask stands: pads.cpp).
// waits: its own ask's box is up, "Waiting for ...", whose Circle takes the ask back.
// over: its question's word is said, by its keys or by its copy for it (trade.cpp EndByWord): nothing holds it until its next box comes up.
// presses: the seat's buttons pressed since its box's frame last took them (a frame may read the pads twice: pads.cpp).
struct PlayerTradeBox {
    PlayerTradeInput said;
    bool             over = false;
    BoxOnScreen            question;
    BoxOnScreen            waits;
    int              presses = 0;
};
// PlayerReadyBox: the ready question of a story scene on this copy (view\ready_box.cpp; the question itself is sync-story's, on every
// copy). said, number: what its keys said and of which question, until its next input takes it; up: the player's box or question is on
// its screen, so its seat's read is the box's and the step is handed a pad at rest (pads.cpp); over, presses: as the trade box's.
enum class ReadySaid : unsigned char { kNone, kYes, kNo, kStartNow, kCancel, kSwap }; // (kSwap: a floor's call, seal.hpp)
struct PlayerReadyBox {
    ReadySaid     said = ReadySaid::kNone;
    std::uint32_t number = 0;
    BoxOnScreen         up;
    bool          over = false;
    int           presses = 0;
};
// PlayerAlongBox: "Come along?" on this copy (view\along_box.cpp; mockup 4, frames 01, 03, 04). up: its question is on the player's
// screen, so its seat's read is the question's and the step is handed a pad at rest (pads.cpp); over, presses: as the trade box's.
// Its answer goes as the player's own act (a YES: the way the one who left took), so nothing of it is said otherwise.
struct PlayerAlongBox {
    BoxOnScreen up;
    bool over = false;
    int  presses = 0;
};
// PlayerDownBox: a fallen player's own box on this copy (view\down_box.cpp; mockup downs, frames 01, 01b), and a standing one's question
// beside it, "Use a Resurrection Powder?" (frame 02). up, over, presses: as the come-along question's; its answers are the player's acts.
struct PlayerDownBox {
    BoxOnScreen up;
    bool over = false;
    int  presses = 0;
};
// A shot of the camera item (design-principles C4: a photo is its taker's event), the taker's input as its pad is: what only
// a copy that draws the taker can know (the picture's pixels, and the picture record as the game's own blocks filled it from
// the drawn frame: the map, the idea, the townsperson or monster shown). The copy the taker is seated on makes it in its draw
// (photo.cpp) and hands it to the step with the taker's next pad read; the taker's pass stores it on every copy on that
// tick. made: a shot arrives this tick; picture: it holds a picture (else the shutter closed on nothing: no free place in
// the album, or the taker's seat is on a copy that does not draw it). Values only: the record's pixel address is left out.
struct PlayerShotWord { // the shot without its pixels: what the shutter's end needs
    static constexpr int kRecordBytes = 0x20; // the game's USER_PICTURE_INFO on this port (photo.cpp checks both against its header)
    bool made = false;
    bool picture = false;
    std::array<unsigned char, kRecordBytes> record{};
};
struct PlayerShot : PlayerShotWord {
    static constexpr int kPixelBytes = 0x2000; // 64 x 64 pixels of 16 bits
    std::array<unsigned char, kPixelBytes> pixels{};
};
// A player's own changes of the album, in the order made (s9-photos-together; DC1: a local input that changes the world is a command every
// copy applies on one frame): its camera's shot for it, and what its own menu did: a picture brought in from its copy's album file, one
// taken out (thrown away, or moved to that file), a sort. Made on the copy that plays the player (its draw: photo.cpp; its menu: view
// own_part.cpp), handed to the step as its input: unlinked at its seat's read, over a link in its own input (link_words.ipp
// OwnPicturesAsCommands; a picture as a large thing beside play). Every copy's step runs each in the player's pass on one tick (RunPictures).
enum class PictureAskKind : unsigned char { kIn, kOut, kSort };
struct PictureAsk {
    PictureAskKind kind = PictureAskKind::kIn;
    bool           act = false; // its own menu's: counted as its acts are (PlayerUserData::acts_run), so its menu's view holds till it has run
    int            no = 0;      // out: the album place it was in (-1: none); a sort: by what (the game's INVENT_PHOTO_SORT)
    std::uint64_t  whole = 0;   // out: what the picture is (PictureWhole), wherever it lies by then
};
struct PlayerPictures {
    struct One {
        PictureAsk              ask;
        std::vector<PlayerShot> picture; // in: the one brought in
    };
    PlayerShotWord   shot; // over a link: the shot for its store, not told yet
    std::vector<One> asks; // not handed on yet
};
// The port's quick loadout's part of a player's input (plan.md a11: the panel is its player's own, its equip a command): the
// slot its seat's panel asked and that slot's entry as the seat's copy holds it (the player's own slots: an item's number and
// name, the port's bytes), made on the copy that plays the player and read by the step as its pad is. slot -1: nothing.
struct PlayerLoadout {
    static constexpr int kEntryBytes = 0x24; // the port's slot entry (view\menu.cpp checks it against the port's own size)
    int                                   slot = -1;
    std::array<unsigned char, kEntryBytes> entry{};
};
// A player's own menu's act on its items (plan.md a11; DCO2-NEW-coop-s7-own-menu-acts): what the game's menu did on the copy that
// draws it, as places every copy names alike, so every copy's step runs the game's own routine for it in the player's pass at
// one tick (players acts.cpp; its menu's view of them, view acts_view.cpp): a swap is the menu's MenuDataSwap(a, b, quantity)
// (a pick-up, a drop on the board), an exchange the game's GameDataSwap(a, b, mode) (an Equip command; quantity is its mode,
// 0 or 1), a use its CMenuItemUse::UseItem(a, target b). A place is the game's menu's own (its MENU_SWAPITEM_INFO: board, equipment, active item,
// Ridepod part, the rod's bait) or the menu's hand; a use's target is a hero, a place, the Ridepod or the badge.
// The item page's moves (CommonSetMoveItemClass, CMenuMoveItem) are told line by line: a copy is the game's copy of one place
// into another (the lift's copy of each item, the Set Active Item's set-aside), an init and a delete its CGameDataUsed::Init
// and DeleteNum(quantity) on a place, a take its CMenuMoveItem::SetMoveItemInfo (a lifted item, a: the flight, b: the lift's
// copy, c: where it lands, quantity its mode), a land the landing block of CMenuMoveItem::CheckMove (a: the flight), a trim
// the game's CheckEnableHaveItemNum (the bag's keep-one trim, after a landing or a repair). A copy's quantity 1: the game's
// CGameDataUsed::CopyGameData (the Ridepod's pack sets its energy too), the item page's put-back (IsCancelNoneLoadItem); 0: the
// byte copy the lift and the set-aside make.
// kAside: Spectrumise's set-aside (TransSpectolDataSave); kSpectrum: the set-aside made a spectrum in a place (ToSpectolTrans);
// kBuildUp: a weapon built up into the n-th of its build-ups (BuildUpWeaponTrans; DCO2-NEW-coop-s7-own-menu-rest).
// kForm: the Monster Transform page's form picked (a: the badge, kMonster with its place in the box; quantity: the form's place
// in the badge's list): the transform's own lines, the badge's form and the player's, then the player's pick of the monster
// form by the trade (DCO2-NEW-coop-s7-own-transform).
// The same page's class change (DCO2-NEW-coop-s7-own-badge-class), its three writes as the page makes them (recipe 1390):
// Each names the badge (a: kMonster with its place in the box) and its class as the page saw it (b: kNone, its no).
// kClass: the badge's class raised into the n-th form of the page's list of what it may grow into (quantity: the form's place
// in that list, and c what the change owes the player from then on: ClassOwes); kClassReward: the reward made from the badge in the
// bag's first free place (quantity: the page's reward table's entry for it, a function static the step cannot reach; c: kNone, 1 where
// its page found no free place and said so); kClassItem: the last class's item got (quantity: the item's number; c: kNone, its count).
// kLeave: the menu closed on a way out of the place (leave.hpp; s9-floors-apart), its result's three numbers: the next loop
// (quantity), the map (a's slot and b's, the least 100 in a) and the floor plus one (c's slot); b's slot has ten times its price too
// (way_price.hpp WayPrice; view own_writes.cpp puts it in as it is asked), and c's hero is 1 where the menu only begins to fade (way_ahead.hpp).
// kDownLeave: a fallen player's own box took its way out to the dungeon's town (quantity: what it pays, downs.hpp DownPay);
// kRevive: a standing player's YES to "Use a Resurrection Powder?" beside a fallen one (quantity: the fallen player's number);
// kHelp: a fallen player's call for help (its box's Triangle). Both downs.hpp.
enum class ActKind : unsigned char {
    kSwap = 0, kUse, kExchange, kCopy, kInit, kDelete, kTake, kLand, kTrim, kAside, kSpectrum, kBuildUp, kForm, kClass, kClassReward, kClassItem, kLeave,
    kParts, kPay, kGeoStone, kPartsAnswer, kPartsPaint, // (a builder's parts menu's: georama_own.hpp)
    kSeal, // (the Seal-Breaking Scroll read, a: its place; seal.hpp)
    kRodAway, // (the rod is put away: the place its weapon was kept in is forgotten; the swap before it is told as an exchange)
    kFishPut, kFishTaken, kFishMoved, kFishFed, kFishTrained, kFishHp, kFishDead, kFishBred, kFishNamed, // (the aquarium's: fish_acts.cpp)
    kDownLeave, kRevive, kHelp, // (a fall's: downs.hpp)
    kAbility, // (its support character's ability: quantity the townsperson, a the item repaired, b's slot the command, its note AbilityNote: support.hpp)
    kIdea, kInvent, kMake, // (its inventions page's: ideas registered, an invention created (quantity: its card), items made; invent_acts.cpp)
    kSaved, // (it left its own save screen, which an event opened: every copy closes it now; taker.hpp SaveScreen)
    kItemGive, kItemAsk, kItemAskBack, kItemAnswer, kItemLand, kItemBack, kItemTake, kItemRevive, // (an item between two players: items_between.hpp)
    kRodPoints, // (its fishing rod's points page kept: a the rod's place, its note RodNote: rod.hpp)
    kEventMenu, // (its own event's menu is closed: c.no which, the item picked in a.no + 100 * b.no, one more than its number, 0 none; event_slot.hpp)
    kAgain, // (its place is to be loaded again, its numbers as kLeave's: leave.hpp LoadAgain; asked by the link, link_again.ipp)
    kSort, // (the bag sorted on an item page: quantity the kind of item its order starts from, the game's sort_top_type as its menu had it)
    kFuse, kBoil, kName, // (written into an item in place, its note WriteNote: a spectrum put into a weapon, a fish boiled, a new name; menu_writes.hpp)
    kEventSilent, // (another player's own event waits for that one's answer and its copy is not heard: quantity the player, its note SilentNote; event_slot.hpp)
    kBuy, kSell, // (a shop's page of its own talk: bought, or sold from the place a, its note ShopNote: shop_acts.hpp)
    kRidepodVoice, // (its Ridepod's voice on or off, quantity 1 or 0: own_marks.hpp)
    kPhotosSeen, // (it looked at the album's new photos: at all of them, or, quantity its place and one more, at the one its note's first 8 bytes are: PictureWhole)
    kFloorPick, // (a floor only one hero may enter, picked on its world map: quantity one more than the hero's number, a.no + 100 * b.no the floor's record; quantity 0: taken back; seal.hpp)
    kHouse, // (its house window's answer: somebody leaves the house or moves in, its note HouseNote: house_acts.hpp)
    kGoIn, // (in by the door of the house the player of that quantity's number is in: its town was loaded again around the two; asked by the link, link_again.ipp)
    kEditor, // (its Georama editor opens again as it was before it met its friends, its note EditorNote: back_to_build.hpp; asked by the link, link_state.ipp)
    kQuitHeard, // (its copy was told all that one who quit did: its note's player; items_between.hpp)
    kCount
};
// kTemp: the menu's set-aside (MenuMoveTempGameDataUsed); kLift: the lift's own copy of one of its two items (no 0, 1); kFlight:
// an item on its way (no 0, 1: CMenuMoveItem::info); kAside: Spectrumise's set-aside (the game's SpectolTransBefore); kKept:
// the item page's put-back's own copy of its place's item (no 0) and of the hand's (no 1), its two locals (IsCancelNoneLoadItem).
enum class ActPlaceKind : unsigned char {
    kNone = 0, kHand, kBoard, kEquip, kActiveItem, kRoboPart, kEsa, kHero, kRobo, kMonster, kTemp, kLift, kFlight, kAside, kKept, kCount
};
struct ActPlace {
    ActPlaceKind kind = ActPlaceKind::kNone;
    int          no = 0;   // the slot within its kind (a board place, an equipment slot ...)
    int          hero = 0; // the hero whose place it is (USER_CHARA: 0 Max, 1 Monica), for equipment, active items and a hero; of a board place: kSeenFree or 0
    static constexpr int kSeenFree = 1; // (its menu saw the place empty as it named it: acts.cpp Chosen)
    friend bool operator==(const ActPlace &, const ActPlace &) = delete; // (one place, seen free or not: compare the kind and the number)
};
// What an act on the aquarium's fish carries beside its places (fish_acts.cpp; s9-aquarium-acts): the fish by its id in the aquarium's table,
// and the second parent's, the menu's random state as its routine began (a roll is the menu's, made alike by every copy), a number (the
// food's item, the health's change); or the fish's new name.
struct FishNote {
    std::uint64_t id = 0;
    std::uint64_t second = 0;
    std::uint32_t dice = 0;
    std::int32_t  value = 0;
};
// What an act of the inventions page carries (invent_acts.cpp; s10-inventions). kIdea: ideas by number, 0 none; kInvent: the item's number
// alone; kMake: the item, how many, and all it spends of each material (the page's recipe times the count; an entry of no item: 0, 0).
struct IdeasNote {
    std::array<std::int16_t, 20> idea{};
};
struct MakeNote {
    struct Material {
        std::int16_t item = 0;
        std::int16_t amount = 0;
    };
    std::int16_t            item = 0;
    std::int16_t            count = 0;
    std::array<Material, 4> material{};
};
// What its menu saw as it told an act (view AskAct): whether the act begins a press (the acts of one menu frame: they all run, or none:
// acts.cpp RunActs, asks.cpp KeepAsks), and the item, and how many, in the bag's place the act takes from (ActTakesFrom): 0, 0 none.
// An act with a note is a press of its own, and says none.
struct ActSeen {
    bool first = false;
    int  item = 0;
    int  count = 0; // (0 to 255)
};
struct PlayerAct {
    ActKind  kind = ActKind::kSwap;
    ActPlace a;            // a swap's destination; a use's item; a copy's, an init's, a delete's place; a take's, a land's flight
    ActPlace b;            // a swap's source; a use's target; a copy's source; a take's lift copy
    ActPlace c;            // a take's landing place
    int      quantity = 0; // a swap's quantity, an exchange's mode, a delete's count, a take's mode, a set-aside's count (the game's
                           // arguments), a build-up's place in its weapon's list (CheckBuildUp's), a form's place in its badge's
                           // list, a class change's form's place in its list, a reward's table entry, an item's number, 0 to 255
    static constexpr int kNoteBytes = 40;      // a fish's act's (FishNoteOf; or its id and 32 bytes of name) and a menu's write's (menu_writes.hpp), zero in every other
    std::array<unsigned char, kNoteBytes> note{};
    ActSeen                               seen;
};
// A player's acts in the order its menu made them (at most kMost between two of its inputs: a menu frame makes one or two, a
// lift up to ten: the set-aside's copy and two deletes, two copies, two takes, two inits).
struct PlayerActs {
    static constexpr int kMost = 16;
    static constexpr int kLift = 10; // a lift's
    std::array<PlayerAct, kMost> list{};
    int                          count = 0;
};
// A player's own menu's close's fishing (asks.cpp; DCO2-NEW-coop-s7-own-menu-rest): which of the closes' fishing pieces it
// reached (the dungeon's, recipe 1271; the town's end of a running sub game and its start, recipe 1272), and what its close
// gave them: its end code was the fishing one, its etc flag's hero reload, its result's rod and bait (the game's item numbers).
struct PlayerFishing {
    static constexpr int kDng = 1, kTownExit = 2, kTownStart = 4, kPieces = kDng | kTownExit | kTownStart;
    int  pieces = 0; // 0: none asked
    bool fishing = false;
    bool reload = false;
    int  rod = 0;
    int  bait = 0;
};
// A player's copy's words on the message windows said to the player (text_windows.cpp; DCO2-NEW-coop-s7-pal-lang, DC1's
// DCO-946): each the window's serial (the same on every copy), where the copy's own window stands (1 at a page's end, 2 read to
// its end, 0 revealing again) and its page there, in the order said; handed to a tick with the player's input, so every copy's
// step reads them on one tick.
struct PlayerShown {
    std::uint32_t serial = 0; // 1 to 2^24 - 1
    int           state = 0;
    int           page = 0;
    friend bool operator==(const PlayerShown &, const PlayerShown &) = default;
};
struct PlayerShowns {
    static constexpr int kMost = 4; // at most a tick (a window says one at a page's end and one at its end: the event's and the system's)
    std::array<PlayerShown, kMost> list{};
    int                            count = 0;
};
// A session setting's change (core\session_setting.hpp) the player, the session's leader, made in its own page or menu here
// (session_settings.cpp AskSessionSetting): handed to a tick with its input, and every copy's step puts it in force at that tick
// (the member table takes it from the leader alone). At most kMost a tick; more wait for the next.
struct PlayerSetting {
    int setting = -1; // SessionSetting's number
    int value = 0;
    friend bool operator==(const PlayerSetting &, const PlayerSetting &) = default;
};
struct PlayerSettings {
    static constexpr int kMost = 4;
    std::array<PlayerSetting, kMost> list{};
    int                              count = 0;
};
// The player's camera, HUD and menu state, this copy's own (stage 6 task 8; design-principles B2; mockups 3 and 5 first for HUD and menu).
// PlayerCamera: the player's own image of the place's control camera (the game's CCameraControl object, byte for byte as the
// player's last camera pass and step left it; view\camera.cpp checks kImageBytes against the game's header), the object it
// is an image of (this process's address: the record is LOCAL, never carried or summed), and its angle, which the player's
// left stick is turned by (it reaches the step only through the player's PlayerInput.yaw), and its eye and look-at point
// (only through the player's PlayerInput.eye).
struct PlayerCamera {
    static constexpr int kImageBytes = 0x1F0;
    const void   *of = nullptr; // the camera object the image is of; nullptr: no image yet (it starts as the place's camera)
    unsigned char image[kImageBytes]{};
    float         yaw = 0.0f;
    PlayerEye     eye;
};
// PlayerViewStatics: the player's own values of the game's view statics (CoopSeamViewStatic; view\camera.cpp keeps the list
// and exchanges them with the globals around each step and camera pass of the player's), in the list's order; held: the bytes are the player's
// (a place's first pass takes the globals as they are); in: the globals hold the player's values now (the view's, put back
// after the passes), so what code outside a pass writes there is the player's, taken before the next pass puts another's.
struct PlayerViewStatics {
    bool                       held = false;
    bool                       in = false;
    std::vector<unsigned char> bytes;
};
// PlayerHud: what this copy's last draw of the player's HUD showed, as the game's globals held it while the game's HUD block
// ran for the player (view\hud.cpp): the rows read it (anything drawn is checked by numbers). The HUD's own state is the
// game's: the player's notices and camera item are in its swap copy, its help window and photo title in its view statics.
struct PlayerHud {
    long draws = 0;      // HUD draws of this copy that showed the player
    int  hero = -1;      // the hero the last one showed (the game's active character)
    int  hp = 0;         // its hit points, now and most
    int  hp_max = 0;
    char notice[128]{};  // the message strip's line it showed (empty: none)
    bool bar = false;    // the floor's status board was up in it
};
// PlayerMenu (stage 6 task 8, the menu part): the player's menu and pause on this copy. open: the game's one menu here is this
// player's (from the frame its pad asked until the game's close block ran); paused: the game's pause here is this player's.
// While either is so the step is handed an idle pad for the player (CoopSeamPadRead: every copy sees it stand) and pad holds
// what its seat really read, for the menu's and the pause's own code (view\menu.cpp).
struct PlayerMenu {
    bool        open = false;
    bool        paused = false;
    PlayerInput pad;
};

// SHARED, lifetime: session. Carried to a joiner and summed. Who is in and which hero each plays is not here: the Roster's
// rows say it (roster.hpp), and nothing else does. rules is {} again when the player leaves; user is its profile's bag and
// stays for the session (records.hpp: a kept line).
// Whether the player went out of its group's place alone, and where its copy said it stands since (its own words, put in on one
// tick by every copy that hears them: sync-world, kWhere). DC1's presence (coop_worlds.cpp SendPresence).
struct PlayerAway {
    bool          away = false;
    std::uint32_t map = 0;    // PlaceWord of its PlayerPlace; 0: not told yet
    std::uint32_t stands = 0; // the exact place, as a state is put in there (state PlaceNow, folded); 0: none, or a load, a menu, a scene
    // ... and of a member that is in as well (s9-meet; session arrivals.hpp): its arrival's number, and the door behind it (0:
    // outdoors; the game keeps no name of a house, and every house of a kind is the same map inside).
    std::uint32_t number = 0;
    std::uint32_t door = 0;
    // ... and the dungeon's floor it stands on (its record's place in the save plus one; 0: none, or not told), and the state the world's random
    // stream had as that floor was built: who comes there builds the same one (s9-same-floor; link_floor.ipp).
    std::uint32_t floor = 0;
    std::uint32_t build = 0;
    // ... and, in a town, the house's door it stands behind by its own word (its copy's DoorBehind, kFloorStood's place 0; 0: outdoors, or not
    // told): door above is this copy's own name of an arrival, which a group apart never heard (s9-town-record).
    std::uint32_t house = 0;
    // ... and, in a town, which villagers its group has loaded, the day's or the night's: the main map's, and the house's or each part's (the game's
    // villager_time and sub_villager_time; core town_map.hpp HoursWord): who comes there loads the same ones (s10-time-of-day).
    std::uint32_t villagers = 0;
    // ... and, in Palm Brinks, that player's own part of it (11 to 14; 10: none; 0: elsewhere, or not known), in a house the one its door stands in,
    // and the parts its copy holds, by slot (core town_map.hpp PartsWord): who comes there loads the town with those (s10-part-given, s10-part-each).
    std::uint32_t part = 0;
    // ... and the last of its own parts known (0: none, or it was elsewhere since): kept while its word is not there, from its way out and in each load,
    // till that names another place, it quits, or its copy answers nothing any more (link_tick.ipp TalkOfSilent). s10-part-each.
    std::uint32_t last_part = 0;
    // ... and while it has a town's own talk half done there, by its group's words, a bit for each stream they come in (kHalfOfWorld: core kTalkHalf,
    // kHalfOwn: kOwnTalkHalf): a save here waits (event_slot.hpp TalkHalfDone).
    static constexpr std::uint32_t kHalfOfWorld = 1, kHalfOwn = 2;
    std::uint32_t                  half = 0;
    // ... and whether it lies down with no life there (kLies), whether the defeat of everyone there runs (kDefeat), and above that how often it called for
    // help on that floor (downs.hpp DownWordOf).
    static constexpr std::uint32_t kLies = 1, kDefeat = 2, kCall = 4;
    std::uint32_t                  down = 0;
};
// The part of Palm Brinks that player's copy said last, or it stood in as it went out (0: none known).
inline int PartSaid(const PlayerAway &away) {
    return static_cast<int>(away.last_part);
}
// A player's row as it comes in beside one who is here (`here`: that one's), or in again where its body stands. What its copy said of its own part and
// villagers stays: should its state not go in there it is out again, and its copy, for which nothing changed, says neither a second time. own: the part it
// has in this group now (0: none); where it said another, that one is kept in last_part, till it walks into a part here (coop-palm-back).
inline PlayerAway InBeside(const PlayerAway &said, const PlayerAway &here, int own) {
    PlayerAway row{.map = said.map, .stands = said.stands, .number = said.number, .door = here.door, .floor = here.floor, .build = here.build,
                   .house = here.house, .villagers = said.villagers, .part = said.part};
    row.last_part = own != 0 && PartSaid(said) != own ? said.last_part : 0;
    return row;
}
// ... and the part it is last known in as it goes out of this group: that one, else its own here.
inline std::uint32_t PartAsOut(const PlayerAway &was, int own) {
    return was.last_part != 0 ? was.last_part : static_cast<std::uint32_t>(own);
}
// A place as one key (s9-town-record, design-principles G2): a dungeon's floor (its record's place in the save plus one), else a town's map
// as WhereIs names it (PlaceWord) and the house's door behind it there (0: outdoors). Where a player stands by its own words (KeyOf) and
// where a load that starts now goes (sync PlaceLoading) are each one, so the load finds who stands there (link_floor.ipp StandsAt).
struct PlaceKey {
    std::uint32_t map = 0, door = 0, floor = 0;
    bool          Same(const PlaceKey &key) const {
        return floor != 0 ? key.floor == floor : key.floor == 0 && map != 0 && key.map == map && key.door == door;
    }
};
inline PlaceKey KeyOf(const PlayerAway &away) {
    return PlaceKey{away.map, away.house, away.floor};
}
// Of these players (a set: wire/datagram.hpp) the one whose row stands at a place, who was there first.
template <class Players>
std::optional<PlayerNo> FirstThere(const PlayerAway (&rows)[kMaxPlayers], const Players &who, const PlaceKey &place) {
    std::optional<PlayerNo> first;
    for (PlayerNo player : AllPlayers()) {
        const PlayerAway &row = rows[player.row()];
        if (who.Has(player) && place.Same(KeyOf(row)) && (!first || row.number < rows[first->row()].number)) {
            first = player;
        }
    }
    return first;
}
// ... or, where none of them stands there, who stands in a house of it (house: whether a key is one of that town's houses; players HouseOfTown),
// by the same rule: of several, in one house or in more, who came there first.
template <class Players, class House>
std::optional<PlayerNo> FirstThereOrInside(const PlayerAway (&rows)[kMaxPlayers], const Players &who, const PlaceKey &place, const House &house) {
    if (const std::optional<PlayerNo> there = FirstThere(rows, who, place)) {
        return there;
    }
    PlayerAway inside[kMaxPlayers];
    for (PlayerNo player : AllPlayers()) {
        const PlayerAway &row = rows[player.row()];
        if (house(KeyOf(row), place)) {
            inside[player.row()] = PlayerAway{.map = place.map, .number = row.number};
        }
    }
    return FirstThere(inside, who, place);
}
struct PlayerSessionRow {
    PlayerUserData user;
    PlayerAway     away;
};
// SHARED, lifetime: floor. Set to {} at each place's start (a floor or a town); the body is made in the place.
// The door a player went out of this place by: where it stood, and the house it named.
struct PlayerDoor {
    bool  out = false;
    float at[4] = {};
    float turn[4] = {};
    int   house = -1;
    std::uint32_t inside = 0; // the door it stood behind as it went (PlayerAway::door; 0: it went from outdoors)
};
// Where it stands already as it meets who is here (core stood_at.hpp): set by its In, over as it joins.
struct PlayerStood {
    bool    set = false;
    StoodAt where;
};
struct PlayerFloorRow {
    std::optional<BodySlot> body; // nothing: no body in this place (not joined, or in another place: design-principles G)
    PlayerDoor              door; // ... out by a door alone: its body is kept here for its return (s9-part-house)
    PlayerStood             stood;
    int                     broken = 0; // its Ridepod or monster form stands broken down: its ticks so far, from 1 (downs.cpp HeldBroken); 0 not
    HeroBack                scene_hero; // due: a scene's script loaded a hero into its body: its own comes back as the scene is over (scene_hero.ipp)
};
// SHARED, lifetime: tick. Set to {} at each tick's start, then filled from the commanded pads.
struct PlayerTickRow {
    PlayerInput pad;
    bool        pad_image = false; // the pad's GamePad__2 and PadCtrl image is in the player's swap copy (BuildPadImages, once a read)
    bool        asked_menu = false; // the player's pad asked for a menu this tick: its key pass is left out (the game's rule for the asker)
    std::optional<PlayerNo> revive_asks; // the fallen player its press was taken for this tick (downs.hpp ReviveCheck): its question comes up
    PlayerTradeInput trade;         // what the player said about a hero trade this tick
    // (its own asks of the world are the step's kept asks once handed on: players.hpp KeepAsks)
    PlayerHeld  held;               // its own menu, pause or question, as its tick's input carries it
};
// A player's seat as this copy's last pad read had it, and what held the player here then: what the link sends as its input (seat_read.hpp).
struct PlayerSeatRead {
    PlayerInput pad;
    PlayerHeld  held;
};
// LOCAL, lifetime: session. This copy's own view of the player: never carried, summed or read by the step.
struct PlayerOwnRow {
    std::optional<Seat>   seat; // the pad on this PC the player plays from: set only for a player this copy plays itself
    bool                  replayed = false; // its frame now is the group's log, played before this copy came (back) in: nobody at its seat does it
    PlayerHud             hud;
    PlayerMenu            menu;
    PlayerTradeBox        trade;
    PlayerReadyBox        ready;
    PlayerAlongBox        along;
    PlayerAlongBox        give; // an item asked of the player ("Do you wish to give ...?": view\items_page.cpp), its keys as the along box's
    PlayerDownBox         down;   // (its own box while it lies down)
    PlayerDownBox         revive; // (its question beside a fallen player)
    int                   box_keys = 0; // the buttons down as a window of ours was last up, each until it is let go: the window's, never the step's (pads.cpp)
    bool                  under_lobby = false; // the lobby of its split window is across, another pane's: its pad is that lobby's (pads.cpp PadsAreAway)
    bool                  asked = false; // a question of its own is up here, asked or asking, its answer not given yet: every window that asks
                                         // is in this one value (view\trade.cpp QuestionsFrame), handed on with its pad as its menu's is
    PlayerShot            shot; // the shot this copy's draw made for the player, until its next pad read hands it to the step
    bool                  shot_sent = false; // ... handed on over a link: no other until the player's camera leaves the store
    PlayerPictures        pictures; // its own changes of the album made here, not handed on yet
    int                   pose = -1; // the villager this copy's draw of the player's camera item found (PlayerInput.pose), until then
    PlayerLoadout         loadout; // the slot its quick-loadout panel here asked, until its next pad read hands it to the step
    int                   refresh = 0; // the world's refreshes its own menu here asked, handed to the step as its loadout is
    int                   active = -1; // the hero its own menu's close here set active again (-1 none), handed on as its refresh
    bool                  skip = false; // its own pause here picked the event's skip, handed on as its refresh
    bool                  eye_end = false; // its own menu's close here ended its eye view (CoopSeamMenuEyeView), handed on as its refresh
    PlayerActs            acts; // its own menu's acts here not yet handed to a tick (acts.cpp), handed on as its refresh
    PlayerFishing         fishing; // its own menu's close's fishing here, handed on as its refresh
    PlayerShowns          shown; // this copy's words on the windows said to it (text_windows.cpp), handed on as its refresh
    PlayerSettings        settings; // the session settings its own page or menu here changed (it leads), handed on as its refresh
    std::uint32_t         acts_until = 0; // its acts run (PlayerUserData::acts_run) once every act its menu here made has run: until
                                          // then the menu here sees its acts over the world (view\acts_view.cpp)
    std::vector<std::vector<unsigned char>> own_statics; // the game's statics its own parts keep for it, as they left them (asks.cpp)
    PlayerOptions         options;
    std::uint64_t         mouse_read = 0; // its seat on the PC's first port: the mouse's latch its read took last (pads.cpp EyeViewOf)
    PlayerSeatRead        read; // its seat's read, whatever the step has: over a link its input, sent with the next frame
    PlayerInput           camera_pad; // its seat's read for the tick as this copy read it, at rest in its own menu: its own camera's pad
                                      // over a link (view\camera.cpp OwnCamera), where the step has the lockstep's, read delay frames before
    bool                  camera_pad_taken = false; // a camera block took camera_pad since the read: another in that read (a replay) gets it at rest

    // Whether the player plays the step's frame itself, from its seat here. False for a player another copy plays, and for this copy's
    // own in the frames it replays (FrameInputs.replayed): there it is a player of the group's like any other, so what it once did
    // opens nothing, answers nothing and is said by nobody here.
    bool PlaysNow() const { return seat.has_value() && !replayed; }
};
// LOCAL, lifetime: floor. The player's camera in the place (this copy draws only its own players' views).
struct PlayerOwnFloorRow {
    PlayerCamera      camera;
    PlayerViewStatics view_statics;
};

PlayerSessionRow  &SessionRow(PlayerNo player);
PlayerFloorRow    &FloorRow(PlayerNo player);
PlayerTickRow     &TickRow(PlayerNo player);
PlayerOwnRow      &OwnRow(PlayerNo player);
PlayerOwnFloorRow &OwnFloorRow(PlayerNo player);

// The player as one this copy plays itself: nothing unless the player has a seat on this PC.
std::optional<LocalPlayer> LocalPlayerOf(PlayerNo player);

// Each row's line of the record registry (records.hpp; players\start.cpp lists them): the player's row to {}. Nothing else
// resets a row: a lifetime's start and the leave both run the registry.
void ResetSessionAway(PlayerNo player);
void ResetUserData(PlayerNo player);
void ResetFloorRow(PlayerNo player);
void ResetTickRow(PlayerNo player);
void ResetOwnRow(PlayerNo player);
void ResetOwnFloorRow(PlayerNo player);

} // namespace coop
