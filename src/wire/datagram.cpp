// datagram.cpp: the datagram header read and written (datagram.hpp), and the count of refused messages (reader.hpp).
// Jep, 2026-12-08.
#include "coop/wire/datagram.hpp"

#include <atomic>
#include <cstdio>

#include "coop/wire/writer.hpp"
#include "coop/core/log_line.hpp"

namespace coop::wire {
namespace {

// LOCAL, lifetime: process. How many messages this copy refused: its own log's and tests' number, never read by the step.
std::atomic<long long> g_refused{0};

} // namespace

void Refused(const char *what, std::size_t size, const char *name, long long value) {
    const long long count = ++g_refused;
    if (count <= 20 || count % 1000 == 0) {
        coop::LogLine("wire: refused %s (%zu bytes): %s = %lld (%lld refused so far)\n", what, size, name, value, count);
    }
}

long long RefusedCount() {
    return g_refused.load();
}

std::optional<Datagram> Datagram::Parse(const void *data, std::size_t size) {
    Reader r("a datagram", data, size);
    r.fits(size <= kMaxDatagram, "size", static_cast<long long>(size));
    const auto magic = r.take<std::uint8_t>("magic");
    r.fits(magic == kMagic, "magic", magic);
    const auto version = r.take<std::uint8_t>("version");
    const auto kind = r.within(r.take<std::uint8_t>("kind"), 1, static_cast<int>(Kind::kCount) - 1, "kind");
    r.fits(version == VersionOf(static_cast<Kind>(kind)), "version", version);
    const auto flags = r.take<std::uint8_t>("flags");
    r.fits((flags & ~kFlagBits) == 0, "flags", flags);
    const auto from = r.within(r.take<std::uint8_t>("from"), 0, kMaxPlayers, "from");
    const auto to_bits = r.take<PlayerSet::Bits>("to");
    const std::optional<PlayerSet> to = PlayerSet::FromBits(to_bits);
    r.fits(to.has_value(), "to", to_bits);
    const std::optional<PlayerNo> sender = PlayerNo::FromNumber(from);
    r.fits(!sender || !to || !to->Has(*sender), "to names from", to_bits);
    const auto length = r.take<std::uint16_t>("length");
    const auto session = r.take<std::uint32_t>("session"); // (any number: 0 is a copy before any link)
    r.fits(length == r.left(), "length", length);
    if (!r.ok()) {
        return std::nullopt;
    }
    Datagram d; // (the bytes as they came, size of them: the length field only ever agrees with that)
    d.header_ = Header{static_cast<Kind>(kind), (flags & kRelayed) != 0, sender, to.value_or(PlayerSet()), static_cast<std::uint16_t>(size - kHeaderSize),
                       session, static_cast<std::uint8_t>(version)};
    const auto *first = static_cast<const unsigned char *>(data);
    d.bytes_.assign(first, first + size);
    return d;
}

std::optional<Datagram> Datagram::Build(Kind kind, std::optional<PlayerNo> from, PlayerSet to, const void *payload, std::size_t size) {
    if (size > kMaxPayload || (from && to.Has(*from))) {
        return std::nullopt;
    }
    Datagram d;
    d.header_ = Header{kind, false, from, to, static_cast<std::uint16_t>(size), 0, VersionOf(kind)};
    d.bytes_.resize(kHeaderSize + size);
    Writer w(d.bytes_.data(), d.bytes_.size());
    w.put(kMagic);
    w.put(VersionOf(kind));
    w.put(static_cast<std::uint8_t>(kind));
    w.put(std::uint8_t{0});
    w.put(static_cast<std::uint8_t>(from ? from->number() : 0));
    w.put(to.bits());
    w.put(d.header_.length);
    w.put(std::uint32_t{0}); // (the session: the sending Endpoint's, Stamped)
    w.bytes(payload, size);
    if (!w.ok() || w.size() != d.bytes_.size()) {
        return std::nullopt;
    }
    return d;
}

Datagram Datagram::Relayed(PlayerSet to) const {
    constexpr std::size_t kFlagsAt = 3, kToAt = 5;
    Datagram d = *this;
    d.header_.relayed = true;
    d.header_.to = to;
    d.bytes_[kFlagsAt] = static_cast<unsigned char>(d.bytes_[kFlagsAt] | kRelayed);
    Writer(d.bytes_.data() + kToAt, sizeof(PlayerSet::Bits)).put(to.bits());
    return d;
}

std::optional<Datagram> Datagram::Carried(Kind kind, PlayerSet to, const void *payload, std::size_t size) const {
    const std::optional<Datagram> word = Build(kind, header_.from, to, payload, size);
    return word ? std::optional<Datagram>(word->Under(header_.session)) : std::nullopt;
}

Datagram Datagram::Stamped(std::uint32_t session, SenderKey) const {
    return Under(session);
}

Datagram Datagram::Under(std::uint32_t session) const {
    constexpr std::size_t kSessionAt = kHeaderSize - sizeof session;
    Datagram d = *this;
    d.header_.session = session;
    Writer w(d.bytes_.data() + kSessionAt, sizeof session);
    w.put(session);
    return d;
}

std::optional<Probe> ReadProbe(const Datagram &datagram) {
    Reader r = datagram.payload("a probe");
    Probe  probe;
    probe.nonce = r.take<std::uint32_t>("nonce");
    probe.stood_ms = r.take<std::uint32_t>("stood");
    probe.loads = r.within(r.take<std::uint8_t>("loads"), 0, 1, "loads") != 0;
    probe.filler = r.take<std::uint16_t>("filler");
    r.fits(probe.filler == r.left(), "filler", probe.filler);
    for (std::size_t i = r.left(); i != 0 && r.ok(); --i) {
        const auto fill = r.take<std::uint8_t>("fill");
        r.fits(fill == kProbeFill, "fill", fill);
    }
    if (!r.done("a probe's end")) {
        return std::nullopt;
    }
    return probe;
}

void WriteProbe(Writer &w, const Probe &probe) {
    w.put(probe.nonce);
    w.put(probe.stood_ms);
    w.put(static_cast<std::uint8_t>(probe.loads ? 1 : 0));
    w.put(probe.filler);
    for (std::uint16_t i = 0; i < probe.filler; ++i) {
        w.put(kProbeFill);
    }
}

std::optional<Datagram> BuildProbe(Kind kind, std::optional<PlayerNo> from, const Probe &probe, PlayerSet to) {
    unsigned char buffer[kMaxPayload];
    Writer        w(buffer);
    WriteProbe(w, probe);
    if (!w.ok()) {
        return std::nullopt;
    }
    return Datagram::Build(kind, from, to, w.data(), w.size());
}

std::optional<HelloAsk> ReadHelloAsk(const Datagram &datagram) {
    Reader   r = datagram.payload("a hello ask");
    HelloAsk ask;
    ask.nonce = r.take<std::uint32_t>("nonce");
    ask.filler = r.take<std::uint16_t>("filler");
    r.fits(ask.filler == r.left(), "filler", ask.filler);
    for (std::size_t i = r.left(); i != 0 && r.ok(); --i) {
        const auto fill = r.take<std::uint8_t>("fill");
        r.fits(fill == kProbeFill, "fill", fill);
    }
    if (!r.done("a hello ask's end")) {
        return std::nullopt;
    }
    return ask;
}

std::optional<Datagram> BuildHelloAsk(std::uint32_t nonce) {
    unsigned char buffer[kHelloAskSize];
    Writer        w(buffer);
    w.put(nonce);
    const auto filler = static_cast<std::uint16_t>(kHelloAskSize - sizeof nonce - sizeof(std::uint16_t));
    w.put(filler);
    for (std::uint16_t i = 0; i < filler; ++i) {
        w.put(kProbeFill);
    }
    if (!w.ok()) {
        return std::nullopt;
    }
    return Datagram::Build(Kind::kHelloAsk, std::nullopt, PlayerSet(), w.data(), w.size());
}

std::optional<Datagram> BuildHelloAnswer(std::uint32_t nonce, const unsigned char *hello, std::size_t size) {
    unsigned char buffer[kHelloAskSize];
    Writer        w(buffer);
    w.put(nonce);
    w.bytes(hello, size);
    if (!w.ok()) {
        return std::nullopt;
    }
    return Datagram::Build(Kind::kHelloAnswer, std::nullopt, PlayerSet(), w.data(), w.size());
}

} // namespace coop::wire
