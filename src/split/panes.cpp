// panes.cpp: panes.hpp. Jep, 2026-12-20.
#include "coop/split/panes.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <iterator>

#include "coop/split/ring.hpp"

namespace coop::split {
namespace {

constexpr const char *kKeys[static_cast<int>(Layout::kCount)] = {"side", "stacked", "quarters", "wide0", "wide1", "wide2", "tall0", "tall1", "tall2"}; // CONST

constexpr int kPadRows = 32; // CONST. More copies than one PC runs: one past the last has no row, and hears its controllers as if alone
constexpr int kClaimRows = 64; // CONST. More controllers, or save folders, than one PC has in use: one past the last is nobody's to take
constexpr std::uint32_t kFrontMs = 2000; // CONST. A window in front says so each tick; one silent this long (a load) keeps no Start from the others (DC1)

// LOCAL, lifetime: process. This copy's pane: presentation only, never read by the step.
Pane g_pane;
// LOCAL, lifetime: process. The loads this copy's game is in, one inside another: presentation only, never read by the step.
int g_loads = 0;

void SayLoading() {
    if (g_pane.ring != nullptr) {
        g_pane.ring->SetLoading(g_pane.view, g_loads > 0);
    }
}

} // namespace

std::vector<Layout> LayoutsFor(int panes) {
    if (panes == 3) {
        return {Layout::kQuarters, Layout::kWide0, Layout::kWide1, Layout::kWide2, Layout::kTall0, Layout::kTall1, Layout::kTall2};
    }
    if (panes > 3) {
        return {Layout::kQuarters};
    }
    return {Layout::kSide, Layout::kStacked};
}

const char *LayoutKey(Layout layout) {
    const int at = static_cast<int>(layout);
    return at >= 0 && at < static_cast<int>(Layout::kCount) ? kKeys[at] : "?";
}

std::optional<Layout> LayoutOf(std::string_view key) {
    for (int at = 0; at < static_cast<int>(Layout::kCount); at++) {
        if (key == kKeys[at]) {
            return static_cast<Layout>(at);
        }
    }
    return std::nullopt;
}

std::vector<Rect> Panes(int panes, int width, int height, Layout layout) {
    std::vector<Rect> out;
    if (panes <= 0 || width <= 0 || height <= 0) {
        return out;
    }
    layout = OfferedOr(layout, panes);
    if (panes == 3) {
        const int  w = width / 2, h = height / 2;
        const Rect tl{0, 0, w, h}, tr{w, 0, width - w, h}, bl{0, h, w, height - h}, br{w, h, width - w, height - h};
        const Rect top{0, 0, width, h}, bottom{0, h, width, height - h}, left{0, 0, w, height}, right{w, 0, width - w, height};
        switch (layout) {
        case Layout::kWide0: return {top, bl, br};
        case Layout::kWide1: return {bl, top, br};
        case Layout::kWide2: return {tl, tr, bottom};
        case Layout::kTall0: return {left, tr, br};
        case Layout::kTall1: return {tl, right, bl};
        case Layout::kTall2: return {tl, bl, right};
        default: return {tl, tr, bl};
        }
    }
    int cols = 1;
    if (panes > 1 && layout != Layout::kStacked) {
        while (cols * cols < panes) { // (two side by side, four two by two, past four the next square)
            cols++;
        }
    }
    const int rows = (panes + cols - 1) / cols;
    for (int i = 0; i < panes; i++) {
        const int c = i % cols, r = i / cols;
        const int x0 = width * c / cols, x1 = width * (c + 1) / cols, y0 = height * r / rows, y1 = height * (r + 1) / rows;
        out.push_back({x0, y0, x1 - x0, y1 - y0});
    }
    return out;
}

Layout OfferedOr(Layout layout, int panes) {
    const std::vector<Layout> offered = LayoutsFor(panes);
    return std::find(offered.begin(), offered.end(), layout) != offered.end() ? layout : offered.front();
}

int PanesInOneLoad(const std::vector<LoadingPane> &panes, std::int64_t now) {
    return static_cast<int>(std::count_if(panes.begin(), panes.end(), [now](const LoadingPane &pane) {
        return pane.there && (pane.loading || (pane.loaded_ns != 0 && now - pane.loaded_ns <= kSameDoorNs));
    }));
}

ChangingPane WithPicture(ChangingPane pane, int width, int height, std::int64_t shown_ns, std::int64_t taken_ns, std::int64_t now) {
    if (!Gave(pane) && shown_ns > taken_ns) {
        pane.shown_ns = shown_ns;
        pane.given_ns = now;
    }
    pane.ready = pane.ready || (width == pane.turn.w && height == pane.turn.h);
    return pane;
}

bool Gave(const ChangingPane &pane) { return pane.shown_ns != 0 && (pane.loading || pane.shown_ns > pane.loaded_ns); }

bool TellsNow(const std::vector<ChangingPane> &panes, std::int64_t now) {
    bool any = false, every = true, long_ago = false;
    for (const ChangingPane &pane : panes) {
        any = any || pane.there;
        every = every && (!pane.there || Gave(pane));
        long_ago = long_ago || (pane.there && Gave(pane) && now - pane.given_ns > kSameDoorNs);
    }
    return any && (every || long_ago);
}

bool TurnsNow(const std::vector<ChangingPane> &panes, bool told) {
    bool any = false, every = true, plays = false;
    for (const ChangingPane &pane : panes) {
        const bool keeps = pane.at.w == pane.turn.w && pane.at.h == pane.turn.h;
        any = any || pane.there;
        every = every && (!pane.there || pane.ready);
        plays = plays || (told && pane.there && pane.ready && !pane.loading && !keeps);
    }
    return any && (every || plays);
}

std::vector<PanePad> AssignPads(std::vector<PanePad> panes, const std::vector<std::string> &there) {
    std::vector<std::string> open;
    std::copy_if(there.begin(), there.end(), std::back_inserter(open), [](const std::string &path) { return !path.empty(); });
    const auto take = [&open](const std::string &path) {
        const auto at = std::find(open.begin(), open.end(), path);
        if (at == open.end()) {
            return false;
        }
        open.erase(at);
        return true;
    };
    for (PanePad &pane : panes) {
        if (!pane.there) {
            pane = PanePad{};
        } else if (!pane.has.empty() && !take(pane.has)) {
            pane.has.clear();
        }
    }
    for (PanePad &pane : panes) { // (after every pane kept its own)
        if (pane.has.empty() && !pane.last.empty() && take(pane.last)) {
            pane.has = pane.last;
        }
    }
    for (const bool had : {false, true}) {
        std::vector<PanePad *> without;
        for (PanePad &pane : panes) {
            if (pane.there && pane.has.empty() && pane.last.empty() != had) {
                without.push_back(&pane);
            }
        }
        const std::size_t give = std::min(open.size(), without.size());
        for (std::size_t i = 0; i < give; i++) {
            PanePad &pane = *without[without.size() - give + i];
            pane.has = pane.last = open[i];
        }
        open.erase(open.begin(), open.begin() + static_cast<std::ptrdiff_t>(give));
    }
    return panes;
}

struct PadCopies::Table { // (a new mapping is zeros: no row taken)
    struct Row {
        std::atomic<std::uint32_t> pid;
        std::atomic<std::uint32_t> window;
    } rows[kPadRows];
};

PadCopies::PadCopies(const std::string &name) {
    mapping_ = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Table), ("Local\\" + name).c_str());
    if (mapping_ != nullptr) {
        table_ = static_cast<Table *>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Table)));
    }
}

PadCopies::~PadCopies() {
    if (table_ != nullptr) {
        if (row_ >= 0) {
            table_->rows[row_].pid.store(0);
        }
        UnmapViewOfFile(table_);
    }
    if (mapping_ != nullptr) {
        CloseHandle(mapping_);
    }
}

bool PadCopies::MoreWindows(std::uint32_t pid, std::uint32_t window) {
    if (table_ == nullptr) {
        return false;
    }
    bool more = false;
    for (int r = 0; r < kPadRows; r++) {
        Table::Row   &row = table_->rows[r];
        std::uint32_t was = row.pid.load();
        if (was != 0 && was != pid && Ended(was)) {
            was = row.pid.compare_exchange_strong(was, 0) ? 0 : row.pid.load();
        }
        if (row_ < 0 && was == 0 && row.pid.compare_exchange_strong(was, pid)) {
            row_ = r;
        }
        if (r == row_) {
            row.window.store(window);
        } else if (was != 0 && row.window.load() != window) {
            more = true;
        }
    }
    return more;
}

struct PcClaims::Table { // (a new mapping is zeros: nothing claimed)
    struct Row {
        std::atomic<std::uint64_t> what;
        std::atomic<std::uint32_t> pid;
    } rows[kClaimRows];
    std::atomic<std::uint32_t> main, front, front_ms;
};

// One writer at a time over all copies; one that ended while it wrote lets the next in.
class PcClaims::Writing {
public:
    explicit Writing(const PcClaims &claims) : lock_(claims.lock_) {
        const DWORD got = claims.table_ != nullptr && lock_ != nullptr ? WaitForSingleObject(lock_, 1000) : WAIT_FAILED;
        ok_ = got == WAIT_OBJECT_0 || got == WAIT_ABANDONED;
    }
    ~Writing() {
        if (ok_) {
            ReleaseMutex(lock_);
        }
    }
    Writing(const Writing &) = delete;
    Writing &operator=(const Writing &) = delete;
    bool ok() const { return ok_; }

private:
    HANDLE lock_ = nullptr;
    bool   ok_ = false;
};

namespace {
std::uint64_t ClaimKey(const std::string &what) { // (FNV-1a)
    std::uint64_t key = 0xCBF29CE484222325ull;
    for (const char c : what) {
        key = (key ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
    }
    return key;
}
} // namespace

PcClaims::PcClaims(const std::string &name) {
    mapping_ = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Table), ("Local\\" + name).c_str());
    lock_ = CreateMutexA(nullptr, FALSE, ("Local\\" + name + "-lock").c_str());
    if (mapping_ != nullptr) {
        table_ = static_cast<Table *>(MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Table)));
    }
    if (std::uint32_t none = 0; table_ != nullptr) {
        table_->main.compare_exchange_strong(none, GetCurrentProcessId());
    }
}

PcClaims::~PcClaims() {
    if (table_ != nullptr) {
        UnmapViewOfFile(table_);
    }
    for (void *handle : {mapping_, lock_}) {
        if (handle != nullptr) {
            CloseHandle(handle);
        }
    }
}

std::uint32_t PcClaims::OwnerOf(const std::string &what) const {
    const std::uint64_t key = ClaimKey(what);
    for (int r = 0; table_ != nullptr && r < kClaimRows; r++) {
        const std::uint32_t pid = table_->rows[r].pid.load();
        if (pid != 0 && table_->rows[r].what.load() == key && !Ended(pid)) {
            return pid;
        }
    }
    return 0;
}

bool PcClaims::Claim(const std::string &what, std::uint32_t pid) {
    if (table_ == nullptr) {
        return true;
    }
    const Writing writing(*this);
    if (!writing.ok()) {
        return false;
    }
    if (const std::uint32_t owner = OwnerOf(what); owner != 0) {
        return owner == pid;
    }
    for (Table::Row &row : table_->rows) {
        if (const std::uint32_t was = row.pid.load(); was == 0 || Ended(was)) {
            row.pid.store(0);
            row.what.store(ClaimKey(what));
            row.pid.store(pid);
            return true;
        }
    }
    return false;
}

void PcClaims::Hand(const std::string &what, std::uint32_t from, std::uint32_t to) {
    const Writing       writing(*this);
    const std::uint64_t key = ClaimKey(what);
    for (int r = 0; writing.ok() && r < kClaimRows; r++) {
        if (table_->rows[r].what.load() == key && table_->rows[r].pid.load() == from) {
            table_->rows[r].pid.store(to);
        }
    }
}

void PcClaims::Free(const std::string &what, std::uint32_t pid) {
    Hand(what, pid, 0);
}

void PcClaims::SayFront(std::uint32_t pid, bool front) {
    said_front_ = true;
    if (table_ == nullptr) {
        return;
    }
    if (front) {
        table_->front_ms.store(static_cast<std::uint32_t>(GetTickCount()));
        table_->front.store(pid);
    } else {
        std::uint32_t me = pid;
        table_->front.compare_exchange_strong(me, 0);
    }
}

std::uint32_t PcClaims::Family() const {
    return table_ != nullptr ? table_->main.load() : GetCurrentProcessId();
}

bool PcClaims::SeatsStarts(std::uint32_t pid) const {
    if (table_ == nullptr || !said_front_) {
        return true;
    }
    const std::uint32_t front = table_->front.load(), main = table_->main.load();
    if (front == pid) {
        return true;
    }
    if (front != 0 && static_cast<std::uint32_t>(GetTickCount()) - table_->front_ms.load() < kFrontMs && !Ended(front)) {
        return false;
    }
    return main == pid || main == 0 || Ended(main);
}

bool HearsPads(bool in_front, bool more_windows) {
    return in_front || !more_windows;
}

void SetThisPane(const Pane &pane) {
    g_pane = pane;
    SayLoading(); // (a ring opened in a load)
}
const Pane &ThisPane() { return g_pane; }

int FirstView(const Ring &ring) {
    for (int v = 0; v < kViews; v++) {
        if (ring.There(v)) {
            return v;
        }
    }
    return -1;
}

bool IsFirstPane() {
    const int first = g_pane.ring != nullptr ? FirstView(*g_pane.ring) : -1;
    return first < 0 || first == g_pane.view;
}

bool WindowEnds(bool first, bool hosts, const std::vector<int> &left) {
    return left.empty() || hosts || (first && std::none_of(left.begin(), left.end(), [](int each) { return each != 0; }));
}

void SayMyPlayer(std::optional<PlayerNo> player) {
    if (g_pane.ring != nullptr) {
        g_pane.ring->SayPlayer(g_pane.view, player ? player->number() : 0);
    }
}

void SayIHost(bool hosts) {
    if (g_pane.ring != nullptr) {
        g_pane.ring->SayHosts(g_pane.view, hosts);
    }
}

void SayIPlay(bool plays) {
    if (g_pane.ring != nullptr) {
        g_pane.ring->SayPlays(g_pane.view, plays);
    }
}

bool InMyWindow(PlayerNo player) {
    if (g_pane.ring == nullptr) {
        return false;
    }
    for (int v = 0; v < kViews; v++) {
        if (g_pane.ring->Pid(v) != 0 && !g_pane.ring->Left(v) && g_pane.ring->Player(v) == player.number()) {
            return true;
        }
    }
    return false;
}

int PanesInMyWindow() {
    int panes = 0;
    for (int v = 0; g_pane.ring != nullptr && v < kViews; v++) {
        panes += g_pane.ring->Pid(v) != 0 && !g_pane.ring->Left(v) ? 1 : 0;
    }
    return panes;
}

int PlayerOfPane(int pane) {
    for (int v = 0; g_pane.ring != nullptr && v < kViews; v++) {
        if (g_pane.ring->Pid(v) != 0 && !g_pane.ring->Left(v) && pane-- == 0) {
            return g_pane.ring->Player(v);
        }
    }
    return 0;
}

Layout LayoutNow() {
    const int chosen = g_pane.ring != nullptr ? g_pane.ring->Layout() : -1;
    return OfferedOr(chosen >= 0 ? static_cast<Layout>(chosen) : Layout::kSide, PanesInMyWindow());
}

bool ChooseLayout(Layout layout) {
    const int panes = PanesInMyWindow();
    if (panes < 2 || OfferedOr(layout, panes) != layout) {
        return false;
    }
    g_pane.ring->SetLayout(static_cast<int>(layout));
    return true;
}

void LoadBegins() {
    g_loads++;
    SayLoading();
}

void LoadEnds() {
    g_loads = std::max(0, g_loads - 1); // (the first mode's own load has no begin)
    SayLoading();
}

std::string ProfileFolder(const std::string &name) {
    std::string low;
    for (const char c : name) {
        low += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    const bool numbered = low.size() == 4 && (low.starts_with("com") || low.starts_with("lpt")) && low[3] >= '0' && low[3] <= '9';
    const bool device = low == "con" || low == "prn" || low == "aux" || low == "nul" || numbered;
    std::string out;
    for (std::size_t i = 0; i < name.size(); i++) {
        const auto c = static_cast<unsigned char>(name[i]);
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool plain = letter || (c >= '0' && c <= '9') || c == '-' || c == '_' || (c == ' ' && i != 0 && i + 1 != name.size());
        if (plain && !(device && i == 0)) {
            out += name[i];
        } else {
            char hex[4];
            std::snprintf(hex, sizeof hex, "%%%02X", static_cast<unsigned>(c));
            out += hex;
        }
    }
    return out;
}

} // namespace coop::split
