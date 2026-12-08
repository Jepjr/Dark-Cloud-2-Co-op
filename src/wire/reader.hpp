// reader.hpp: the one checked reader (design-principles C3). Jep, 2026-12-08. What came from another copy (a datagram, a
// blob's parts) is read through this and nothing else. Every take is checked against the bytes left, every count, index and
// player number against what it must fit in. The first that does not fit refuses the whole message: one counted log line,
// ok() false, and every take after it gives zeros, so a reader needs one ok() before it changes anything, not a test beside
// each read. Nothing here touches game state, and it may be used on any thread. Values lie as an x86-64 copy wrote them.
// DC1's wire_reader.hpp (reuse.md: take); its faults R2 rows 1 and 5 are what it fixes. netlint.py refuses a raw copy or cast
// of wire bytes anywhere else in wire, transport and session.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace coop::wire {

static_assert(std::endian::native == std::endian::little, "the wire holds values as a little-endian copy wrote them");

// A refused message: counted, and said in the log (the first few, then one in a thousand: a sender cannot fill the log).
void      Refused(const char *what, std::size_t size, const char *name, long long value);
long long RefusedCount();
// The twin of the value rules (TestSwitch::kWireUnchecked): a count, index or number is taken as it came. The bytes left are
// checked all the same: the twin never reads past the message.
bool Unchecked();

class Reader {
public:
    Reader(const char *what, const void *data, std::size_t size) : what_(what), data_(static_cast<const unsigned char *>(data)), size_(size) {}

    bool ok() const {
        return ok_;
    }
    std::size_t left() const {
        return ok_ ? size_ - at_ : 0;
    }
    std::size_t at() const {
        return at_;
    }

    // Whether the next byte is this mark (nothing is taken).
    bool next_is(std::uint8_t mark) const {
        return ok_ && at_ < size_ && data_[at_] == mark;
    }

    // The next value, as it lies in the message (zeros once refused).
    template <typename T> T take(const char *name) {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>, "a value, never an address");
        T value{};
        if (const unsigned char *from = bytes(sizeof value, name); from != nullptr) {
            std::memcpy(&value, from, sizeof value);
        }
        return value;
    }

    // The next n bytes, inside the message (nullptr once refused, or when fewer are left).
    const unsigned char *bytes(std::size_t n, const char *name) {
        if (ok_ && n > size_ - at_) {
            ok_ = false;
            Refused(what_, size_, name, static_cast<long long>(n));
        }
        if (!ok_) {
            return nullptr;
        }
        const unsigned char *from = data_ + at_;
        at_ += n;
        return from;
    }

    // A value that must lie in [low, high]: given back, or low with the message refused.
    template <typename T> T within(T value, std::int64_t low, std::int64_t high, const char *name) {
        const auto v = static_cast<std::int64_t>(value);
        return fits(v >= low && v <= high, name, static_cast<long long>(v)) ? value : static_cast<T>(low);
    }
    template <typename T> T index(T value, std::size_t count, const char *name) {
        return within(value, 0, static_cast<std::int64_t>(count) - 1, name);
    }

    // Any rule of the message's own: refused unless it holds.
    bool fits(bool holds, const char *name, long long value) {
        if (ok_ && !holds && !Unchecked()) {
            ok_ = false;
            Refused(what_, size_, name, value);
        }
        return ok_;
    }

    // The message read to its end and nothing refused: a longer message than its kind is as wrong as a shorter one.
    bool done(const char *name) {
        return fits(at_ == size_, name, static_cast<long long>(size_ - at_));
    }

private:
    const char          *what_;
    const unsigned char *data_;
    std::size_t          size_;
    std::size_t          at_ = 0;
    bool                 ok_ = true;
};

} // namespace coop::wire
