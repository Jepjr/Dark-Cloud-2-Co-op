// sha256.cpp: SHA-256 (sha256.hpp; FIPS 180-4 section 6.2). Jep, 2026-12-09.
#include "coop/core/sha256.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <thread>

namespace coop {
namespace {

constexpr std::uint32_t kRound[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

constexpr std::uint32_t Rotr(std::uint32_t x, int n) {
    return (x >> n) | (x << (32 - n));
}

} // namespace

Sha256::Sha256() : h_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}, buffer_{} {}

void Sha256::Block(const std::uint8_t *block) {
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = static_cast<std::uint32_t>(block[i * 4]) << 24 | static_cast<std::uint32_t>(block[i * 4 + 1]) << 16 |
               static_cast<std::uint32_t>(block[i * 4 + 2]) << 8 | block[i * 4 + 3];
    }
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t t1 = h + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + kRound[i] + w[i];
        const std::uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    h_[0] += a;
    h_[1] += b;
    h_[2] += c;
    h_[3] += d;
    h_[4] += e;
    h_[5] += f;
    h_[6] += g;
    h_[7] += h;
}

void Sha256::Add(const void *data, std::size_t size) {
    const auto *at = static_cast<const std::uint8_t *>(data);
    bytes_ += size;
    while (size != 0) {
        const std::size_t take = size < 64 - held_ ? size : 64 - held_;
        std::memcpy(buffer_ + held_, at, take);
        held_ += take;
        at += take;
        size -= take;
        if (held_ == 64) {
            Block(buffer_);
            held_ = 0;
        }
    }
}

Sha256Digest Sha256::Done() {
    const std::uint64_t bits = bytes_ * 8;
    const std::uint8_t  one = 0x80, zero = 0;
    Add(&one, 1);
    while (held_ != 56) {
        Add(&zero, 1);
    }
    std::uint8_t length[8];
    for (int i = 0; i < 8; ++i) {
        length[i] = static_cast<std::uint8_t>(bits >> (56 - 8 * i));
    }
    Add(length, 8);
    Sha256Digest digest{};
    for (int i = 0; i < 8; ++i) {
        for (int j = 0; j < 4; ++j) {
            digest[i * 4 + j] = static_cast<std::uint8_t>(h_[i] >> (24 - 8 * j));
        }
    }
    return digest;
}

Sha256Digest Sha256Of(const void *data, std::size_t size) {
    Sha256 sha;
    sha.Add(data, size);
    return sha.Done();
}

std::string HexOf(const Sha256Digest &digest) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string text;
    for (std::uint8_t byte : digest) {
        text += kDigits[byte >> 4];
        text += kDigits[byte & 15];
    }
    return text;
}

bool FromHex(const char *text, Sha256Digest *digest) {
    const auto value = [](char c) {
        return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    };
    if (text == nullptr || std::strlen(text) != 64) {
        return false;
    }
    Sha256Digest read{};
    for (int i = 0; i < 32; ++i) {
        const int high = value(text[i * 2]), low = value(text[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        read[i] = static_cast<std::uint8_t>(high << 4 | low);
    }
    *digest = read;
    return true;
}

namespace {

std::optional<std::string> WholeFile(const std::filesystem::path &file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    std::string   text(in ? static_cast<std::size_t>(in.tellg()) : 0, '\0');
    in.seekg(0);
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    return in ? std::optional<std::string>(std::move(text)) : std::nullopt;
}

} // namespace

std::optional<ScriptSet> ReadScriptSet(std::vector<ScriptFile> files, const std::stop_token &stop, int again) {
    std::sort(files.begin(), files.end(), [](const ScriptFile &a, const ScriptFile &b) { return a.name < b.name; });
    ScriptSet set;
    Sha256    all;
    for (const ScriptFile &script : files) {
        if (stop.stop_requested()) {
            return std::nullopt;
        }
        std::optional<std::string> whole = WholeFile(script.file);
        for (; !whole && again > 0 && !stop.stop_requested(); --again) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            whole = WholeFile(script.file);
        }
        const bool  read = whole.has_value();
        std::string text = std::move(whole).value_or(std::string());
        ++set.scripts;
        set.unread += read ? 0 : 1;
        set.bytes += text.size();
        std::size_t kept = 0;
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] != '\r' || i + 1 == text.size() || text[i + 1] != '\n') {
                text[kept++] = text[i];
            }
        }
        const Sha256Digest digest = read ? Sha256Of(text.data(), kept) : Sha256Digest{};
        all.Add(script.name.data(), script.name.size() + 1); // (with its terminating zero: one name never runs into the next)
        all.Add(digest.data(), digest.size());
    }
    set.digest = files.empty() ? Sha256Digest{} : all.Done();
    return set;
}

} // namespace coop
