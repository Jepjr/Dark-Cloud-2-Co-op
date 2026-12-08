// sha256.hpp: SHA-256 (FIPS 180-4), for the Hello's digests (design-principles C5; session\hello.hpp). Jep, 2026-12-09.
// The port has none in C++ (its extractor's is Kazarov's Rust), and the system's (BCrypt) is Windows' alone: ours is game-free,
// portable, and checked against the standard's vectors in debug\build\selftest\session-selftest.cpp ("sha256").
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace coop {

using Sha256Digest = std::array<std::uint8_t, 32>;

class Sha256 {
public:
    Sha256();
    void         Add(const void *data, std::size_t size);
    Sha256Digest Done(); // the digest; the object is spent (Add after Done is a new message only after a new object)

private:
    void          Block(const std::uint8_t *block);
    std::uint32_t h_[8];
    std::uint8_t  buffer_[64];
    std::size_t   held_ = 0;
    std::uint64_t bytes_ = 0;
};

Sha256Digest Sha256Of(const void *data, std::size_t size);
// Lowercase hex, as data.json and datapacks tools write a digest.
std::string HexOf(const Sha256Digest &digest);
// From 64 hex digits (either case): false, digest untouched, for anything else.
bool FromHex(const char *text, Sha256Digest *digest);

// The scripts a game runs, as one digest: each one's name (as the game asks for it) and its text, in name order. A line's end is
// one byte whichever way the file has it (Luau reads "\r\n" as "\n", in a string too), and no file's time or folder is in it: the
// same scripts give the same digest wherever they lie. A script's compiled form (.luauc) is not: the game runs it only while it
// carries its source's hash. Reads every file (38 MB, 1,701 scripts at this pin): on a thread of its own, never the game's.
struct ScriptFile {
    std::string           name;
    std::filesystem::path file;
};
struct ScriptSet {
    Sha256Digest digest{}; // all zero for no scripts
    int          scripts = 0;
    int          unread = 0; // of them, files that could not be read, tried again too (each counts as a script of no text the others have)
    std::size_t  bytes = 0;
};
// A file another program holds (a scanner, an editor saving it) is tried again, every 100 ms, `again` times over the whole read;
// one still held after that is counted unread. Nothing: stopped.
std::optional<ScriptSet> ReadScriptSet(std::vector<ScriptFile> files, const std::stop_token &stop = {}, int again = 50);

} // namespace coop
