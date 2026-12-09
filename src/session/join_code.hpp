// join_code.hpp: the code a host gives its friends, and the text a joiner types for Join (s7-lobby; mockup 6 frame 04). Jep,
// 2026-12-09. DC1's NAT code in its shape (netplay_title.cpp NatCode, NatDecode): an IPv4 address and UDP port in base 30, the
// digits and the letters but B, I, L, O, S and Z (they read as 8, 1, 1, 0, 5 and 2: DC1, a friend typed 1 for I and joined a
// wrong port). 8 characters when the port is one of kCodePortSpan from transport::kFirstPort (the address times the span plus
// that), else 10 (the address's 32 bits and the port's 16); split in two by a hyphen for reading ("K3F9-Q2XY"). A typed
// look-alike refuses the code, never reads as its twin. Which address a host's code holds is link's (outside_door.cpp: the one its
// router opened by UPnP, else the one a STUN server saw, else its LAN address).
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "coop/transport/socket.hpp"

namespace coop::session {

inline constexpr int kCodePortSpan = 152; // ports an 8-character code holds, from transport::kFirstPort

// The address's code, or "" for a Steam address or a port 0.
std::string JoinCode(const transport::Address &address);
// A code back to its address (letters in either case; hyphens, spaces and other marks ignored); nothing unless 8 or 10 of
// its characters make one, none a look-alike.
std::optional<transport::Address> ReadJoinCode(std::string_view code);

// What a joiner typed on Join's name entry screen: an address ("a.b.c.d" or "a.b.c.d:port", the port transport::kFirstPort
// when it names none) for Join > IP address; a code for Join > Code.
enum class JoinBy { kAddress, kCode };
std::optional<transport::Address> ReadJoinTyped(JoinBy by, std::string_view typed);

} // namespace coop::session
