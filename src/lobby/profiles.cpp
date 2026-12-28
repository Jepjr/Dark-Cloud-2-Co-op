// profiles.cpp: the host's profiles in its save folder (profiles.hpp; DC1 coop_lobby_profiles.ipp ReadProfiles, WriteProfiles,
// SameName, ProfileNamed). Jep, 2026-12-14.
#include "coop/lobby/profiles.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <system_error>

#include "coop/core/switches.hpp"
#include "coop/lobby/game_api.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/small_files.hpp"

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
    small_files::Write(ProfilesPath(), root.dump(2) + "\n", [](bool written, long long ms) {
        SessionLine(written ? "the profiles written, on a thread of their own, in " + std::to_string(ms) + " ms" : "the profiles were not written");
    });
}

// The file's text, or the one still to be written, into `text`, sized as it is.
bool ReadInto(std::string &text, const std::optional<std::string> &coming, const std::filesystem::path &path) {
    if (coming) {
        text = *coming;
        return true;
    }
    return FilesRead(path, text.data(), text.size()) == text.size();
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
    g_profiles.clear();
    g_unread = false;
    std::error_code      error;
    const auto           path = ProfilesPath();
    const std::optional<std::string> coming = small_files::Coming(path); // (written last and not on the disk yet: read as if it were)
    const bool           there = coming || std::filesystem::exists(path, error) || error; // (not known: as one there, unread)
    const std::uintmax_t size = coming ? coming->size() : there ? std::filesystem::file_size(path, error) : 0;
    if (!SwitchOn(TestSwitch::kLobbyProfilesUnread) && there) {
        std::string          text(static_cast<std::size_t>(!error && size <= kFileMost ? size : 0), ' ');
        const nlohmann::json root = !error && size > 0 && size <= kFileMost && ReadInto(text, coming, path)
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
