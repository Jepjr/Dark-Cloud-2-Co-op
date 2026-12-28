// view/picture_files.hpp: the files the party's pictures and letters are made from, read ahead on a thread (s9-pictures-ahead; DC1's DCO-246
// and DCO-718: files read and pictures decoded on a thread ahead, the frame that needs them enters them). Jep, 2026-12-27.
// The parts, said once: the Character page's layout (where each face is) and its sheet's document, the sheet's pictures, the message font's
// file; the status board's bundle (the life row, the ring, the ailment icons) is a model file and is read by players\body_files.hpp's reader.
// Read from the program's first frames on, before any place. The frame never waits for them: ui_native.cpp enters what is there.
// Only bytes and decoded pictures are made on the thread. The port's table of texture documents has no lock, so the look-up in it is the
// game thread's, between the thread's two parts.
#pragma once

#include <string>

#include "coop/players/players.hpp"

namespace texture_catalog {
struct Source;
}

namespace coop::ui {

// The Character page's faces: the sheet's document, and for each hero the texture it is on and its rectangle there (w 0: none).
struct FacesRead {
    std::string document;
    struct Face {
        std::string texture;
        int         u = 0, v = 0, w = 0, h = 0;
    };
    Face face[HeroId::kCount];
};

enum class PictureFiles {
    Reading, // the thread is at work: ask again at a later frame
    Read,    // FacesAhead is there: its sheet's pictures are to be asked for (DecodeAhead)
    Decoded, // ... and they are decoded: entering the sheet reads and decodes nothing
};

// What is there for this language. The first ask, and one for another language, start the reading. The game's thread alone asks; never waits.
PictureFiles LookAtPictureFiles(int language);
// From Read on, till the language changes.
const FacesRead &FacesAhead();
// At Read: the thread decodes the sheet's pictures into the port's own cache of them (none: there is no sheet, so nothing to decode).
void DecodeAhead(const texture_catalog::Source *sheet);
// The message font's file has been read, so the game opens it at once.
bool FontFileRead();

} // namespace coop::ui
