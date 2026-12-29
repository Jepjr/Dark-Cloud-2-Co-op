// ring.cpp: the split screen's frame ring (ring.hpp). Jep, 2026-12-20. DC1's coop_split.cpp SharedRing (its Open, Publish,
// BeginRead, EndRead, SlotPixelsWanted, and of its Control block what the window here needs).
#include "coop/split/ring.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

namespace coop::split {
namespace {

constexpr std::uint32_t kMagic = 0x32435053; // 'SPC2'
constexpr std::uint32_t kVersion = 13; // 2: the reader's request, a picture's stages (s11-split-pace); 3: the window's words (s11-split-window); 4: the layout chosen, a view's load (s11-split-lobby); 5: the first pane's game, not its port alone (s11-split-way-in); 6: the display settings (s11-one-display); 7: a view's moment (s11-scene-across); 8: the window is up (local-seats); 9: the device a view's sound plays on (speaker-follows); 10: the lobby in play (split-join-in-play); 11: a view plays (split-first-load); 12: a view hosts (split-four); 13: a pane's own words, and its game started again (pane-notes)
constexpr int           kPadBytes = 256;
constexpr int           kSoundBytes = 256;
constexpr int           kGameBytes = 32; // (an address with its port is 21 letters at most, a code 11)
constexpr int           kNameBytes = 64; // (a profile's name: 16 letters at most)
constexpr int           kWords = static_cast<int>(PaneWord::kCount);
constexpr int           kDisplayBytes = 1024; // (the set is some 230 letters)

struct Slot {
    std::atomic<std::uint32_t> state; // even: stable; odd: being written
    FrameTag                   tag;
};

} // namespace

// SHARED between the session's copies on this PC (the mapping), lifetime: process: no game state, never in the step.
struct Ring::Header {
    std::atomic<std::uint32_t> magic;
    std::uint32_t              version;
    std::uint32_t              views;
    std::uint32_t              slots;
    std::uint64_t              slot_bytes;
    struct View {
        std::atomic<std::uint32_t> pid;       // its copy (0: none yet)
        std::atomic<std::int64_t>  beat_ns;   // its copy's last publish or look
        std::atomic<std::int64_t>  ending_ns; // its copy said it ends now (a test's kill), 0 none
        std::atomic<std::int32_t>  latest;    // the newest published slot, -1 none
        std::atomic<std::int32_t>  reading;   // the slot the reader reads, -1 none
        std::atomic<std::uint32_t> taken;     // the seq of the newest the reader took
        std::atomic<std::uint32_t> req_lock;  // odd while the request is being written
        std::atomic<std::uint32_t> req_seq;   // the reader's requests so far
        std::atomic<std::int64_t>  req_ns;    // the newest's moment
        std::atomic<std::uint32_t> shown;     // the seq of the newest picture its game showed
        std::atomic<std::int32_t>  card_mb;   // its copy's memory on the graphics card, -1 not known
        std::atomic<std::uint64_t> pane;      // its pane's width << 32 | height, 0 none said
        std::atomic<std::uint32_t> player;    // its player's number, 0 in no session
        std::atomic<std::uint32_t> left;      // 1: the window saw its copy gone
        std::atomic<std::uint32_t> loading;   // 1: its game is in a load
        std::atomic<std::int64_t>  loaded_ns; // when its last load ended, 0 none yet
        std::atomic<std::uint32_t> plays;     // 1: its game came into play in this session
        std::atomic<std::uint32_t> hosts;     // 1: its copy hosts the session it is in
        std::atomic<std::uint32_t> moment;    // the moment its copy is in (moment.hpp), 0 none
        std::atomic<std::int64_t>  moment_ns; // when it said so last
        std::atomic<std::uint32_t> lobby_keys; // its player's presses for the window's lobby, not taken yet
        std::atomic<std::uint32_t> pad_lock;  // odd while pad is being written
        char                       pad[kPadBytes];
        std::atomic<std::uint32_t> sound_lock; // odd while sound is being written
        char                       sound[kSoundBytes];
        std::atomic<std::uint32_t> stopped;    // 1: its game ended by itself, its pane stays
        std::atomic<std::uint32_t> no_way;     // 1: its copy finds no way to the host yet
        std::atomic<std::uint32_t> again_lock; // odd while the next is being written
        struct Again {
            char          join[kGameBytes], profile[kNameBytes];
            std::uint32_t by_code;
            std::int32_t  asker_port, hero, language;
            std::uint64_t who;
        } again;
        struct Word {
            std::atomic<std::uint32_t> lock; // odd while it is being written; a new value is a new box; 0 none
            std::uint32_t              width, height;
        } word[kWords];
        std::atomic<std::uint32_t> key_lock;  // odd while keys are being written; a new value is new keys
        Ring::Keys                 keys;
        Slot                       slots[kSlots];
    } view[kViews];
    std::atomic<std::uint32_t> window_pid;
    std::atomic<std::uint32_t> up; // 1: the window shows its first picture
    std::atomic<std::uint32_t> focused;
    std::atomic<std::uint32_t> closing;
    std::atomic<std::uint32_t> game_lock; // odd while the game is being written
    std::uint32_t              game_by_code;
    char                       game[kGameBytes];
    std::atomic<std::uint32_t> layout; // the layout chosen, by its number + 1; 0 none yet
    std::atomic<std::uint32_t> lobby_ask; // the view that asks for the window's lobby, + 1; 0 none
    std::atomic<std::int64_t>  lobby_ask_ns;
    std::atomic<std::uint32_t> displays; // how many times the display settings were said
    struct Display {
        std::atomic<std::uint32_t> lock;  // odd while it is being written
        std::atomic<std::uint32_t> order; // which saying of all it is, 0 none
        char                       text[kDisplayBytes];
    } display[kViews + 1]; // a view's each, and the window's
};

namespace {

std::size_t HeadBytes() {
    return (sizeof(Ring::Header) + 4095) & ~std::size_t{4095};
}

} // namespace

// A mapping's bytes: the header, each view's slots, each view's boxes.
static std::size_t AllBytes(std::uint64_t slot_bytes) {
    return HeadBytes() + slot_bytes * kSlots * kViews + kWordPixels * 4 * kWords * kViews;
}

std::int64_t NowNs() {
    LARGE_INTEGER now, rate;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&rate);
    return static_cast<std::int64_t>(static_cast<long double>(now.QuadPart) * 1e9L / static_cast<long double>(rate.QuadPart));
}

std::uint64_t Hash(const std::uint8_t *bytes, std::size_t size) {
    std::uint64_t hash = 1469598103934665603ull;
    std::size_t   at = 0;
    for (; at + 8 <= size; at += 8) {
        std::uint64_t word;
        std::memcpy(&word, bytes + at, 8);
        hash = (hash ^ word) * 1099511628211ull;
    }
    for (; at < size; at++) {
        hash = (hash ^ bytes[at]) * 1099511628211ull;
    }
    return hash;
}

const char *Ring::Why(Refused why) {
    switch (why) {
    case Refused::kNone: return "none";
    case Refused::kNotMade: return "the mapping could not be made or mapped";
    case Refused::kNeverReady: return "its maker never finished it (2 s)";
    case Refused::kWrongBuild: return "another build's ring";
    case Refused::kWrongSize: return "its slots are of another size";
    }
    return "?";
}

std::unique_ptr<Ring> Ring::Open(const std::string &session, std::uint64_t slot_pixels, Refused *why_not, std::uint64_t *their_slot_bytes) {
    *why_not = Refused::kNone;
    *their_slot_bytes = 0;
    const std::string   name = "Local\\dc2_split_" + session;
    const std::uint64_t slot_bytes = slot_pixels * 4;
    const std::uint64_t total = AllBytes(slot_bytes);
    HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(total >> 32),
                                        static_cast<DWORD>(total & 0xffffffffu), name.c_str());
    if (mapping == nullptr) {
        *why_not = Refused::kNotMade;
        return nullptr;
    }
    const bool maker = GetLastError() != ERROR_ALREADY_EXISTS;
    auto      *base = static_cast<std::uint8_t *>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, static_cast<SIZE_T>(total)));
    if (base == nullptr) {
        CloseHandle(mapping);
        *why_not = Refused::kNotMade;
        return nullptr;
    }
    std::unique_ptr<Ring> ring(new Ring());
    ring->mapping_ = mapping;
    ring->base_ = base;
    ring->header_ = reinterpret_cast<Header *>(base);
    ring->slot_bytes_ = slot_bytes;
    Header &h = *ring->header_;
    if (maker) { // (a new mapping is zeros: its maker fills the header, the magic last; every other opener waits for it below)
        h.version = kVersion;
        h.views = kViews;
        h.slots = kSlots;
        h.slot_bytes = slot_bytes;
        for (Header::View &v : h.view) {
            v.latest.store(-1);
            v.reading.store(-1);
            v.card_mb.store(-1);
        }
        h.magic.store(kMagic);
    }
    for (int i = 0; i < 2000 && h.magic.load() != kMagic; i++) {
        Sleep(1);
    }
    if (h.magic.load() != kMagic) {
        *why_not = Refused::kNeverReady;
        return nullptr;
    }
    if (h.version != kVersion || h.views != kViews || h.slots != kSlots) {
        *why_not = Refused::kWrongBuild;
        return nullptr;
    }
    if (h.slot_bytes != slot_bytes) {
        *why_not = Refused::kWrongSize;
        *their_slot_bytes = h.slot_bytes;
        return nullptr;
    }
    return ring;
}

Ring::~Ring() {
    if (base_ != nullptr) {
        UnmapViewOfFile(base_);
    }
    if (mapping_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(mapping_));
    }
}

std::size_t Ring::Bytes() const {
    return AllBytes(slot_bytes_);
}

std::uint8_t *Ring::WordPixels(int view, PaneWord word) const {
    return base_ + HeadBytes() + slot_bytes_ * kSlots * kViews + kWordPixels * 4 * (static_cast<std::size_t>(view) * kWords + static_cast<std::size_t>(word));
}

std::uint8_t *Ring::SlotPixels(int view, int slot) const {
    return base_ + HeadBytes() + slot_bytes_ * (static_cast<std::size_t>(view) * kSlots + slot);
}

bool Ended(std::uint32_t pid) {
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (process == nullptr) {
        return GetLastError() == ERROR_INVALID_PARAMETER; // (no such process: ended and gone)
    }
    DWORD      code = STILL_ACTIVE;
    const bool ended = WaitForSingleObject(process, 0) == WAIT_OBJECT_0 || (GetExitCodeProcess(process, &code) && code != STILL_ACTIVE);
    CloseHandle(process);
    return ended;
}

// A view's marks as a new ring has them: nothing of the copy that had it before is the next one's. `left` last: until then the window looks at none.
void Ring::Fresh(int view) {
    Header::View &v = header_->view[view];
    v.latest.store(-1);
    v.reading.store(-1);
    v.taken.store(0);
    v.shown.store(0);
    v.lobby_keys.store(0);
    v.card_mb.store(-1);
    v.ending_ns.store(0);
    v.beat_ns.store(0);
    v.player.store(0);
    v.loading.store(0);
    v.loaded_ns.store(0);
    v.plays.store(0);
    v.hosts.store(0);
    v.moment.store(0);
    v.moment_ns.store(0);
    v.no_way.store(0);
    SaySound(view, "");
    SayAgain(view, {});
    v.stopped.store(0);
    v.left.store(0);
}

int Ring::Claim(std::uint32_t pid) {
    for (int v = 0; v < kViews; v++) {
        std::uint32_t none = 0;
        if (header_->view[v].pid.compare_exchange_strong(none, pid) || none == pid) {
            return v;
        }
    }
    for (int v = 0; v < kViews; v++) { // (none free: one whose copy has ended is taken over, cleared first)
        Header::View       &view = header_->view[v];
        const std::uint32_t was = view.pid.load();
        if (was != 0 && was != pid && Ended(was)) {
            std::uint32_t expected = was;
            if (view.pid.compare_exchange_strong(expected, pid)) {
                Fresh(v);
                return v;
            }
        }
    }
    return -1;
}

bool Ring::ClaimView(int view, std::uint32_t pid) {
    if (view < 0 || view >= kViews) {
        return false;
    }
    header_->view[view].pid.store(pid); // (the copy started for it: one a view at a time, the one before ended)
    Fresh(view);
    return true;
}

std::uint32_t Ring::Pid(int view) const { return header_->view[view].pid.load(); }
void          Ring::Ending(int view, std::int64_t ns) { header_->view[view].ending_ns.store(ns); }
std::int64_t  Ring::EndingNs(int view) const { return header_->view[view].ending_ns.load(); }
void          Ring::Beat(int view, std::int64_t ns) { header_->view[view].beat_ns.store(ns); }
std::int64_t  Ring::BeatNs(int view) const { return header_->view[view].beat_ns.load(); }
std::uint32_t Ring::TakenSeq(int view) const { return header_->view[view].taken.load(); }

void          Ring::Shown(int view, std::uint32_t seq) { header_->view[view].shown.store(seq); }
std::uint32_t Ring::ShownSeq(int view) const { return header_->view[view].shown.load(); }
void          Ring::CardMemory(int view, std::int32_t mb) { header_->view[view].card_mb.store(mb); }
std::int32_t  Ring::CardMemoryMb(int view) const { return header_->view[view].card_mb.load(); }

void Ring::SetPaneSize(int view, std::uint32_t width, std::uint32_t height) {
    header_->view[view].pane.store(static_cast<std::uint64_t>(width) << 32 | height);
}

bool Ring::PaneSize(int view, std::uint32_t &width, std::uint32_t &height) const {
    const std::uint64_t pane = header_->view[view].pane.load();
    width = static_cast<std::uint32_t>(pane >> 32);
    height = static_cast<std::uint32_t>(pane);
    return width != 0 && height != 0;
}

void Ring::SetPad(int view, const std::string &path) { // (the window alone writes these; a reader that meets a write takes it at its next look)
    Header::View &v = header_->view[view];
    v.pad_lock.fetch_add(1);
    std::memset(v.pad, 0, sizeof v.pad);
    std::memcpy(v.pad, path.data(), std::min(path.size(), sizeof v.pad - 1));
    v.pad_lock.fetch_add(1);
}

std::string Ring::Pad(int view) const {
    const Header::View &v = header_->view[view];
    char                path[kPadBytes];
    const std::uint32_t lock = v.pad_lock.load();
    std::memcpy(path, v.pad, sizeof path);
    path[sizeof path - 1] = 0;
    return (lock & 1u) == 0 && v.pad_lock.load() == lock ? std::string(path) : std::string();
}

void Ring::SaySound(int view, const std::string &device) { // (the view's copy alone writes it)
    Header::View &v = header_->view[view];
    v.sound_lock.fetch_add(1);
    std::memset(v.sound, 0, sizeof v.sound);
    std::memcpy(v.sound, device.data(), std::min(device.size(), sizeof v.sound - 1));
    v.sound_lock.fetch_add(1);
}

std::string Ring::Sound(int view) const {
    const Header::View &v = header_->view[view];
    char                device[kSoundBytes];
    const std::uint32_t lock = v.sound_lock.load();
    std::memcpy(device, v.sound, sizeof device);
    device[sizeof device - 1] = 0;
    return (lock & 1u) == 0 && v.sound_lock.load() == lock ? std::string(device) : std::string();
}

void Ring::SayAgain(int view, const AgainWords &words) { // (the view's copy alone writes it)
    Header::View       &v = header_->view[view];
    Header::View::Again said{};
    std::memcpy(said.join, words.join.data(), std::min(words.join.size(), sizeof said.join - 1));
    std::memcpy(said.profile, words.profile.data(), std::min(words.profile.size(), sizeof said.profile - 1));
    said.by_code = words.by_code ? 1 : 0;
    said.asker_port = words.asker_port;
    said.hero = words.hero;
    said.language = words.language;
    said.who = words.who;
    const std::uint32_t writing = v.again_lock.load() | 1u; // (left odd by a copy that ended inside its write: written over)
    v.again_lock.store(writing);
    v.again = said;
    v.again_lock.store(writing + 1);
}

AgainWords Ring::Again(int view) const {
    const Header::View       &v = header_->view[view];
    const std::uint32_t       lock = v.again_lock.load();
    const Header::View::Again said = v.again;
    if ((lock & 1u) != 0 || v.again_lock.load() != lock) {
        return {};
    }
    return {.join = said.join, .by_code = said.by_code != 0, .asker_port = said.asker_port, .who = said.who, .profile = said.profile, .hero = said.hero, .language = said.language};
}

bool Ring::SayWord(int view, PaneWord word, std::uint32_t width, std::uint32_t height, const std::uint8_t *rgba) {
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    if (pixels == 0 || pixels > kWordPixels) {
        return false;
    }
    Header::View::Word &said = header_->view[view].word[static_cast<int>(word)];
    const std::uint32_t writing = said.lock.load() | 1u;
    said.lock.store(writing);
    said.width = width;
    said.height = height;
    std::memcpy(WordPixels(view, word), rgba, pixels * 4);
    said.lock.store(writing + 1);
    return true;
}

bool Ring::ReadWord(int view, PaneWord word, std::uint32_t &seen, std::uint32_t &width, std::uint32_t &height, std::vector<std::uint8_t> &rgba) const {
    const Header::View::Word &said = header_->view[view].word[static_cast<int>(word)];
    const std::uint32_t       lock = said.lock.load();
    if (lock == seen || (lock & 1u) != 0) {
        return false;
    }
    width = said.width;
    height = said.height;
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    if (pixels == 0 || pixels > kWordPixels) {
        return false;
    }
    const std::uint8_t *const at = WordPixels(view, word);
    rgba.assign(at, at + pixels * 4);
    if (said.lock.load() != lock) {
        return false;
    }
    seen = lock;
    return true;
}

void Ring::SetKeys(int view, const Keys &keys) {
    Header::View &v = header_->view[view];
    v.key_lock.fetch_add(1);
    v.keys = keys;
    v.key_lock.fetch_add(1);
}

bool Ring::TakeKeys(int view, std::uint32_t &seen, Keys &keys) const {
    const Header::View &v = header_->view[view];
    const std::uint32_t lock = v.key_lock.load();
    if (lock == seen || (lock & 1u) != 0) {
        return false;
    }
    const Keys now = v.keys;
    if (v.key_lock.load() != lock) {
        return false;
    }
    seen = lock;
    keys = now;
    return true;
}

void          Ring::SayPlayer(int view, int number) { header_->view[view].player.store(static_cast<std::uint32_t>(number)); }
int           Ring::Player(int view) const { return static_cast<int>(header_->view[view].player.load()); }
void          Ring::SetLeft(int view, bool left) { header_->view[view].left.store(left ? 1 : 0); }
bool          Ring::Left(int view) const { return header_->view[view].left.load() != 0; }
void          Ring::SetStopped(int view, bool stopped) { header_->view[view].stopped.store(stopped ? 1 : 0); }
bool          Ring::Stopped(int view) const { return header_->view[view].stopped.load() != 0; }
void          Ring::SayNoWay(int view, bool none) { header_->view[view].no_way.store(none ? 1 : 0); }
bool          Ring::NoWay(int view) const { return header_->view[view].no_way.load() != 0; }
void          Ring::SetLoading(int view, bool loading) {
    if (!loading && header_->view[view].loading.load() != 0) {
        header_->view[view].loaded_ns.store(NowNs());
    }
    header_->view[view].loading.store(loading ? 1 : 0);
}
bool          Ring::Loading(int view) const { return header_->view[view].loading.load() != 0; }
std::int64_t  Ring::LoadedNs(int view) const { return header_->view[view].loaded_ns.load(); }
void          Ring::SayPlays(int view, bool plays) { header_->view[view].plays.store(plays ? 1 : 0); }
void          Ring::SayHosts(int view, bool hosts) { header_->view[view].hosts.store(hosts ? 1 : 0); }
bool          Ring::Hosts(int view) const { return header_->view[view].hosts.load() != 0; }
bool          Ring::There(int view) const { return Pid(view) != 0 && !Left(view) && EndingNs(view) == 0; }
bool          Ring::Plays(int view) const {
    return There(view) && Player(view) != 0 && header_->view[view].plays.load() != 0 && !Loading(view);
}
void          Ring::SayMoment(int view, std::uint32_t word, std::int64_t ns) {
    header_->view[view].moment.store(word);
    header_->view[view].moment_ns.store(ns);
}
std::uint32_t Ring::Moment(int view) const { return header_->view[view].moment.load(); }
std::int64_t  Ring::MomentNs(int view) const { return header_->view[view].moment_ns.load(); }
void          Ring::AskLobby(int view, std::int64_t ns) {
    header_->lobby_ask_ns.store(ns);
    header_->lobby_ask.store(static_cast<std::uint32_t>(view + 1));
}
int           Ring::LobbyAsk() const { return static_cast<int>(header_->lobby_ask.load()) - 1; }
std::int64_t  Ring::LobbyAskNs() const { return header_->lobby_ask_ns.load(); }
void          Ring::GiveLobbyKeys(int view, std::uint32_t pressed) { header_->view[view].lobby_keys.fetch_or(pressed); }
std::uint32_t Ring::TakeLobbyKeys(int view) { return header_->view[view].lobby_keys.exchange(0); }
void          Ring::SetLayout(int layout) { header_->layout.store(static_cast<std::uint32_t>(layout + 1)); }
int           Ring::Layout() const { return static_cast<int>(header_->layout.load()) - 1; }
void          Ring::SetWindow(std::uint32_t pid) { header_->window_pid.store(pid); }
std::uint32_t Ring::WindowPid() const { return header_->window_pid.load(); }
void          Ring::SetUp() { header_->up.store(1); }
bool          Ring::Up() const { return header_->up.load() != 0; }
void          Ring::SetFocused(bool focused) { header_->focused.store(focused ? 1 : 0); }
bool          Ring::Focused() const { return header_->focused.load() != 0; }
void          Ring::Close() { header_->closing.store(1); }
bool          Ring::Closing() const { return header_->closing.load() != 0; }

void Ring::SetGame(const Game &game) { // (the first pane's copy alone writes it)
    header_->game_lock.fetch_add(1);
    header_->game_by_code = game.by_code ? 1 : 0;
    std::memset(header_->game, 0, sizeof header_->game);
    std::memcpy(header_->game, game.typed.data(), std::min(game.typed.size(), sizeof header_->game - 1));
    header_->game_lock.fetch_add(1);
}

bool Ring::ReadGame(Game &game) const {
    char                typed[kGameBytes];
    const std::uint32_t lock = header_->game_lock.load();
    const bool          by_code = header_->game_by_code != 0;
    std::memcpy(typed, header_->game, sizeof typed);
    typed[sizeof typed - 1] = 0;
    if ((lock & 1u) != 0 || header_->game_lock.load() != lock) {
        return false;
    }
    game = Game{by_code, typed};
    return true;
}

std::uint32_t Ring::SayDisplay(int writer, const std::string &text) {
    if (writer < 0 || writer > kViews || text.size() >= kDisplayBytes) {
        return 0;
    }
    Header::Display    &mine = header_->display[writer];
    const std::uint32_t writing = mine.lock.load() | 1u; // (left odd by a copy that ended inside its write: written over)
    mine.lock.store(writing);
    const std::uint32_t order = header_->displays.fetch_add(1) + 1;
    std::memset(mine.text, 0, sizeof mine.text);
    std::memcpy(mine.text, text.data(), text.size());
    mine.order.store(order);
    mine.lock.store(writing + 1);
    return order;
}

bool Ring::ReadDisplay(std::uint32_t &seen, std::string &text) const {
    const Header::Display *newest = nullptr;
    std::uint32_t          order = seen;
    for (const Header::Display &said : header_->display) {
        if (said.order.load() > order) {
            newest = &said;
            order = said.order.load();
        }
    }
    if (newest == nullptr) {
        return false;
    }
    char                read[kDisplayBytes];
    const std::uint32_t lock = newest->lock.load();
    order = newest->order.load();
    std::memcpy(read, newest->text, sizeof read);
    read[sizeof read - 1] = 0;
    if ((lock & 1u) != 0 || newest->lock.load() != lock) {
        return false;
    }
    seen = order;
    text = read;
    return true;
}

bool Ring::DisplaySaid() const { return header_->displays.load() != 0; }

std::uint32_t Ring::Request(int view, std::int64_t ns) { // (one reader a ring: the one writer of a request)
    Header::View &v = header_->view[view];
    v.req_lock.fetch_add(1);
    v.req_ns.store(ns);
    const std::uint32_t seq = v.req_seq.fetch_add(1) + 1;
    v.req_lock.fetch_add(1);
    return seq;
}

bool Ring::PendingRequest(int view, std::uint32_t answered, std::uint32_t &seq, std::int64_t &ns) const {
    const Header::View &v = header_->view[view];
    if (v.req_seq.load() == answered) {
        return false;
    }
    for (int attempt = 0; attempt < 4; attempt++) { // (a reader ended inside its write leaves the lock odd: never waited for)
        const std::uint32_t lock = v.req_lock.load();
        seq = v.req_seq.load();
        ns = v.req_ns.load();
        if ((lock & 1u) == 0 && v.req_lock.load() == lock) {
            return seq != answered;
        }
    }
    return false;
}

void Ring::Publish(int view, FrameTag tag, const std::uint8_t *rgba) {
    Header::View      &v = header_->view[view];
    tag.publishing_ns = NowNs();
    const std::int32_t latest = v.latest.load();
    const std::int32_t reading = v.reading.load();
    std::int32_t       slot = 0;
    while (slot == latest || slot == reading) {
        slot++;
    }
    Slot &s = v.slots[slot];
    s.state.fetch_add(1);
    const std::size_t bytes = std::min<std::size_t>(static_cast<std::size_t>(tag.width) * 4 * tag.height, slot_bytes_);
    std::memcpy(SlotPixels(view, slot), rgba, bytes);
    tag.published_ns = NowNs();
    s.tag = tag;
    s.state.fetch_add(1);
    v.latest.store(slot);
    v.beat_ns.store(tag.published_ns);
}

bool Ring::BeginRead(int view, std::uint32_t after_seq, FrameTag &tag, const std::uint8_t *&pixels) {
    Header::View &v = header_->view[view];
    for (int attempt = 0; attempt < 4; attempt++) {
        const std::int32_t slot = v.latest.load();
        if (slot < 0) {
            return false;
        }
        v.reading.store(slot);
        if (v.latest.load() != slot) {
            continue; // (a newer one came between: the writer may pick the old one again)
        }
        const Slot &s = v.slots[slot];
        if ((s.state.load() & 1u) != 0) {
            continue;
        }
        tag = s.tag;
        if (tag.seq == after_seq) {
            v.reading.store(-1);
            return false;
        }
        pixels = SlotPixels(view, slot);
        return true;
    }
    v.reading.store(-1);
    return false;
}

void Ring::Taken(int view, std::uint32_t seq) { header_->view[view].taken.store(seq); }
void Ring::EndRead(int view) { header_->view[view].reading.store(-1); }

namespace {
constexpr char kSlotPixels[] = "DC2_SPLIT_PIXELS"; // CONST. RoomForWindow's number, in the environment of the games that copy starts
}

void RoomForWindow(int width, int height) {
    SetEnvironmentVariableA(kSlotPixels, nullptr); // (an earlier split's)
    const auto window = static_cast<std::uint64_t>(std::max(width, 0)) * static_cast<std::uint64_t>(std::max(height, 0));
    SetEnvironmentVariableA(kSlotPixels, std::to_string(std::max(SlotPixelsWanted(), window)).c_str());
}

std::uint64_t SlotPixelsWanted() {
    char text[24] = "";
    if (const DWORD size = GetEnvironmentVariableA(kSlotPixels, text, sizeof text); size > 0 && size < sizeof text) {
        if (const std::uint64_t told = std::strtoull(text, nullptr, 10); told != 0) {
            return told;
        }
    }
    struct Biggest {
        long long w = 0, h = 0;
    } biggest;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
            MONITORINFO info{};
            info.cbSize = sizeof info;
            if (GetMonitorInfoW(monitor, &info)) {
                auto *b = reinterpret_cast<Biggest *>(data);
                b->w = std::max<long long>(b->w, info.rcMonitor.right - info.rcMonitor.left);
                b->h = std::max<long long>(b->h, info.rcMonitor.bottom - info.rcMonitor.top);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&biggest));
    if (biggest.w <= 0 || biggest.h <= 0) {
        biggest = {1920, 1080};
    }
    return static_cast<std::uint64_t>(biggest.w) * static_cast<std::uint64_t>(biggest.h);
}

} // namespace coop::split
