// hello_ask.cpp: the joiner's side of the Hello (hello_ask.hpp). Jep, 2026-12-09.
#include "coop/link/hello_ask.hpp"

#include <cstdio>
#include <utility>

#include "coop/lobby/lobby.hpp"
#include "coop/core/log_line.hpp"

namespace coop::link {

namespace {

// Said on the copy's log, once a verdict: the same, or each reason a line (the plain words the lobby's window will show).
void Say(const session::Verdict &verdict) {
    if (verdict.same()) {
        coop::LogLine("hello: the host's Hello is the same as this copy's: the join may go on\n");
        return;
    }
    if (!verdict.readable) {
        coop::LogLine("hello: refused %s: %s\n", session::AxisName(session::Axis::kRelease), session::VerdictText(verdict).c_str());
        return;
    }
    for (const session::Difference &difference : verdict.differences) {
        coop::LogLine("hello: refused %s: %s\n", session::AxisName(difference.axis), difference.reason.c_str());
    }
}

} // namespace

HelloAsk::HelloAsk(std::unique_ptr<transport::Endpoint> endpoint, transport::Address host, std::uint32_t nonce)
    : endpoint_(std::move(endpoint)), greeting_(host, nonce) {}

std::unique_ptr<HelloAsk> HelloAsk::Open(transport::Address host, transport::PortRange ports, bool loopback_only, std::uint32_t nonce,
                                         std::string *why) {
    transport::Options options;
    options.ports = ports;
    options.loopback_only = loopback_only;
    options.shape = transport::LinkShapeFromSwitches();
    std::unique_ptr<transport::Endpoint> endpoint = transport::Endpoint::Open(options, why);
    if (!endpoint) {
        return nullptr;
    }
    coop::LogLine("hello: asking the host at %s from port %d\n", host.LogText().c_str(), endpoint->port());
    return std::unique_ptr<HelloAsk>(new HelloAsk(std::move(endpoint), host, nonce));
}

int HelloAsk::port() const {
    return endpoint_->port();
}

bool HelloAsk::alone() const {
    return endpoint_->alone();
}

std::optional<session::Verdict> HelloAsk::Frame(const std::optional<session::Hello> &mine) {
    if (heard_) {
        return std::nullopt;
    }
    if (!answer_ && frames_++ % kAskEvery == 0) {
        greeting_.Ask(*endpoint_);
        ++asks_;
    }
    while (!answer_) {
        std::optional<transport::Received> received = endpoint_->Receive();
        if (!received) {
            return std::nullopt;
        }
        if (greeting_.Judge(*received, mine.value_or(session::Hello{}))) { // (this ask's answer, whatever it says)
            answer_ = std::move(received);
        } else if (greeting_.NotYet(*received)) {
            not_yet_ = true;
        }
    }
    if (!mine) {
        return std::nullopt;
    }
    std::optional<session::Verdict> verdict = greeting_.Judge(*answer_, *mine);
    heard_ = true;
    answered_from_ = answer_->from;
    Say(*verdict);
    lobby::HelloRefused(*verdict);
    return verdict;
}

} // namespace coop::link
