// pane_words.cpp: the two boxes a split screen's window shows in this copy's pane when this game cannot (pane-notes; mockups 1228\5a and 5b). Jep,
// 2026-12-28. The window has no game and so none of its letters: while this copy plays it draws both ahead, each once, on pictures of its own that
// nobody sees, and puts them into the ring (split PaneWord). Again when its pane's size, its player's name or the buttons' look changes.
// Draw-only: nothing of the step reads it. DC1's window writes with its own letters (coop_split_owner.ipp, "PLAYER n DISCONNECTED").
#include <optional>
#include <string>

#include "coop/core/log_line.hpp"
#include "coop/players/player_table.hpp"
#include "coop/players/players.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"
#include "coop/view/ui_native.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr int kWords = static_cast<int>(split::PaneWord::kCount); // CONST

// LOCAL, lifetime: process. What the boxes in the ring were drawn for, and the one on its way there.
struct PaneWords {
    std::string has[kWords], drawn_for;
    int         drawing = -1; // drawn into its pictures in the last frame, not read yet
};
PaneWords g_pane_words;

std::string TextOf(int word, const std::string &name) {
    return static_cast<split::PaneWord>(word) == split::PaneWord::kWaits ? "Waiting for " + name + "'s game..."
                                                                         : name + "'s game has stopped.\nPress [start] to join again.";
}

// What a box of this copy's would be drawn for now ("": this copy is no pane, or its player is in no session).
std::string LookNow(std::string &name) {
    const split::Pane            &pane = split::ThisPane();
    const std::optional<PlayerNo> own = pane.ring != nullptr ? ViewPlayer() : std::nullopt;
    std::uint32_t                 width = 0, height = 0;
    if (!own || !pane.ring->PaneSize(pane.view, width, height)) { // (a pane that stands unseen keeps the boxes it has)
        return "";
    }
    name = ShownName(*own);
    return ui::BoxPictureLook() + " " + name;
}

} // namespace

void PaneWordsDraw() {
    PaneWords        &g = g_pane_words;
    std::string       name;
    const std::string look = g.drawing < 0 ? LookNow(name) : "";
    for (int word = 0; word < kWords && !look.empty(); ++word) {
        if (g.has[word] != look) { // (one a frame)
            if (ui::BoxPictureDraw(TextOf(word, name).c_str())) {
                g.drawing = word;
                g.drawn_for = look;
            }
            return;
        }
    }
}

void PaneWordsFrame() {
    PaneWords &g = g_pane_words;
    ui::BoxPictureRest();
    if (g.drawing < 0) {
        return;
    }
    ui::BoxPicture picture;
    if (!ui::BoxPictureRead(picture)) { // (its frame was not rendered yet)
        return;
    }
    const split::Pane &pane = split::ThisPane();
    const bool         said = pane.ring != nullptr && pane.ring->SayWord(pane.view, static_cast<split::PaneWord>(g.drawing), picture.width, picture.height, picture.rgba.data());
    LogLine("view: this pane's box %d for the window: %ux%u, %s", g.drawing, picture.width, picture.height, said ? "in the ring" : "NOT in the ring");
    g.has[g.drawing] = g.drawn_for;
    g.drawing = -1;
}

} // namespace coop
