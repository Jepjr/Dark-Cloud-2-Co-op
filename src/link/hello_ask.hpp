// hello_ask.hpp: the joiner's side of the Hello (s7-hello; design-principles C5). Jep, 2026-12-09.
// Before a copy joins it asks the host's Hello from an Endpoint of its own (no link is open yet), again every kAskEvery frames
// until the answer comes, and compares it with its own (session::Compare). The joiner decides; the host keeps nothing of the
// ask (its transport answers on the reader thread), so a refused joiner never leaves a host deaf. The verdict is logged, a
// refusal axis by axis in plain words, and handed to the lobby module as its reason codes (lobby::HelloRefused; its window is
// view's lobby, later). The lobby drives an ask (stage 7, later); a row drives one now (src\testhooks\hello_row.cpp).
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "coop/session/hello.hpp"
#include "coop/transport/socket.hpp"

namespace coop::link {

class HelloAsk {
public:
    static constexpr int kAskEvery = 20; // frames between asks (a lost ask or answer is asked again: UDP keeps no promise)

    // The ask's own Endpoint, opened on the first free port of `ports`; nothing, with the reason in why, when it cannot.
    static std::unique_ptr<HelloAsk> Open(transport::Address host, transport::PortRange ports, bool loopback_only, std::uint32_t nonce,
                                          std::string *why);
    // Once a frame until it gives the verdict (then once more: nothing). `mine`: this copy's own Hello (lobby::OwnHello); while it is
    // not whole yet the host is asked all the same and its answer is kept for it (answered).
    std::optional<session::Verdict> Frame(const std::optional<session::Hello> &mine);
    // The host answered; its verdict may wait for this copy's own Hello.
    bool answered() const {
        return answer_.has_value();
    }
    // The host said since the last call that it is there and its Hello is not whole yet: it is asked again as before.
    bool TakeNotYet() {
        return std::exchange(not_yet_, false);
    }
    bool                           heard() const {
        return heard_;
    }
    int  port() const;
    bool alone() const; // its Endpoint's port claimed alone (transport Endpoint::alone)
    // After a same verdict the joiner keeps the ask's Endpoint for the lobby's messages (the host knows it by this address);
    // the HelloAsk is spent after it.
    std::unique_ptr<transport::Endpoint> TakeEndpoint() {
        return std::move(endpoint_);
    }
    long asks() const {
        return asks_;
    }
    // The door's (outside_door.cpp): the ask's Endpoint, until TakeEndpoint; the host it asks; the ask on the home network too; whom
    // the answer came from (the host, or on the home network its address there), once heard.
    transport::Endpoint &endpoint() {
        return *endpoint_;
    }
    const transport::Address &host() const {
        return greeting_.host();
    }
    void SearchLan() {
        greeting_.SearchLan(*endpoint_);
    }
    const transport::Address &answered_from() const {
        return answered_from_;
    }

private:
    HelloAsk(std::unique_ptr<transport::Endpoint> endpoint, transport::Address host, std::uint32_t nonce);

    std::unique_ptr<transport::Endpoint> endpoint_;
    session::Greeting                    greeting_;
    long                                 frames_ = 0;
    long                                 asks_ = 0;
    bool                                 heard_ = false;
    bool                                 not_yet_ = false; // TakeNotYet
    std::optional<transport::Received>   answer_; // the host's, the first
    transport::Address                   answered_from_;
};

} // namespace coop::link
