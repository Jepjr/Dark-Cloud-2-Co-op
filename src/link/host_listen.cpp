// host_listen.cpp: the host's Endpoint before the link (s7-lobby; lobby\host.hpp). Jep, 2026-12-09. While the lobby module
// wants this copy to host, an Endpoint is open on the first free port of this PC's game range (transport PortsOfCopy(0)) with
// this copy's Hello on it: its reader thread answers every joiner's ask. Ended when hosting ends. Said: "link: host listening
// <address> code <code>", "link: host cannot listen: <why>", "link: host closed answers=<n>". The lobby's messages go on
// this Endpoint too (lobby_talk.cpp HostTalkFrame), until Start opens the session's link on its port; hosting ended before
// Start, its room's closed word goes to every seated joiner first (HostTalkClose: s7-lobby-leave). Its code, and the way in for a
// friend on another network, is outside_door.cpp's, which goes on in play on the same Endpoint (link_seams.ipp).
#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/link/join_ask.hpp"
#include "coop/link/outside_door.hpp"
#include "coop/lobby/host.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/players/session_settings.hpp"
#include "coop/session/hello.hpp"
#include "coop/session/join_code.hpp"
#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/split/panes.hpp"
#include "coop/split/ring.hpp"

namespace coop::link {
namespace {

// LOCAL, lifetime: process. The host's Endpoint while hosting, and whether its open failed (said once).
struct HostHeld {
    std::unique_ptr<transport::Endpoint> endpoint;
    bool                                 failed = false;
};
HostHeld g_host_held;

// LOCAL, lifetime: process. The step settings the Hello last put on this copy's Endpoint says (it has one at a time: the host's
// before its link, then the link's).
struct HelloSaid {
    std::array<int, kSessionStepSettings> settings{};
    int                                   mods_in = 0; // frames until the mods are looked at again
    std::uint64_t                         fit = 0;     // session HelloFit of it (kept while a new one is not whole yet)
    bool                                  put = false; // false: this copy's Hello was not whole yet (its scripts still read)
};
HelloSaid g_hello_said;

std::array<int, kSessionStepSettings> StepSettingsNow() {
    std::array<int, kSessionStepSettings> now{};
    for (int i = 0; i < kSessionStepSettings; ++i) {
        now[static_cast<std::size_t>(i)] = SessionSettingNow(static_cast<SessionSetting>(i));
    }
    return now;
}

// Where a split screen's other panes join (view\title_rows.cpp): the host of the first pane's game, this PC or the one it joined,
// by the way it joined it (a code stays a code, so no pane shows an internet address); nothing when it is in none. DC1's
// NetplayLocalJoinAddress. Said as it changes.
void SplitGameAt(const std::optional<transport::Address> &host, session::JoinBy by) {
    const split::Pane &pane = split::ThisPane();
    split::Ring::Game  said, now;
    if (pane.ring == nullptr || pane.view != 0 || !pane.ring->ReadGame(said)) {
        return;
    }
    if (host) {
        now.by_code = by == session::JoinBy::kCode;
        now.typed = now.by_code ? session::JoinCode(*host) : host->Text();
    }
    if (now == said) {
        return;
    }
    pane.ring->SetGame(now);
    lobby::SessionLine(host ? "split: the other panes join " + host->LogText() + (now.by_code ? " by its code" : "") : std::string("split: no game for the other panes"));
}

} // namespace

void PutHello(transport::Endpoint &endpoint) {
    g_hello_said.settings = StepSettingsNow();
    const std::optional<session::Hello> own = lobby::OwnHello();
    g_hello_said.put = own.has_value();
    if (!own) {
        endpoint.HelloComes(); // (a joiner hears that this copy is there and asks again; HelloFrame puts the Hello once it is whole)
        return;
    }
    g_hello_said.fit = session::HelloFit(*own);
    const std::vector<unsigned char> hello = session::HelloBytes(*own);
    endpoint.SetHello(hello.data(), hello.size());
}

std::uint64_t HelloFitSaid() {
    return g_hello_said.fit;
}

void HelloFrame(transport::Endpoint &endpoint) {
    if (!g_hello_said.put) {
        PutHello(endpoint);
        return;
    }
    // CONST. A mod's settings are looked at every so many frames: MoonFactory tells of no change, and reading them all is no frame's work.
    constexpr int kModsEvery = 30;
    if (SwitchOn(TestSwitch::kHelloFilledOnce)) { // (the twin: filled at its open alone, as before)
        return;
    }
    const bool look = --g_hello_said.mods_in < 0;
    g_hello_said.mods_in = look ? kModsEvery : g_hello_said.mods_in;
    const bool mods = look && lobby::GameModsChanged();
    if (StepSettingsNow() == g_hello_said.settings && !mods) {
        return;
    }
    PutHello(endpoint);
    coop::LogLine("link: a %s setting changed: this copy's Hello says the ones in force now\n", mods ? "mod's" : "step");
}

void HostListenFrame() {
    if (lobby::TakeMultiplayerOpened()) {
        lobby::HelloReadAhead();
    }
    if (!lobby::HostWanted()) {
        if (!LobbyBegun()) { // (after Start the door is the session's, DoorPlayFrame, until that ends)
            DoorHostClosed();
            // (a joiner's: the game it joined, once it sits there, so its own seat is taken first; session's end: none)
            SplitGameAt(SwitchOn(TestSwitch::kSplitHostedOnly) ? std::nullopt : JoinedHost(), lobby::Join().by);
        }
        if (g_host_held.endpoint) { // (hosting ended before Start: every seated joiner told the room closed, then the Endpoint closes)
            HostTalkClose(*g_host_held.endpoint);
            coop::LogLine("link: host closed answers=%lld\n", g_host_held.endpoint->counts().hello_answers);
        }
        g_host_held = HostHeld{};
        return;
    }
    if (g_host_held.endpoint) {
        DoorHostFrame(*g_host_held.endpoint);
        HelloFrame(*g_host_held.endpoint);
        g_host_held.endpoint = HostTalkFrame(std::move(g_host_held.endpoint));
        if (!g_host_held.endpoint) { // Start: the link opened on its port
            lobby::HostEnd();
        }
        return;
    }
    if (g_host_held.failed) {
        return;
    }
    transport::Options options;
    options.ports = transport::PortsOfCopy(0);
    options.loopback_only = lobby::HostLoopback();
    std::string why;
    g_host_held.endpoint = transport::Endpoint::Open(options, &why);
    if (!g_host_held.endpoint) {
        g_host_held.failed = true;
        lobby::HostFailed(why);
        lobby::SessionLine("hosting: cannot listen: " + why);
        return;
    }
    PutHello(*g_host_held.endpoint);
    transport::Address at;
    if (!options.loopback_only) {
        if (const std::optional<transport::Address> local = transport::LocalAddress()) {
            at = *local;
        }
    }
    if (at.ip == 0) {
        at.ip = 0x7F000001u;
    }
    at.port = static_cast<std::uint16_t>(g_host_held.endpoint->port());
    SplitGameAt(transport::Address{.ip = 0x7F000001u, .port = at.port}, session::JoinBy::kAddress);
    lobby::HostListening(at.port); // (before the internet's address is known)
    DoorHostOpened(*g_host_held.endpoint, at, options.loopback_only);
    lobby::SessionLine("hosting at " + at.LogText() + ", code " + (at.home() ? session::JoinCode(at) : std::string("-")) + ", its port " +
                       (g_host_held.endpoint->alone() ? "claimed alone" : "shared"));
}

} // namespace coop::link
