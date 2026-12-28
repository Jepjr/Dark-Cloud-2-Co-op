// window_lobby.cpp: window_lobby.hpp. Jep, 2026-12-28.
#include "coop/split/window_lobby.hpp"

#include "coop/split/moment.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"

namespace coop::split {
namespace {

// An ask of the first pane's lobby stands while its asker is there, another than the first, and no longer than a word (kWordNs).
bool AskStands(const Ring &ring) {
    const int asks = ring.LobbyAsk();
    return asks >= 0 && ring.There(asks) && asks != FirstView(ring) && NowNs() - ring.LobbyAskNs() <= kWordNs;
}

} // namespace

int WindowLobby() {
    const Pane &pane = ThisPane();
    for (int v = 0; pane.ring != nullptr && v < kViews; v++) {
        if (pane.ring->There(v) && MomentOf(pane.ring->Moment(v)).kind == MomentKind::kLobby && NowNs() - pane.ring->MomentNs(v) <= kWordNs) {
            return v;
        }
    }
    return -1;
}

bool HeldByLobby() {
    const Pane &pane = ThisPane();
    if (pane.ring == nullptr || pane.view < 0 || !pane.ring->Plays(pane.view)) {
        return false;
    }
    const int lobby = WindowLobby();
    return lobby >= 0 ? lobby != pane.view : pane.ring->LobbyAsk() == pane.view && AskStands(*pane.ring);
}

bool LobbyIsHere() {
    return IsFirstPane();
}

bool AskLobby() {
    const Pane &pane = ThisPane();
    if (LobbyIsHere() || WindowLobby() >= 0 || AskStands(*pane.ring)) {
        return false;
    }
    pane.ring->AskLobby(pane.view, NowNs());
    return true;
}

int LobbyAsked() {
    const Pane &pane = ThisPane();
    return pane.ring != nullptr && IsFirstPane() && AskStands(*pane.ring) ? pane.ring->LobbyAsk() : -1;
}

void LobbyAnswered() {
    if (const Pane &pane = ThisPane(); pane.ring != nullptr && IsFirstPane()) {
        pane.ring->AskLobby(-1, 0);
    }
}

void ForwardToLobby(std::uint32_t pressed) {
    if (const Pane &pane = ThisPane(); pane.ring != nullptr && pressed != 0) {
        pane.ring->GiveLobbyKeys(pane.view, pressed);
    }
}

std::uint32_t TakeForwarded() {
    const Pane   &pane = ThisPane();
    std::uint32_t pressed = 0;
    for (int v = 0; pane.ring != nullptr && v < kViews; v++) {
        pressed |= v != pane.view ? pane.ring->TakeLobbyKeys(v) : 0;
    }
    return pressed;
}

} // namespace coop::split
