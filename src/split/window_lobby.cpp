// window_lobby.cpp: window_lobby.hpp. Jep, 2026-12-28.
#include "coop/split/window_lobby.hpp"

#include "coop/split/moment.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"

namespace coop::split {
namespace {

bool There(const Ring &ring, int view) {
    return ring.Pid(view) != 0 && !ring.Left(view) && ring.EndingNs(view) == 0;
}

} // namespace

int WindowLobby() {
    const Pane &pane = ThisPane();
    for (int v = 0; pane.ring != nullptr && v < kViews; v++) {
        if (There(*pane.ring, v) && MomentOf(pane.ring->Moment(v)).kind == MomentKind::kLobby && NowNs() - pane.ring->MomentNs(v) <= kWordNs) {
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
    return lobby >= 0 ? lobby != pane.view : pane.ring->LobbyAsk() == pane.view && NowNs() - pane.ring->LobbyAskNs() <= kWordNs;
}

bool LobbyIsHere() {
    const Pane &pane = ThisPane();
    return pane.ring == nullptr || pane.view <= 0 || !There(*pane.ring, 0);
}

bool AskLobby() {
    const Pane &pane = ThisPane();
    if (LobbyIsHere() || WindowLobby() >= 0 || pane.ring->LobbyAsk() >= 0) {
        return false;
    }
    pane.ring->AskLobby(pane.view, NowNs());
    return true;
}

int LobbyAsked() {
    const Pane &pane = ThisPane();
    const int   asks = pane.ring != nullptr && pane.view == 0 ? pane.ring->LobbyAsk() : -1;
    return asks > 0 && There(*pane.ring, asks) ? asks : -1;
}

void LobbyAnswered() {
    if (const Pane &pane = ThisPane(); pane.ring != nullptr && pane.view == 0) {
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
