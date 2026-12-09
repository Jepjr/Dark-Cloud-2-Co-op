// profiles.cpp: the host's profiles in its save folder (profiles.hpp; DC1 coop_lobby_profiles.ipp ReadProfiles, WriteProfiles,
// SameName, ProfileNamed). Jep, 2026-12-14.
#include "coop/lobby/profiles.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <condition_variable>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>

#include "coop/core/switches.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/lobby/lobby.hpp"

namespace coop::lobby {
namespace {

struct Profile {
    std::string name;
    int         last = -1; // the hero last played
};

// LOCAL, lifetime: process. The host's profiles as last read or written (ProfilesRead reads the file again at each Host).
std::vector<Profile> g_profiles;
// LOCAL, lifetime: process (each ProfilesRead sets it). The file is there and could not be read: it is kept as it is, never
// written over with this session's names alone.
bool g_unread = false;
// LOCAL, lifetime: process. The profiles file's writer (s8-drop-in: a friend seated in a game under way wrote it on the host's game
// thread, 38 ms of a 72 ms frame on the test PC): the newest text to write, taken by its own thread; a read waits for it first.
struct ProfilesWriter {
    std::mutex                 lock;
    std::condition_variable_any changed;
    std::optional<std::string> text;          // to be written (the newest only: an older one is no longer the profiles)
    bool                       writing = false;
    std::jthread               thread;        // (last: the first to end, asked to and waited for, as the process ends)
};
ProfilesWriter g_writer;

constexpr std::uintmax_t kFileMost = 1u << 16; // sixteen short lines: anything larger is not ours

std::filesystem::path ProfilesPath() {
    return (PathsSaveRoot() / ".." / "coop_profiles.json").lexically_normal();
}

// A name's bytes as the file's text: the game's name entry gives single bytes, a PAL name's letters at 0x80 and over
// (nameregi.cpp), which are no UTF-8 and which the JSON writer refuses; each byte is written as the code point of its value
// (0x00-0xFF), so every name a room may hold is kept as it was typed and reads back the same.
std::string FileText(const std::string &name) {
    std::string text;
    for (const char c : name) {
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x80) {
            text += c;
        } else {
            text += static_cast<char>(0xC0 | (b >> 6));
            text += static_cast<char>(0x80 | (b & 0x3F));
        }
    }
    return text;
}

// The file's text back as a name's bytes: nothing for a code point over 0xFF (not one FileText wrote).
std::optional<std::string> NameBytes(const std::string &text) {
    std::string name;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto b = static_cast<unsigned char>(text[i]);
        if (b < 0x80) {
            name += text[i];
        } else if ((b & 0xFE) == 0xC2 && i + 1 < text.size() && (static_cast<unsigned char>(text[i + 1]) & 0xC0) == 0x80) {
            name += static_cast<char>(((b & 0x03) << 6) | (static_cast<unsigned char>(text[++i]) & 0x3F));
        } else {
            return std::nullopt;
        }
    }
    return name;
}

void WriteProfiles() {
    if (g_unread) {
        SessionLine("coop_profiles.json could not be read: kept as it is, this session's profiles not written");
        return;
    }
    nlohmann::json root;
    root["profiles"] = nlohmann::json::array();
    for (const Profile &profile : g_profiles) {
        root["profiles"].push_back({{"name", FileText(profile.name)}, {"last", profile.last}});
    }
    std::unique_lock<std::mutex> held(g_writer.lock);
    g_writer.text = root.dump(2) + "\n";
    if (!g_writer.thread.joinable()) {
        g_writer.thread = std::jthread([](const std::stop_token &stop) {
            std::unique_lock<std::mutex> hold(g_writer.lock);
            while (!stop.stop_requested() || g_writer.text) {
                if (!g_writer.text) {
                    g_writer.changed.wait(hold, stop, [] { return g_writer.text.has_value(); });
                    continue;
                }
                const std::string text = *std::exchange(g_writer.text, std::nullopt);
                g_writer.writing = true;
                hold.unlock();
                const auto began = std::chrono::steady_clock::now();
                const bool written = FilesWrite(ProfilesPath(), text.data(), text.size(), true) == FilesResult::kWritten;
                const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
                SessionLine(written ? "the profiles written, on a thread of their own, in " + std::to_string(ms) + " ms" : "the profiles were not written");
                hold.lock();
                g_writer.writing = false;
                g_writer.changed.notify_all();
            }
        });
    }
    g_writer.changed.notify_all();
}

// Every write asked for is done (a read after it reads what it wrote).
void WritesDone() {
    std::unique_lock<std::mutex> held(g_writer.lock);
    g_writer.changed.wait(held, [] { return !g_writer.text && !g_writer.writing; });
}

Profile *Named(const std::string &name) {
    for (Profile &profile : g_profiles) {
        if (SameProfile(profile.name, name)) {
            return &profile;
        }
    }
    return nullptr;
}

} // namespace

std::vector<std::string> ProfilesRead() {
    WritesDone();
    g_profiles.clear();
    g_unread = false;
    std::error_code      error;
    const auto           path = ProfilesPath();
    const bool           there = std::filesystem::exists(path, error) || error; // (not known: as one there, unread)
    const std::uintmax_t size = there ? std::filesystem::file_size(path, error) : 0;
    if (!SwitchOn(TestSwitch::kLobbyProfilesUnread) && there) {
        std::string          text(static_cast<std::size_t>(!error && size <= kFileMost ? size : 0), ' ');
        const nlohmann::json root = !error && size > 0 && size <= kFileMost && FilesRead(path, text.data(), text.size()) == text.size()
                                        ? nlohmann::json::parse(text, nullptr, false)
                                        : nlohmann::json();
        const auto list = root.is_object() ? root.find("profiles") : root.end();
        if (list != root.end() && list->is_array()) {
            for (const nlohmann::json &item : *list) {
                const auto                       name = item.is_object() ? item.find("name") : item.end();
                const auto                       last = item.is_object() ? item.find("last") : item.end();
                const std::optional<std::string> bytes = name != item.end() && name->is_string() ? NameBytes(name->get<std::string>()) : std::nullopt;
                if (!bytes || !session::NameFits(*bytes) || Named(*bytes) != nullptr || g_profiles.size() >= session::kLobbyProfilesMost) {
                    continue; // (not a name a room may list, or one already read)
                }
                g_profiles.push_back({*bytes, last != item.end() && last->is_number_integer() ? last->get<int>() : -1});
            }
        } else if (error || size > 0) { // (an empty file: no profiles yet)
            g_unread = true;
            SessionLine("coop_profiles.json could not be read as a profiles file; no profiles listed, the file kept as it is");
        }
    }
    std::vector<std::string> names;
    for (const Profile &profile : g_profiles) {
        names.push_back(profile.name);
    }
    SessionLine("profiles read: " + std::to_string(names.size()));
    return names;
}

bool SameProfile(const std::string &a, const std::string &b) {
    if (SwitchOn(TestSwitch::kLobbyProfileShared)) {
        return a == b; // (the twin: names match exactly, as before)
    }
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::toupper(static_cast<unsigned char>(x)) == std::toupper(static_cast<unsigned char>(y));
           });
}

std::string ProfileSpelling(const std::string &name) {
    const Profile *profile = Named(name);
    return profile != nullptr ? profile->name : name;
}

void ProfileMade(const std::string &name) {
    if (Named(name) != nullptr || !session::NameFits(name)) {
        return;
    }
    if (g_profiles.size() >= session::kLobbyProfilesMost) { // (a room lists this many at most: the wire's bound)
        SessionLine("profile " + name + " not kept: the profiles are full (" + std::to_string(g_profiles.size()) + ")");
        return;
    }
    g_profiles.push_back({name, -1});
    WriteProfiles();
    SessionLine("profile " + name + " made");
}

void ProfilesPlayed(const std::array<session::LobbySeat, kMaxPlayers> &seats) {
    for (const session::LobbySeat &seat : seats) {
        if (Profile *profile = seat.state == session::SeatState::kReady ? Named(seat.name) : nullptr) {
            profile->last = seat.hero;
        }
    }
    WriteProfiles();
}

} // namespace coop::lobby
