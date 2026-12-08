// stun.cpp: a STUN request made and its answer read (stun.hpp). Jep, 2026-12-15.
#include "coop/wire/stun.hpp"

#include <algorithm>

#include "coop/wire/reader.hpp"

namespace coop::wire {
namespace {

constexpr std::uint32_t kCookie = 0x2112A442;
constexpr std::uint16_t kAnswer = 0x0101;
constexpr std::uint16_t kMapped = 0x0001, kXorMapped = 0x0020; // attributes
constexpr std::uint8_t  kIPv4 = 0x01;

// STUN's numbers lie high byte first.
std::uint16_t Take16(Reader &r, const char *name) {
    const std::uint8_t high = r.take<std::uint8_t>(name);
    return static_cast<std::uint16_t>((high << 8) | r.take<std::uint8_t>(name));
}
std::uint32_t Take32(Reader &r, const char *name) {
    const std::uint32_t high = Take16(r, name);
    return (high << 16) | Take16(r, name);
}

} // namespace

std::array<unsigned char, kStunHeaderBytes> StunRequest(const StunId &id) {
    std::array<unsigned char, kStunHeaderBytes> request{0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42};
    std::copy(id.begin(), id.end(), request.begin() + 8);
    return request;
}

// (looked at before the reader: what is no answer of ours is the link's to read and refuse, not a refused message of STUN's)
bool StunAnswers(const void *data, std::size_t size, const StunId &id) {
    if (data == nullptr || size < kStunHeaderBytes) {
        return false;
    }
    const std::array<unsigned char, kStunHeaderBytes> request = StunRequest(id);
    const unsigned char                              *bytes = static_cast<const unsigned char *>(data);
    return bytes[0] == (kAnswer >> 8) && bytes[1] == (kAnswer & 0xFF) && std::equal(request.begin() + 4, request.end(), bytes + 4);
}

std::optional<StunMapped> ReadStunAnswer(const void *data, std::size_t size, const StunId &id) {
    if (!StunAnswers(data, size, id)) {
        return std::nullopt;
    }
    Reader r("a STUN answer", data, size);
    Take16(r, "type");
    const std::size_t length = Take16(r, "length");
    r.bytes(kStunHeaderBytes - 4, "cookie and id");
    r.fits(length <= r.left(), "length", static_cast<long long>(length));
    const std::size_t end = r.at() + std::min(length, r.left());
    while (r.ok() && r.at() + 4 <= end) {
        const std::uint16_t type = Take16(r, "attribute");
        const std::size_t   bytes = Take16(r, "attribute length");
        r.fits(bytes <= end - r.at(), "attribute length", static_cast<long long>(bytes));
        if ((type == kXorMapped || type == kMapped) && bytes >= 8) {
            r.take<std::uint8_t>("reserved");
            if (r.take<std::uint8_t>("family") == kIPv4) {
                const std::uint32_t mask = type == kXorMapped ? kCookie : 0;
                StunMapped          mapped;
                mapped.port = static_cast<std::uint16_t>(Take16(r, "port") ^ (mask >> 16));
                mapped.ip = Take32(r, "address") ^ mask;
                r.fits(mapped.port != 0, "port", mapped.port);
                r.fits(mapped.ip != 0, "address", mapped.ip);
                return r.ok() && mapped.ip != 0 && mapped.port != 0 ? std::optional<StunMapped>(mapped) : std::nullopt;
            }
            r.bytes(((bytes + 3) & ~std::size_t{3}) - 2, "another family's address");
        } else {
            r.bytes((bytes + 3) & ~std::size_t{3}, "attribute's bytes");
        }
    }
    return std::nullopt;
}

} // namespace coop::wire
