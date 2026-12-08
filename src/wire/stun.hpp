// stun.hpp: a STUN Binding request and its answer (RFC 5389): which address and port this PC's datagrams leave its router with.
// Jep, 2026-12-15. DC1's netplay_socket.cpp:846 TakeStun, through the checked reader (design-principles C3): an answer is taken
// only with this ask's twelve-byte id, which a stranger cannot know, and its first mapped address is the one read.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace coop::wire {

using StunId = std::array<unsigned char, 12>;
inline constexpr std::size_t kStunHeaderBytes = 20;

// The request's bytes: a Binding request with no attribute.
std::array<unsigned char, kStunHeaderBytes> StunRequest(const StunId &id);

// Whether these bytes are the answer to the request with this id (a Binding success, the cookie, the id): the asker's to take,
// never a copy's datagram. Anything else is no answer of ours, whoever sent it.
bool StunAnswers(const void *data, std::size_t size, const StunId &id);

// The answer's mapped address (the PC's own byte order): its XOR-MAPPED-ADDRESS, or an old server's plain MAPPED-ADDRESS. Nothing
// when it holds none, or does not fit.
struct StunMapped {
    std::uint32_t ip = 0;
    std::uint16_t port = 0;
};
std::optional<StunMapped> ReadStunAnswer(const void *data, std::size_t size, const StunId &id);

} // namespace coop::wire
