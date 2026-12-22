// file_reader.hpp: the one bounds-checked reader of the bytes of co-op's own files beside a save (design-principles C3; bags.cpp,
// beside_save.cpp, mod_saved.cpp): a read past the end fails and stays failed. Internal to players. Jep, 2026-12-08.
#pragma once

#include <cstddef>
#include <cstring>
#include <span>
#include <vector>

namespace coop {

class FileReader {
public:
    explicit FileReader(std::span<const unsigned char> bytes) : bytes_(bytes) {}
    bool Bytes(void *out, std::size_t size) {
        if (!ok_ || size > bytes_.size() - at_) {
            ok_ = false;
            return false;
        }
        std::memcpy(out, bytes_.data() + at_, size);
        at_ += size;
        return true;
    }
    template <class T> bool Value(T &out) {
        return Bytes(&out, sizeof out);
    }
    // The next size bytes where they lie; and all that are left (nothing past a failure).
    bool Piece(std::span<const unsigned char> &out, std::size_t size) {
        if (!ok_ || size > bytes_.size() - at_) {
            ok_ = false;
            return false;
        }
        out = bytes_.subspan(at_, size);
        at_ += size;
        return true;
    }
    std::span<const unsigned char> Rest() {
        const auto rest = bytes_.subspan(ok_ ? at_ : bytes_.size());
        at_ = bytes_.size();
        return rest;
    }
    bool Good() const {
        return ok_;
    }
    bool AtEnd() const {
        return ok_ && at_ == bytes_.size();
    }

private:
    std::span<const unsigned char> bytes_;
    std::size_t                    at_ = 0;
    bool                           ok_ = true;
};

template <class T> void Put(std::vector<unsigned char> &bytes, const T &value) {
    const auto *at = reinterpret_cast<const unsigned char *>(&value);
    bytes.insert(bytes.end(), at, at + sizeof value);
}

} // namespace coop
