// talk_words.cpp: whose screen shows the words of a refused pick (players support_talk.cpp; setup-decisions 170). Jep, 2026-12-21.
// The window is the event's own, made alike by every copy's step; it is a player's alone, so a copy that draws for another player
// leaves its draw out, while that player is in the place: the event of one who left runs on as the others' and waits for their
// press (draw-only: the step reads the window as its sayer's copy says it stands, text_windows.cpp).
#include <optional>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/bodies.hpp"
#include "coop/players/support.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

// LOCAL, lifetime: process. What this copy's last frame did with a player's words, for the rows' line: the player, negative where it left them out (0: none).
int g_words_said = 0;

} // namespace
} // namespace coop

using namespace coop;

int CoopSeamMesHidden(ClsMes *mes) {
    const std::optional<PlayerNo> picker = support::WordsTo(mes);
    if (!picker) {
        if (support::IsWordsWindow(mes)) {
            g_words_said = 0; // (its next words)
        }
        return 0;
    }
    const bool hidden = ViewPlayer() != picker && !SwitchOn(TestSwitch::kSupportRefusedAll) &&
                        (InPlace(*picker) || SwitchOn(TestSwitch::kSupportRefusedGone));
    const int  said = hidden ? -picker->number() : picker->number();
    if (g_words_said != said) {
        g_words_said = said;
        LogLine("view: the words of player %d's refused pick are %s on this copy", picker->number(), hidden ? "not drawn" : "drawn");
    }
    return hidden ? 1 : 0;
}
