// menu_aside.ipp: this copy's own open menu set aside while another player's hero change runs, and put back after it (part of bodies.cpp,
// included in place: no unit of its own). Jep, 2026-12-27. DCO2-NEW-coop-s7-menu-beside-change: a hero change is the game's whole menu run
// in its player's pass on every copy (ChangeHero), and the game has one menu: its globals, its arenas' heads and its texture blocks. DC1
// kept each menu's own set and changed them round (coop_fullmenu.cpp SecondIn, SecondOut). The same here, with what this game adds:
//   - the globals are no list by hand: the build reads them from the link's map (debug\build\snapregions.py, the menu: rules), and refuses one
//     that owns heap memory until a rule says what is to be done with it. An owner is moved as bytes: snapregions.py checks that its type may be;
//   - the change finds the menu as it lay before this copy's own opened (MenuOpens): the game's exit ends what its globals name;
//   - the arenas' rows in the port's register go with the heads (state arena_leases.ipp MenuRowsOut);
//   - the change's pictures lie in blocks of their own, past the place's table (event_slot.cpp ChangeBlocks), and a look for a picture by its
//     name in any block passes the open menu's by.
// A static a player's own part keeps for itself (CoopSeamOwnStatic: the menu's refresh count) is in no list: here it holds the world's value,
// which the change steps on every copy, and the menu's own is with its part.
// The files a menu waits for need nothing: a player's own part reads through its own queue (view own_part.cpp OwnReadsIn).

namespace {

// LOCAL, lifetime: process (this copy's own menu; no other copy knows of it, and nothing summed reads it).
struct MenuAsideStore {
    OpenMenuPart                  menu;          // the view's part, handed in at its start
    bool                          read = false;  // the exe's list was read (both empty: there is none, and a menu is shut as before)
    std::vector<state::MenuSpan>  plain, owners; // the menu's globals, by address: plain words, and what owns heap memory
    std::vector<unsigned char>    before;        // the plain ones as another menu is to find them (none: this copy's menu did not say it opens)
    std::vector<unsigned char>    owners_before; // the owners likewise: empty ones, then what the last change left in them
    std::uint64_t                 turn = 0;      // changes run beside a menu so far
    int                           hidden = -1;   // the first of the open menu's texture blocks while it is aside
};
MenuAsideStore g_menu_aside;

void ReadMenuGlobals() {
    if (g_menu_aside.read) {
        return;
    }
    g_menu_aside.read = true;
    std::FILE *in = std::fopen(state::ExeSidePath(".snapregions").c_str(), "r");
    char       line[1024];
    int        bad = 0;
    while (in != nullptr && std::fgets(line, sizeof line, in) != nullptr) {
        char               kind[8] = {};
        unsigned long long offset = 0, size = 0;
        if (std::sscanf(line, "%7s %llx %llx", kind, &offset, &size) != 3) {
            continue;
        }
        const std::string_view its = kind;
        if (its != "menu" && its != "menuown") {
            continue;
        }
        if (size == 0 || !state::ImageWritable(offset, size)) {
            ++bad;
            continue;
        }
        (its == "menu" ? g_menu_aside.plain : g_menu_aside.owners).push_back({reinterpret_cast<unsigned char *>(state::ImageBase() + offset), static_cast<std::size_t>(size)});
    }
    if (in != nullptr) {
        std::fclose(in);
    }
    if (bad > 0) { // (another build's file)
        g_menu_aside.plain.clear();
        g_menu_aside.owners.clear();
    }
    for (auto *spans : {&g_menu_aside.plain, &g_menu_aside.owners}) {
        std::ranges::sort(*spans, {}, &state::MenuSpan::at);
    }
    Say("players: menu aside: %d globals of the game's menu, %d owners of heap memory (%d refused)", static_cast<int>(g_menu_aside.plain.size()),
        static_cast<int>(g_menu_aside.owners.size()), bad);
}

std::vector<unsigned char> MenuBytes(const std::vector<state::MenuSpan> &spans) {
    std::vector<unsigned char> out;
    for (const state::MenuSpan &span : spans) {
        out.insert(out.end(), span.at, span.at + span.bytes);
    }
    return out;
}

void SetMenuBytes(const std::vector<state::MenuSpan> &spans, const std::vector<unsigned char> &bytes) {
    const unsigned char *from = bytes.data();
    for (const state::MenuSpan &span : spans) {
        std::memcpy(span.at, from, span.bytes);
        from += span.bytes;
    }
}

// One number over the menu's globals, for the log and the rows: the same before a change and after it.
std::uint64_t MenuSum() {
    std::uint64_t sum = 14695981039346656037ULL;
    for (const auto *spans : {&g_menu_aside.plain, &g_menu_aside.owners}) {
        for (const state::MenuSpan &span : *spans) {
            for (std::size_t i = 0; i < span.bytes; i += sizeof(std::uint64_t)) {
                std::uint64_t word = 0;
                std::memcpy(&word, span.at + i, std::min(sizeof word, span.bytes - i));
                sum = (sum ^ word) * 1099511628211ULL;
                sum ^= sum >> 32;
            }
        }
    }
    return sum;
}

// The heads of the menu's arenas as the change is to find them, once the globals as they lay before the menu are in.
class HeadsForChange final : public state::MenuRowsTold {
public:
    void Blank(const void *head) override {
        heads_.push_back({head, false});
    }
    void Keeps(const void *head) override {
        heads_.push_back({head, true});
    }
    // `open`: the menu's plain globals as they were taken. A head whose memory is the place's own is left as it is, its row too.
    void Set(const std::vector<unsigned char> &open) const {
        std::size_t from = 0, next = 0;
        std::vector<Head> heads = heads_;
        std::ranges::sort(heads, {}, &Head::at);
        for (const state::MenuSpan &span : g_menu_aside.plain) {
            const auto start = reinterpret_cast<std::uintptr_t>(span.at);
            for (; next < heads.size() && reinterpret_cast<std::uintptr_t>(heads[next].at) < start + span.bytes; ++next) {
                const auto within = reinterpret_cast<std::uintptr_t>(heads[next].at) - start;
                if (reinterpret_cast<std::uintptr_t>(heads[next].at) < start || within + sizeof(mgCMemory) > span.bytes) {
                    continue;
                }
                if (heads[next].keeps) {
                    std::memcpy(span.at + within, open.data() + from + within, sizeof(mgCMemory));
                } else {
                    std::memset(span.at + within, 0, sizeof(mgCMemory));
                }
            }
            from += span.bytes;
        }
    }

private:
    struct Head {
        const void *at;
        bool        keeps;
    };
    std::vector<Head> heads_;
};

// For as long as one lives: this copy's own menu is aside (nothing, where none is open here). `changer`: whose hero changes; its own menu
// is shut instead, by the view.
class MenuAside {
public:
    explicit MenuAside(PlayerNo changer) {
        if (g_menu_aside.menu.out == nullptr) {
            return;
        }
        const mgCMemory *const stack = g_menu_aside.menu.out(changer);
        if (stack == nullptr) {
            return;
        }
        const auto start = std::chrono::steady_clock::now();
        sum_ = MenuSum();
        render_ = std::make_unique<mgRENDER_INFO>(mgRenderInfo);
        pause_ = PauseEnable(0);
        open_ = MenuBytes(g_menu_aside.plain);
        owners_ = MenuBytes(g_menu_aside.owners);
        g_menu_aside.hidden = MenuArg.tex_block_top;
        HeadsForChange heads;
        rows_ = state::MenuRowsOut(g_menu_aside.plain.data(), g_menu_aside.plain.size(), stack, ++g_menu_aside.turn, heads);
        SetMenuBytes(g_menu_aside.plain, g_menu_aside.before);
        SetMenuBytes(g_menu_aside.owners, g_menu_aside.owners_before);
        heads.Set(open_);
        out_ms_ = MsSince(start);
    }
    ~MenuAside() {
        if (g_menu_aside.menu.in == nullptr) {
            return;
        }
        if (rows_ != nullptr) {
            const auto start = std::chrono::steady_clock::now();
            g_menu_aside.before = MenuBytes(g_menu_aside.plain);
            g_menu_aside.owners_before = MenuBytes(g_menu_aside.owners);
            SetMenuBytes(g_menu_aside.plain, open_);
            SetMenuBytes(g_menu_aside.owners, owners_);
            state::MenuRowsBack(rows_);
            g_menu_aside.hidden = -1;
            mgRenderInfo = *render_;
            mgActiveLighting(mgRenderInfo.active_light, 0); // (the slot it has: the lights are set anew at the next draw)
            PauseEnable(pause_);
            const std::uint64_t sum = MenuSum();
            Say("players: menu aside: put back after a hero change, %s (sum %016llx, %d globals, %d bytes, %.1f ms aside, %.1f ms back)",
                sum == sum_ ? "as it was" : "NOT AS IT WAS", static_cast<unsigned long long>(sum), static_cast<int>(g_menu_aside.plain.size() + g_menu_aside.owners.size()),
                static_cast<int>(open_.size() + owners_.size()), out_ms_, MsSince(start));
        }
        g_menu_aside.menu.in();
    }
    // In the changer's pass: MenuArg is each player's own there (a view static), so the change's blocks are named once the pass has put the
    // changer's in, and it goes out as it came. Named before the pass, they were the open menu's own blocks again, which are hidden: a crash.
    void PassBegan() {
        if (rows_ != nullptr) {
            changers_ = std::exchange(MenuArg.tex_block_top, ChangeBlocks());
        }
    }
    void PassEnds() const {
        if (rows_ != nullptr) {
            MenuArg.tex_block_top = changers_;
        }
    }
    MenuAside(const MenuAside &) = delete;
    MenuAside &operator=(const MenuAside &) = delete;

private:
    std::vector<unsigned char>     open_, owners_;
    std::unique_ptr<mgRENDER_INFO> render_;
    void                          *rows_ = nullptr;
    std::uint64_t                  sum_ = 0;
    int                            pause_ = 0;
    int                            changers_ = 0; // the first of the menu's blocks in the changer's own MenuArg
    double                         out_ms_ = 0;
};

} // namespace

void SetOpenMenu(const OpenMenuPart &menu) {
    g_menu_aside.menu = menu;
}

void MenuOpens() {
    ReadMenuGlobals();
    g_menu_aside.before = MenuBytes(g_menu_aside.plain);
    if (g_menu_aside.owners_before.empty()) {
        g_menu_aside.owners_before.resize(MenuBytes(g_menu_aside.owners).size()); // (zero bytes: empty owners)
    }
}

bool MenuMayStandAside() {
    return !g_menu_aside.plain.empty() && !g_menu_aside.before.empty() && ChangeBlocks() > 0;
}

bool MenuAsideHides(int block) {
    return g_menu_aside.hidden >= 0 && block >= g_menu_aside.hidden && block < g_menu_aside.hidden + kMenuBlocks;
}

namespace {
std::vector<int> g_hidden_models; // LOCAL, lifetime: process. HideModelBlocks: this copy's lobby alone, from a model's load to its end.
}
void HideModelBlocks(std::vector<int> blocks) {
    g_hidden_models = std::move(blocks);
}
bool ModelBlockHidden(int block) {
    return std::ranges::find(g_hidden_models, block) != g_hidden_models.end();
}
