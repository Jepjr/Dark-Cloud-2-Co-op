// rod_page.cpp: the Bait board on the Item page of the hero who holds the fishing rod (seams coop_seam.hpp CoopSeamBaitBoard to
// CoopSeamBaitPage; s9-fishing-monica-rod; mockup debug\notes\mockups\monica-fishing picture 5, decision 148). Jep, 2026-12-19.
// Nothing here draws: the game's page draws its own parts. The layout (item.cfg.json) gives the board and the bait's icon to the first
// hero's page alone, and every other panel of the two pages stands at the same place, so the holder's page takes those parts of that
// page, in its order (the board under the weapon ring's panels, the icon over it). The game's lines that show and reach the bait ask for
// "Max's page" and are answered with the holder's. The parts stay out of the menu's arena: the page points at them while the menu is open.
#include <array>
#include <cstring>

#include "coop/players/rod.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/view/game_api.hpp"
#include "coop/view/view.hpp"

namespace coop {
namespace {

constexpr int kPageParts = 64; // (the layout's pages have 42 and 40)
static_assert(int{MENU_ITEM_VIEW_MAX} == int{USER_CHARA_MAX} && int{MENU_ITEM_VIEW_MONICA} == int{USER_CHARA_MONICA}, "a hero's page is its number");

struct Page {
    std::array<MENUFORMPARTS_TYPE, kPageParts> parts{};
    CMenuPosDataForm                          *form = nullptr; // (the open menu's)
};
struct PageIn { // "Max's page" answered for another, around one of the menu's asks
    bool  in = false;
    short view_mode = 0;
    short sub_view = 0;
};
// LOCAL, lifetime: session. Each hero's Item page on this copy, made again at each opening. Never summed, never read by the step.
struct RodPage {
    Page   pages[HeroId::kCount];
    PageIn now;
};
RodPage g_rod_page;

Page &HoldersPage() {
    return g_rod_page.pages[rod::Holder().chr_no()];
}

const MENUFORMPARTS_TYPE *Named(const CMenuPosDataForm &form, const char *name) {
    for (int i = 0; i < form.parts_num; ++i) {
        if (form.parts[i].name != nullptr && std::strcmp(form.parts[i].name, name) == 0) {
            return &form.parts[i];
        }
    }
    return nullptr;
}

} // namespace

// A menu still open keeps its page's parts, which its form points at: only what the next menu must not find goes.
void ResetRodPage() {
    for (Page &page : g_rod_page.pages) {
        page.form = nullptr;
    }
    g_rod_page.now = {};
}

} // namespace coop

using namespace coop;

void CoopSeamBaitBoard(CMenuPosDataForm **view_form) {
    if (!rod::Elsewhere()) {
        return;
    }
    Page                   &page = HoldersPage();
    const CMenuPosDataForm *games = view_form[MENU_ITEM_VIEW_MAX];
    CMenuPosDataForm       *own = view_form[rod::Holder().chr_no()];
    page.form = nullptr;
    if (games == nullptr || own == nullptr) {
        return;
    }
    int  count = 0;
    bool fits = true;
    const auto add = [&](const MENUFORMPARTS_TYPE &part) {
        fits = fits && count < kPageParts;
        if (fits) {
            page.parts[static_cast<std::size_t>(count++)] = part;
        }
    };
    for (int i = 0; i < games->parts_num; ++i) {
        const MENUFORMPARTS_TYPE &part = games->parts[i];
        if (part.name != nullptr) {
            const MENUFORMPARTS_TYPE *const mine = Named(*own, part.name);
            add(mine != nullptr ? *mine : part);
        }
    }
    for (int i = 0; i < own->parts_num; ++i) {
        if (own->parts[i].name != nullptr && Named(*games, own->parts[i].name) == nullptr) {
            add(own->parts[i]);
        }
    }
    if (!fits) {
        return; // (a layout past the room keeps the page as the game has it)
    }
    own->parts = page.parts.data();
    own->parts_num = static_cast<s16>(count);
    page.form = own;
}

void CoopSeamBaitPanel(CMenuPosDataForm *form, int *chara_no) {
    if (!rod::Elsewhere()) {
        return;
    }
    if (*chara_no == rod::Holder().chr_no()) {
        *chara_no = USER_CHARA_MAX; // (the lines after it are the board's alone)
    } else if (*chara_no == USER_CHARA_MAX) {
        *chara_no = -1;
        form->SetPartDrawFlag("\x83\x47\x83\x54\x94\xC2", false); // (the board's name in the layout, as the game's line writes it)
        form->SetPartDrawFlag("esa0", false);
    }
}

void CoopSeamBaitPos(int *pos) {
    if (rod::Elsewhere() && HoldersPage().form != nullptr) {
        char part[] = "esa0";
        HoldersPage().form->GetPutPosXY(part, pos[0], pos[1]);
    }
}

void CoopSeamBaitPage(short *view_mode, short *sub_view, int in) {
    PageIn &now = g_rod_page.now;
    if (in == 0) {
        if (now.in) {
            *view_mode = now.view_mode;
            *sub_view = now.sub_view;
            now = {};
        }
        return;
    }
    if (now.in || !rod::Elsewhere()) {
        return;
    }
    const short holder = static_cast<short>(rod::Holder().chr_no());
    if (*view_mode == holder) {
        now = PageIn{true, *view_mode, *sub_view};
        *view_mode = MENU_ITEM_VIEW_MAX;
        *sub_view = USER_CHARA_MAX;
    } else if (*view_mode == MENU_ITEM_VIEW_MAX && in == 1) {
        now = PageIn{true, *view_mode, *sub_view};
        *view_mode = holder;
        *sub_view = holder;
    }
}
