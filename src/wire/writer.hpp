// writer.hpp: the one writer of wire bytes, the reader's mirror (design-principles C1: a message is whole or not at all).
// Jep, 2026-12-08. It fills a buffer the caller sized; the first value that does not fit refuses the whole message (ok() false,
// nothing more written), so a sender tests ok() once and never sends a cut message.
#pragma once

#include <cstddef>
#include <cstring>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace coop::wire {

class Writer {
public:
    Writer(unsigned char *data, std::size_t room) : data_(data), room_(room) {}
    template <std::size_t N> explicit Writer(unsigned char (&buffer)[N]) : Writer(buffer, N) {}

    bool ok() const {
        return ok_;
    }
    std::size_t size() const {
        return ok_ ? at_ : 0;
    }
    const unsigned char *data() const {
        return data_;
    }

    template <typename T> void put(const T &value) {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>, "a value, never an address");
        bytes(&value, sizeof value);
    }
    void bytes(const void *from, std::size_t n) {
        if (!ok_ || n > room_ - at_) {
            ok_ = false;
            return;
        }
        if (n != 0) {
            std::memcpy(data_ + at_, from, n);
        }
        at_ += n;
    }

private:
    unsigned char *data_;
    std::size_t    room_;
    std::size_t    at_ = 0;
    bool           ok_ = true;
};

// The same for a block with no bound of its own (what goes beside a state): it grows by what is written, so nothing is left out for a
// room summed up wrong.
class Growing {
public:
    template <typename T> void put(const T &value) {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>, "a value, never an address");
        bytes(&value, sizeof value);
    }
    void bytes(const void *from, std::size_t n) {
        const auto *const first = static_cast<const unsigned char *>(from);
        if (n != 0) {
            bytes_.insert(bytes_.end(), first, first + n);
        }
    }
    // A part of any length, its length before it.
    void sized(const std::vector<unsigned char> &part) {
        put(static_cast<std::uint32_t>(part.size()));
        bytes(part.data(), part.size());
    }
    std::vector<unsigned char> Taken() {
        return std::exchange(bytes_, {});
    }

private:
    std::vector<unsigned char> bytes_;
};

} // namespace coop::wire
