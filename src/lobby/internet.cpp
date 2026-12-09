// internet.cpp: the door to a friend on another network, as a screen reads and sets it (internet.hpp). Jep, 2026-12-15.
#include "coop/lobby/internet.hpp"

#include <cstdint>
#include <filesystem>
#include <system_error>
#include <utility>

#include "coop/lobby/game_api.hpp"
#include "coop/lobby/join.hpp"

namespace coop::lobby {
namespace {

// LOCAL, lifetime: process. This copy's internet address and its friend's code, the text a screen gave and link has not read, and
// this copy's own settings once read.
struct Held {
    InternetNow                     now;
    std::optional<std::string>      typed;
    std::optional<InternetSettings> settings;
};
Held g_internet;

constexpr std::uintmax_t kFileMost = 1u << 16; // (settings_page.cpp's)

} // namespace

const InternetNow &Internet() {
    return g_internet.now;
}

std::string OwnCodeLine() {
    const InternetNow &now = g_internet.now;
    return !now.own_code.empty() ? "Your code for the host: " + now.own_code : now.asking ? "Finding your internet address..." : "";
}

std::string FriendLine() {
    const InternetNow &now = g_internet.now;
    switch (now.friend_stage) {
        case FriendStage::kNone:
            return "";
        case FriendStage::kConnecting:
            return now.friend_code + "  connecting... " + std::to_string(now.friend_seconds) + " s";
        case FriendStage::kAnswered:
            return now.friend_code + "  answered";
        case FriendStage::kJoined:
            return now.friend_code + "  joined";
    }
    return "";
}

bool NoAnswerDue() {
    const InternetNow &now = g_internet.now;
    const long         past = now.friend_seconds - kNoAnswerSeconds;
    return now.friend_stage == FriendStage::kConnecting && past >= 0 && past % kNoAnswerAgain < kNoAnswerShown;
}

bool AddressShown() {
    return KeptAddressShown();
}

void ShowAddress(bool shown) {
    KeepAddressShown(shown);
}

void TakeFriendCode(const std::string &typed) {
    g_internet.typed = typed;
}

std::string LastFriendCode() {
    return !g_internet.now.friend_code.empty() ? g_internet.now.friend_code : KeptFriendCode();
}

std::optional<std::string> FriendCodeTyped() {
    return std::exchange(g_internet.typed, std::nullopt);
}

void FriendCodeRead(const std::string &code) {
    ++g_internet.now.read;
    if (code.empty()) {
        g_internet.now.refused = "A code is 8 or 10 letters and digits.";
        return;
    }
    g_internet.now.refused.clear();
    g_internet.now.friend_code = code;
    FriendAt(FriendStage::kConnecting, 0);
    KeepFriendCode(code);
}

void OwnCodeKnown(bool asking, const std::string &code, const std::string &address, bool strict) {
    g_internet.now.asking = asking;
    g_internet.now.own_code = code;
    g_internet.now.address = address;
    g_internet.now.strict = strict;
}

void FriendAt(FriendStage stage, long seconds) {
    g_internet.now.friend_stage = stage;
    g_internet.now.friend_seconds = seconds;
}

void PortLines(const std::string &line, const std::string &can, int port) {
    g_internet.now.port_line = line;
    g_internet.now.port_can = can;
    g_internet.now.port = port;
}

void InternetEnd() {
    g_internet.now = InternetNow{};
    g_internet.typed.reset();
}

const InternetSettings &OwnInternetSettings() {
    if (g_internet.settings) {
        return *g_internet.settings;
    }
    InternetSettings    &settings = g_internet.settings.emplace();
    std::error_code      error;
    const auto           path = (PathsSaveRoot() / ".." / "coop_settings.json").lexically_normal();
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > kFileMost) {
        return settings;
    }
    std::string text(static_cast<std::size_t>(size), ' ');
    if (FilesRead(path, text.data(), text.size()) != text.size()) {
        return settings;
    }
    const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
    const auto           flag = [&](const char *key, bool &value) {
        if (const auto it = json.is_object() ? json.find(key) : json.end(); it != json.end() && it->is_boolean()) {
            value = it->get<bool>();
        }
    };
    flag("netplay_upnp", settings.upnp);
    flag("netplay_wan_lookup", settings.wan_lookup);
    return settings;
}

} // namespace coop::lobby
