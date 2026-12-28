// join_ask.cpp: the joiner's ask, driven once a frame (s7-lobby; lobby\join.hpp). Jep, 2026-12-09. While the lobby module's
// stage is asking, this copy asks that host's Hello from an Endpoint of its own (HelloAsk: again every kAskEvery frames until
// the answer), and hands the verdict back (lobby::JoinHeard). The ask's Endpoint opens on the first free port of this PC's
// game range (transport PortsOfCopy(0)), on loopback alone when the host is on this PC (127.x: a test's two copies; Windows asks
// nothing for loopback). Each verdict and a failed open are said: "link: join asked <host> from port <p>", "link: join verdict
// <host> same=<0|1> asks=<n> <VerdictText>", "link: join cannot ask <host>: <why>". Once, first: this PC's address to the
// lobby (the first address entry starts at its network, DC1's subnet start).
#include <cstdio>
#include <memory>
#include <random>
#include <string>

#include "coop/link/hello_ask.hpp"
#include "coop/link/join_ask.hpp"
#include "coop/link/outside_door.hpp"
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"

namespace coop::link {
namespace {

// LOCAL, lifetime: process. The ask's own Endpoint and the host it asks (one ask at a time).
struct JoinAskHeld {
    std::unique_ptr<HelloAsk>         ask;
    std::optional<transport::Address> host;
    bool                              failed = false; // (said once for this host)
};
JoinAskHeld g_join_ask;
// LOCAL, lifetime: process. This PC's address said to the lobby (the first address entry starts at its network: lobby JoinHere).
bool g_here_said = false;

std::uint32_t Nonce() {
    std::random_device random;
    return random();
}

} // namespace

void JoinAskFrame() {
    if (!g_here_said) { // (once: the route's interface, nothing sent: transport LocalAddress)
        g_here_said = true;
        const std::optional<transport::Address> here = transport::LocalAddress();
        lobby::JoinHere(here ? here->Text() : std::string());
    }
    const std::optional<lobby::JoinAsk> asking = lobby::JoinAsking();
    if (!asking) {
        DoorJoinClosed();
        g_join_ask = JoinAskHeld{};
        return;
    }
    const std::optional<transport::Address> host = session::ReadJoinTyped(asking->by, asking->typed);
    if (!host) {
        lobby::JoinUnread();
        g_join_ask = JoinAskHeld{};
        return;
    }
    if (!g_join_ask.host || !(*g_join_ask.host == *host)) {
        g_join_ask = JoinAskHeld{};
        g_join_ask.host = host;
    }
    if (!g_join_ask.ask) {
        if (g_join_ask.failed) {
            return;
        }
        const bool  loopback = (host->ip >> 24) == 127;
        std::string why;
        g_join_ask.ask = HelloAsk::Open(*host, transport::PortsOfCopy(0), loopback, Nonce(), &why);
        if (!g_join_ask.ask) {
            g_join_ask.failed = true;
            lobby::SessionLine("join: cannot ask " + host->LogText() + ": " + why);
            return;
        }
        DoorJoinOpened(*g_join_ask.ask, asking->by == session::JoinBy::kCode, loopback);
        lobby::SessionLine("join: asked " + host->LogText() + " from port " + std::to_string(g_join_ask.ask->port()) + ", " +
                           (g_join_ask.ask->alone() ? "claimed alone" : "shared"));
    }
    const std::optional<session::Verdict> verdict = g_join_ask.ask->Frame(lobby::OwnHello());
    lobby::JoinAsked(host->Text(), g_join_ask.ask->asks(), g_join_ask.ask->answered());
    if (g_join_ask.ask->TakeNotYet()) {
        lobby::JoinHostThere();
    }
    DoorJoinFrame(*g_join_ask.ask, verdict && verdict->same());
    if (verdict) {
        lobby::SessionLine("join: " + host->LogText() + (verdict->same() ? " answered yes" : " refused") + " after " +
                           std::to_string(g_join_ask.ask->asks()) + " asks: " + session::VerdictText(*verdict));
        lobby::JoinHeard(*verdict);
        if (verdict->same()) {
            const transport::Address at = g_join_ask.ask->answered_from(); // (the host, or on the home network its address there)
            JoinerTalkTake(g_join_ask.ask->TakeEndpoint(), at);
        }
        g_join_ask = JoinAskHeld{};
    }
}

} // namespace coop::link
