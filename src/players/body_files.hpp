// players/body_files.hpp: the model files about to be asked for, read ahead on a thread and kept. Jep, 2026-12-16; the menu's, 12-19.
// A joiner's body loads on one frame, the same on every copy (bodies.cpp LoadJoinersBody). Most of that load is the port reading
// its glTF documents (about 45 of 70 ms on the dev PC, 33 of them the hero's own), which the port then keeps for the process
// (model_assets.cpp documents). So a place reads them as it begins, for each person no player plays, and the frame finds them.
// A menu's models are entered in one frame too, and the port parses each one's gameplay file twice there, at every open: 16 to 18 ms
// of a frame of 52 to 84. So a menu that asks for a model has it read here (CoopSeamModelAsked), and it stays.
// An event's script asks for its models some ticks before it enters them all in one (retail read them in the background meanwhile; the
// port only notes the names): they are read here from the asking on (CoopSeamEventFileAsked; DC1's DCO-718).
// A weapon switched on a floor (the quick loadout) has the whole character entered again in that frame, on every copy: so a floor's
// first step reads the played heroes' models and the weapons in their bags too, counts their memory and reads their sound banks
// (s12-weapon-switch-hitch; DC1's DCO-246, asked at the floor's start and not as the panel opens: the panel is its player's copy's
// alone). What is read stays for the process, as the port's own documents do. What is not here yet the frame reads, once.
// A model's pictures are files of their own: read and decoded here too, into the port's own cache of decoded pictures (its bound, 512 MB;
// s9-equip-stand: a weapon equipped in the menu read them in that frame, seconds on a PC with a busy disk). And the hero's body
// is another file for each class of melee weapon: the body of each weapon in the bag is read with it.
// The menus' own pictures (men0.pac's frametex.json: MenuMainImageDataEnter and GetMenuMainIMGPtr, the same in every menu) are read here from
// the first step of the first place on, once a process: its sizes, then the pictures (s9-menu-pictures-ahead). A keeper's page's own three
// documents from a town's first step on, and what a page makes of the icon sheets, too (s9-shop-page-ahead).
// Only time hangs on it: what the thread has not read the frame reads, as before.
#pragma once

#include <string>
#include <vector>

#include "coop/core/may_play.hpp" // WornItems
#include "coop/core/player_types.hpp"

class CScene;

namespace coop {

// The place just began (its first member is in): reads the documents of every person nobody plays. town: its town model.
void ReadBodyFilesAhead(bool town);

// Each step of the world, the place's by number from 1. A floor's played heroes: their models and the weapons in their bags at the start
// and again on the step after a bag or a hero changes (a switch is asked some steps before it is entered); their sound banks at the start and after each load of one (a bank
// read ahead is entered once). A town's played heroes: their town models and what they wear, for a trade enters both in one frame (swap-freeze).
void ReadPlayedFilesAhead(unsigned long step);

// Each step of the world: the menus' main pictures asked for, the first time their pack is there, and a keeper's page's in a town; and the
// menus' recoloured icon sheets, as long as one is missing (icon_sheets.ipp).
void ReadMenuPicturesAhead();

// A model file asked for by its path, read with its gameplay file and its pictures and kept; whether that is done (view's, the status board's textures).
void ReadModelAhead(const std::string &path);
bool ModelReadAhead(const std::string &path);

// bank_files.cpp: whether the heroes' sound banks are to be read (again) now: the place starts, or a bank was entered since; and their reading.
bool HeroBanksWanted(bool starts);
void ReadHeroBanksAhead(std::vector<std::string> bundles);
// An event begins (RunEvent): the banks are to be read again, the event's own with them (HeroBundles), at the next step that may.
void EventBankWanted();
// A load's models by path, asked for as it starts (the fishing's); whose names them in the log.
void ReadModelsAhead(const std::vector<std::string> &models, const char *whose);
// The model files the game's SetupMainUnit reads that body from, as the game's record has the person equipped and the form's monster now.
std::vector<std::string> ModelsOfBody(HeroId hero, bool town);
// What a hero has on now, by its record (core may_play.hpp GamesWorn).
WornItems HeroItemsNow(Character character);
// Whether the reader is done with each of them (one never asked for: it is).
bool ModelsRead(const std::vector<std::string> &models);
// ... and a load's banks read ahead (the fishing's, a Spheda shot's; whose names them in the log): what the last such read left goes.
void ReadBanksAhead(std::vector<std::string> bundles, const char *whose);
// A player's talk begins in a town: on its own copy, where its page would open, the sounds and the music of a keeper's page, should it be one (they
// stay for the next talk).
void ReadKeeperBanksAhead(PlayerNo player, CScene &scene);

} // namespace coop
