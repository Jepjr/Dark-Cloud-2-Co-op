// moment.cpp: moment.hpp. Jep, 2026-12-27.
#include "coop/split/moment.hpp"

#include <algorithm>
#include <cstddef>

#include "coop/split/ring.hpp"

namespace coop::split {
namespace {

constexpr int           kKindAt = 28, kReaderAt = 24, kAsksAt = 23; // CONST. The word: kind, reader, asks, then the players' bits
constexpr std::uint32_t kPlayers = (1u << kAsksAt) - 1;             // CONST.
static_assert((1 << (kKindAt - kReaderAt)) > kMaxPlayers && kAsksAt >= kMaxPlayers); // (a number and a bit for each)

// The pane's word is new enough (kWordNs; its load's end counts: its next word comes a frame later), or its game is in a load that every other pane's
// is in too, or was so shortly before.
bool WordHolds(const std::vector<MomentPane> &panes, const MomentPane &pane, std::int64_t now) {
    return now - std::max(pane.said_ns, pane.loaded_ns) <= kWordNs || (pane.loading && std::ranges::all_of(panes, [now](const MomentPane &each) {
               return !each.there || each.loading || now - each.loaded_ns <= kWordNs;
           }));
}

} // namespace

std::uint32_t MomentWord(const Moment &moment) {
    return static_cast<std::uint32_t>(moment.kind) << kKindAt | (static_cast<std::uint32_t>(moment.reader) & 15u) << kReaderAt |
           (moment.asks ? 1u << kAsksAt : 0u) | (moment.players & kPlayers);
}

Moment MomentOf(std::uint32_t word) {
    return {static_cast<MomentKind>(word >> kKindAt), word & kPlayers, static_cast<int>(word >> kReaderAt & 15u), (word >> kAsksAt & 1u) != 0};
}

int AcrossPane(const std::vector<MomentPane> &panes, int across, std::int64_t now) {
    const int count = static_cast<int>(panes.size());
    int       here = 0, lead = -1, lobby = -1;
    bool      asks = false;
    const auto goes_on = [&](int v) {
        const MomentPane &pane = panes[static_cast<std::size_t>(v)];
        return pane.there && !pane.still && WordHolds(panes, pane, now);
    };
    for (int v = 0; v < count; v++) {
        const MomentPane &pane = panes[static_cast<std::size_t>(v)];
        if (!pane.there) {
            continue;
        }
        if (pane.player <= 0) {
            return -1;
        }
        here++;
        asks = asks || pane.said.asks;
        lobby = lobby < 0 && pane.said.kind == MomentKind::kLobby && goes_on(v) ? v : lobby;
        lead = lead < 0 || pane.player < panes[static_cast<std::size_t>(lead)].player ? v : lead;
    }
    if (here < 2) {
        return -1;
    }
    if (lobby >= 0) {
        return lobby;
    }
    if (asks) {
        return -1;
    }
    const MomentPane &leads = panes[static_cast<std::size_t>(lead)];
    if (leads.said.kind == MomentKind::kNone || leads.said.kind == MomentKind::kLobby || !WordHolds(panes, leads, now)) {
        return -1;
    }
    int reader = lead;
    for (int v = 0; v < count; v++) {
        const MomentPane &pane = panes[static_cast<std::size_t>(v)];
        if (pane.there && (leads.said.players & MomentBit(pane.player)) == 0) {
            return -1;
        }
        reader = pane.there && pane.player == leads.said.reader ? v : reader;
    }
    if (across >= 0 && across < count && goes_on(across)) {
        return across;
    }
    return goes_on(reader) ? reader : goes_on(lead) ? lead : -1;
}

std::vector<Rect> Places(const std::vector<bool> &there, int width, int height, Layout layout, int across) {
    std::vector<Rect>       at(there.size());
    const std::vector<Rect> panes = Panes(static_cast<int>(std::count(there.begin(), there.end(), true)), width, height, layout);
    std::size_t             next = 0;
    for (std::size_t v = 0; v < there.size(); v++) {
        if (across >= 0) {
            at[v] = there[v] && static_cast<int>(v) == across ? Rect{0, 0, width, height} : Rect{};
        } else if (there[v] && next < panes.size()) {
            at[v] = panes[next++];
        }
    }
    return at;
}

int Dipped(int dip, bool out) {
    constexpr int kStep = kDipFull / kDipFrames;
    return out ? std::min(kDipFull, dip + kStep) : std::max(0, dip - kStep);
}

int LitPerMille(const std::uint8_t *rgba, std::uint32_t width, std::uint32_t height) {
    constexpr int kBar = 12;
    std::uint32_t lit = 0, seen = 0;
    for (std::uint32_t y = 8; y < height; y += 16) {
        const std::uint8_t *const row = rgba + static_cast<std::size_t>(y) * width * 4;
        for (std::uint32_t x = 8; x < width; x += 16, seen++) {
            const std::uint8_t *const pixel = row + static_cast<std::size_t>(x) * 4;
            lit += std::max({pixel[0], pixel[1], pixel[2]}) > kBar ? 1u : 0u;
        }
    }
    return seen == 0 ? -1 : static_cast<int>(static_cast<std::uint64_t>(lit) * 1000 / seen);
}

bool MomentTurns(const std::vector<ChangingPane> &panes, std::int64_t told_ns, std::int64_t now) {
    bool any = false, every = true;
    for (const ChangingPane &pane : panes) {
        const bool shown = pane.there && pane.turn.w > 0;
        any = any || (shown && pane.ready);
        every = every && (!shown || pane.ready);
    }
    return any && (every || now - told_ns > kSameDoorNs);
}

bool StoodStill(const ChangingPane &pane, std::int64_t told_ns, std::int64_t now) {
    return pane.there && pane.turn.w > 0 && !pane.ready && !pane.loading && now - std::max(told_ns, pane.loaded_ns) > kBlackNs;
}

namespace {

// Its copy has shown no life for kWordNs, out of any load.
bool Hangs(const Ring &ring, int view, std::int64_t now) {
    return ring.Player(view) != 0 && !ring.Loading(view) && ring.BeatNs(view) != 0 && now - std::max(ring.BeatNs(view), ring.LoadedNs(view)) > kWordNs;
}

} // namespace

bool PaneWaits(const Ring &ring, int view, std::int64_t now) {
    return ring.Plays(view) && Hangs(ring, view, now);
}

bool PaneStops(bool said_it_ends, int player, bool again_in_vain) {
    return again_in_vain || (!said_it_ends && player != 0);
}

bool SessionHere(const Ring &ring) {
    for (int v = 0; v < kViews; v++) {
        if (ring.There(v) && ring.Player(v) != 0) {
            return true;
        }
    }
    return false;
}

bool EveryPanePlays(const Ring &ring, std::uint32_t views, std::int64_t now) {
    for (int v = 0; v < kViews; v++) {
        if ((views >> v & 1u) != 0 && !ring.Left(v) && !ring.Plays(v) && !Hangs(ring, v, now)) {
            return false;
        }
    }
    return true;
}

std::optional<int> LoadAcross(const Ring &ring, std::uint32_t views, bool beside, std::int64_t now) {
    const int first = FirstView(ring);
    if (first < 0 || EveryPanePlays(ring, views, now)) {
        return -1;
    }
    return beside && MomentOf(ring.Moment(first)).kind != MomentKind::kLobby ? std::nullopt : std::optional<int>(first);
}

bool SayMoment(const Moment &moment) {
    const Pane &pane = ThisPane();
    if (pane.ring == nullptr) {
        return false;
    }
    const std::uint32_t word = MomentWord(moment);
    const bool          anew = pane.ring->Moment(pane.view) != word;
    pane.ring->SayMoment(pane.view, word, NowNs());
    return anew;
}

} // namespace coop::split
