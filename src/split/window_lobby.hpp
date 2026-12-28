// window_lobby.hpp: the lobby in play is the window's (coop-split-join-in-play). Jep, 2026-12-28. DC1's coop_split_owner.ipp SplitLobbyAsk,
// SplitHeldByLobby, SplitLobbyForward and SplitLobbyTakeForwarded (DCO-308, DCO-373, DCO-625): it is the first pane's, whichever pane's player opens
// it, across the window (moment.hpp kLobby); every other player there is held as in a menu, and their presses are that lobby's. No game in it.
#pragma once

#include <cstdint>

namespace coop::split {

// The view whose lobby is across this copy's window, by its word (one that hangs holds nobody), -1 none.
int  WindowLobby();
// This copy's player is under it: another view's lobby is across, or this copy asked for it and it is on its way. Never one whose game does not play yet.
bool HeldByLobby();

// The first pane is this copy's (or there is no split window): the lobby opens here; else it is asked for there (false: nobody to ask).
bool LobbyIsHere();
bool AskLobby();
// The first pane's copy: another view asks (-1 none), and its answer: the lobby is up, or cannot be now.
int  LobbyAsked();
void LobbyAnswered();

// A held player's new presses (kInput bits) on their way to the lobby, and the lobby's take of them all, once.
void          ForwardToLobby(std::uint32_t pressed);
std::uint32_t TakeForwarded();

} // namespace coop::split
