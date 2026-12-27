// clock.hpp: the one clock the transport and the session read and sleep by (harness-selftest-clock, 12-15; DCO2-NEW-coop-harness-
// selftest-clock). Jep, 2026-12-15.
// A copy's Endpoint takes a Clock in its Options (the real one when none is given); every module above it (session's lockstep,
// control channel, offers, link watch) reads its Endpoint's, so a test hands every copy of a case the one clock. The real clock
// is the system's steady clock and sleep_for. A test's clock (debug\build\selftest\emulated_clock.hpp) counts its own
// milliseconds and moves them on only when every thread that reads it is asleep on it: the load a PC is under then moves no
// result, and a Windows timer tick (15.6 ms where nothing asks for 1) turns no 5 ms sleep into 15 ms (12-15: the held case's
// 20 s watch ran out on the test PC, frames 20 ms each against 6 ms on the dev PC).
// A thread that reads an emulated clock counts on it from Enter() to Leave(): a thread another thread starts is entered by the
// one that starts it (before the start), and leaves as it ends; one that ends another waits for it in JoinOnClock, below, and
// never leaves the clock for it. All of it is nothing on the real clock.
// Header only: core adds no .cpp to any module's closure.
#pragma once

#include <atomic>
#include <chrono>
#include <compare>
#include <cstdint>
#include <thread>

#include "coop/core/switches.hpp"

namespace coop {

// Where a UDP reader listens, or a datagram goes: the address and the port, never the port alone (12-20: two sockets of one PC had one port on
// two addresses of its own, and a test's clock waited for ever for a datagram sent to the other). `ip` 0: a reader on every address.
struct UdpPlace {
    std::uint32_t ip = 0;
    int           port = 0;
    auto          operator<=>(const UdpPlace &) const = default;
};

class Clock {
public:
    virtual ~Clock() = default;
    virtual long long NowMs() const = 0;           // milliseconds on a steady clock (only differences mean anything)
    virtual void      SleepMs(long long ms) const = 0;
    virtual bool      Emulated() const { return false; }
    virtual void      Enter() const {} // this thread reads the clock from now on, and is not asleep on it
    virtual void      Leave() const {} // it does not
    // A datagram goes by loopback to `to`, or the reader at `at` takes one: an emulated clock does not move on while a datagram
    // is on its way to a reader that is listening (the system's loopback is not instant under load: 12-15, the test PC beside 24 busy loops).
    // `Listening(at, false)`: nothing reads there now (a frozen copy, a closed one); what was on its way to it is forgotten.
    virtual void      Sent(const UdpPlace & /*to*/) const {}
    virtual void      Taken(const UdpPlace & /*at*/) const {}
    virtual void      Listening(const UdpPlace & /*at*/, bool /*on*/) const {}
    // A reader's idle wait for `ms`: SleepMs, but a datagram on its way to its place ends it at once (the reader then takes it).
    virtual void      IdleMs(long long ms, const UdpPlace & /*at*/) const { SleepMs(ms); }
};

class RealClock final : public Clock {
public:
    constexpr RealClock() = default;
    long long NowMs() const override {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    void SleepMs(long long ms) const override { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
};
// CONST: the system's clock, no state, built before main (every Endpoint without a clock of its own reads it).
inline constexpr RealClock kRealClock{};

// Ends `ending`, a thread that counts on the clock and sets `over` as the last thing before it leaves it. On a test's clock this
// thread stays on it: it sleeps there until `ending` is over, and then holds the time still while the system ends the thread. Off
// it for the join (as before 12-26), any third thread asleep on the clock drove it on alone for as long as the system took: on a
// busy PC 25 s and more of a case that was over (DCO2-NEW-coop-s7-held-slower). On the real clock this is the join, nothing else.
inline void JoinOnClock(const Clock &clock, std::thread &ending, const std::atomic<bool> &over) {
    if (clock.Emulated()) {
        if (SwitchOn(TestSwitch::kClockLeftAtJoin)) {
            clock.Leave();
            ending.join();
            clock.Enter();
            return;
        }
        while (!over) {
            clock.SleepMs(1);
        }
    }
    ending.join();
}

} // namespace coop
