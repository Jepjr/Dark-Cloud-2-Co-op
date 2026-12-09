// join_code.cpp: the host's code and the joiner's typed text (join_code.hpp). Jep, 2026-12-09.
#include "coop/session/join_code.hpp"

#include <cstdint>
#include <cstring>

namespace coop::session {
namespace {

// CONST. The code's thirty characters, in their order (DC1's kNatDigits).
constexpr char     kDigits[] = "0123456789ACDEFGHJKMNPQRTUVWXY";
constexpr unsigned kBase = sizeof kDigits - 1;
static_assert(kBase == 30, "the code lengths are worked out for base 30");

bool InShortSpan(int port) {
    return port >= transport::kFirstPort && port - transport::kFirstPort < kCodePortSpan;
}

} // namespace

std::string JoinCode(const transport::Address &address) {
    if (address.is_steam() || address.port == 0) {
        return "";
    }
    const unsigned long long ip = address.ip;
    const bool               short_code = InShortSpan(address.port);
    unsigned long long       value = short_code ? ip * kCodePortSpan + static_cast<unsigned>(address.port - transport::kFirstPort)
                                                : (ip << 16) | address.port;
    const int                length = short_code ? 8 : 10;
    std::string              text(static_cast<std::size_t>(length), '0');
    for (int i = length - 1; i >= 0; --i) {
        text[static_cast<std::size_t>(i)] = kDigits[value % kBase];
        value /= kBase;
    }
    return text.substr(0, static_cast<std::size_t>(length / 2)) + "-" + text.substr(static_cast<std::size_t>(length / 2));
}

std::optional<transport::Address> ReadJoinCode(std::string_view code) {
    unsigned long long value = 0;
    int                length = 0;
    for (const char c : code) {
        const char upper = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        if (!(upper >= '0' && upper <= '9') && !(upper >= 'A' && upper <= 'Z')) {
            continue;
        }
        const char *at = std::strchr(kDigits, upper);
        if (at == nullptr) {
            return std::nullopt; // a look-alike (B, I, L, O, S, Z): refused, never read as its twin
        }
        if (length < 10) {
            value = value * kBase + static_cast<unsigned long long>(at - kDigits);
        }
        ++length;
    }
    if (length != 8 && length != 10) {
        return std::nullopt;
    }
    const unsigned long long ip = length == 8 ? value / kCodePortSpan : value >> 16;
    const unsigned long long port = length == 8 ? transport::kFirstPort + value % kCodePortSpan : value & 0xFFFFu;
    if (ip == 0 || ip > 0xFFFFFFFFull || port == 0 || port > 0xFFFFu) {
        return std::nullopt;
    }
    transport::Address address;
    address.ip = static_cast<std::uint32_t>(ip);
    address.port = static_cast<std::uint16_t>(port);
    return address;
}

std::optional<transport::Address> ReadJoinTyped(JoinBy by, std::string_view typed) {
    if (by == JoinBy::kCode) {
        return ReadJoinCode(typed);
    }
    const std::string text(typed);
    return transport::Address::Parse(text.c_str(), transport::kFirstPort);
}

} // namespace coop::session
