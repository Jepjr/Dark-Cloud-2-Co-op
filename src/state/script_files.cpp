// state/script_files.cpp: see script_files.hpp. Jep, 2026-12-17.
#include "coop/state/script_files.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/seam/coop_seam.hpp"
#include "coop/state/game_api.hpp"
#include "coop/state/state_heap.hpp"

namespace {

using FileName = std::filesystem::path::string_type;

// A file's whole name in one spelling: the port joins a required script's with a slash inside it.
FileName NameOf(std::filesystem::path file) {
    return file.make_preferred().native();
}

constexpr std::array<std::string_view, 2> kFolders = {"map", "lib"};

// LOCAL, lifetime: process. What the thread read, by the file's whole name; a file stays in it for the next load (a joiner's script
// machine is the group's: what it has loaded goes with it).
struct ReadScripts {
    std::mutex                                lock;
    std::unordered_map<FileName, std::string> bytecode;
    bool                                      unread = false; // ScriptsUnreadForTest
    std::filesystem::path                     folder; // the port's scripts folder, set before the reader starts
    std::jthread                              reader; // (last: the first to end, asked to and waited for, as the process ends)
};
ReadScripts g_scripts;
int         g_in_play = 0; // LOCAL, lifetime: process. ScriptsReadInPlay; the game's thread alone.

std::string Bytes(const std::filesystem::path &file) {
    // (read by its size, not through the library's stream iterators as the port does: a copy of that template in an object of ours
    // ends steplint's walk there, and 27 lines of its list then match nothing)
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    std::string   bytes(input ? static_cast<std::size_t>(input.tellg()) : 0, '\0');
    input.seekg(0);
    input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return input ? bytes : std::string();
}

void ReadAhead(const std::stop_token &stop, const std::filesystem::path &scripts) {
    const auto  began = std::chrono::steady_clock::now();
    int         files = 0;
    std::size_t bytes = 0;
    for (const std::string_view folder : kFolders) {
        std::error_code                                     error;
        std::filesystem::recursive_directory_iterator       at(scripts / folder, error);
        const std::filesystem::recursive_directory_iterator end;
        for (; !error && at != end; at.increment(error)) {
            if (stop.stop_requested()) {
                return;
            }
            const std::filesystem::path file = at->path();
            if (file.extension() != ".luau") {
                continue;
            }
            std::filesystem::path compiled = file;
            compiled += "c";
            const std::string contents = Bytes(compiled);
            if (contents.empty()) {
                continue;
            }
            const auto        valid = luau_bytecode::Bytecode(contents, Bytes(file)); // (one of another source: the port compiles it)
            if (valid) {
                ++files;
                bytes += valid->size();
                const std::lock_guard<std::mutex> held(g_scripts.lock);
                g_scripts.bytecode.emplace(NameOf(file), *valid);
            }
        }
    }
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began);
    coop::LogLine("scripts: %d of places read ahead, %d KB, in %lld ms\n", files, static_cast<int>(bytes / 1024), static_cast<long long>(took.count()));
}

// The port's scripts folder, above any of its files.
std::filesystem::path ScriptsOver(std::filesystem::path file) {
    while (file.has_relative_path() && file.filename() != "scripts") {
        file = file.parent_path();
    }
    return file;
}

} // namespace

int coop::state::ScriptsReadInPlay() {
    return g_in_play;
}

void coop::state::ScriptsUnreadForTest() {
    g_scripts.unread = true;
}

bool CoopSeamScriptRead(lua_State *lua, int cache, const std::filesystem::path &file, const std::string &key) {
    const std::filesystem::path scripts = ScriptsOver(file);
    const std::filesystem::path inside = file.lexically_relative(scripts);
    if (scripts.filename() != "scripts" || inside.empty() || std::ranges::find(kFolders, inside.begin()->string()) == kFolders.end()) {
        return false;
    }
    if (!coop::SwitchOn(coop::TestSwitch::kScriptsUnread) && !coop::state::LuaNativeAsked() && !g_scripts.reader.joinable()) {
        // (the one reader, from the first script of a place on)
        g_scripts.folder = scripts;
        g_scripts.reader = std::jthread([](const std::stop_token &stop) { ReadAhead(stop, g_scripts.folder); });
    }
    std::optional<std::string> read;
    // (the twin is asked here, at every load: its first ask above comes as the moment loads, while switches are held off, and the
    // reader is started then, so a twin asked only there turned nothing off: job 73124)
    if (!g_scripts.unread && !coop::SwitchOn(coop::TestSwitch::kScriptsUnread)) {
        const std::lock_guard<std::mutex> held(g_scripts.lock);
        if (const auto found = g_scripts.bytecode.find(NameOf(file)); found != g_scripts.bytecode.end()) {
            read = found->second;
        }
    }
    const std::string name = PathsDisplay(file);
    if (!read) {
        ++g_in_play;
        coop::LogLine("scripts: %s not read ahead: the game's thread reads it\n", name.c_str());
        return false;
    }
    // PushModuleFunction's own calls from here (luau_runtime.cpp), so the machine is left as by its load.
    if (luau_load(lua, ("@" + name).c_str(), read->data(), read->size(), 0) != 0) {
        // (bytes of another Luau beside the scripts: the port loads the same bytes next, so they leave the map and this file's
        // next load is the port's alone. The first failure is still loaded twice, ours and the port's: open, its cure is to hand
        // the port the bytes and let it do the one load, DC1's DataReadPrefetch shape)
        lua_pop(lua, 1);
        const std::lock_guard<std::mutex> held(g_scripts.lock);
        g_scripts.bytecode.erase(NameOf(file));
        return false;
    }
    lua_getref(lua, cache);
    lua_pushvalue(lua, -2);
    lua_setfield(lua, -2, key.c_str());
    lua_pop(lua, 1);
    return true;
}
