// host.cpp: this copy as a host before the link (host.hpp). Jep, 2026-12-09.
#include "coop/lobby/host.hpp"

#include <utility>

#include "coop/lobby/steam.hpp"

namespace coop::lobby {
namespace {

// LOCAL, lifetime: process. Where this copy's hosting stands, a test's loopback choice.
struct Hosting {
    HostNow now;
    int     port = 0; // the last one listened on
    bool    loopback = false;
    bool    multiplayer_opened = false; // the title's Multiplayer page, not yet taken
};
Hosting g_host;

} // namespace

void MultiplayerOpened() {
    g_host.multiplayer_opened = true;
}

bool TakeMultiplayerOpened() {
    return std::exchange(g_host.multiplayer_opened, false);
}

void HostStart(bool new_game) {
    g_host.now = HostNow{};
    g_host.now.wanted = true;
    g_host.now.new_game = new_game;
    SteamHostStarts();
}

void HostEnd() {
    g_host.now = HostNow{};
}

const HostNow &Host() {
    return g_host.now;
}

bool HostWanted() {
    return g_host.now.wanted;
}

bool HostLoopback() {
    return g_host.loopback;
}

void HostOpened(const std::string &at, const std::string &code) {
    g_host.now.at = at;
    g_host.now.code = code;
    g_host.now.why_not.clear();
}

void HostListening(int port) {
    g_host.now.port = g_host.port = port;
}

int HostPort() {
    return g_host.port;
}

void HostFailed(const std::string &why) {
    g_host.now.why_not = why;
    g_host.now.words = "Nobody can join: no network port opens here.\nClose other copies of the game or restart\nthis PC, then host again.";
}

void SetHostLoopbackChoice(bool loopback) {
    g_host.loopback = loopback;
}

} // namespace coop::lobby
