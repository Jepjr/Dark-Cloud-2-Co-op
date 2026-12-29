// join.cpp: the joiner's ask (join.hpp). Jep, 2026-12-09.
#include "coop/lobby/join.hpp"
#include "coop/lobby/lobby.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <random>
#include <string>
#include <system_error>

#include "coop/lobby/game_api.hpp"
#include "coop/lobby/internet.hpp"
#include "coop/lobby/lobby.hpp"
#include "coop/lobby/steam.hpp"
#include "coop/lobby/small_files.hpp"

namespace coop::lobby {
namespace {

enum KeptRow { kAddressRow, kCodeRow, kFriendRow, kShownRow, kWhoRow, kKeptRows }; // (the kept file's: kKeys)
// LOCAL, lifetime: process. This copy's ask, the text last typed on each Join row, the text kept in the save folder as last
// written (a write only when it changes), and this PC's network (link's word: JoinHere).
struct Joining {
    JoinNow     now;
    std::string last[2];
    std::string written[kKeptRows];
    std::optional<bool> shown; // the host's address shown, once read
    std::uint64_t who = 0; // KeptWho, once read or made
    std::string here; // "a.b.c." (empty: not said, or no network)
};
Joining g_join;

// CONST. The kept file's key of each Join row, of the friend's code and of the host's address shown ("yes", "no"), and its size past which it is not ours.
constexpr const char *kKeys[kKeptRows] = {"address", "code", "friend", "show_address", "player"};
constexpr std::uintmax_t kFileMost = 1u << 12;
constexpr std::size_t    kTypedMost = 64; // (an address with its port or a code is far shorter: longer is not ours)

int Row(session::JoinBy by) {
    return by == session::JoinBy::kCode ? kCodeRow : kAddressRow;
}

std::filesystem::path KeptPath() {
    return (PathsSaveRoot() / ".." / "coop_join.json").lexically_normal();
}

// The kept file's whole text, or the one still to be written ("" when none, not ours, or unread).
std::string KeptText() {
    const auto path = KeptPath();
    if (std::optional<std::string> coming = small_files::Coming(path)) {
        return *coming;
    }
    std::error_code      error;
    const std::uintmax_t size = std::filesystem::exists(path, error) ? std::filesystem::file_size(path, error) : 0;
    if (error || size == 0 || size > kFileMost) {
        return "";
    }
    std::string text(static_cast<std::size_t>(size), ' ');
    return FilesRead(path, text.data(), text.size()) == text.size() ? text : std::string();
}

// The kept text for a row, read now ("" when none). An address or code is ASCII (the name entry's
// digits, letters, dot, colon and hyphen); anything else is not a value we wrote.
std::string KeptRead(int row) {
    const nlohmann::json root = nlohmann::json::parse(KeptText(), nullptr, false);
    const auto           value = root.is_object() ? root.find(kKeys[row]) : root.end();
    if (value == root.end() || !value->is_string()) {
        return "";
    }
    std::string kept = value->get<std::string>();
    for (const char c : kept) {
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) >= 0x7F) {
            return "";
        }
    }
    return kept.size() <= kTypedMost ? kept : std::string();
}

// The text link read as an address or code, kept for the next run in `rows` (every row written: the others as kept).
void KeptWrite(std::initializer_list<int> rows, const std::string &typed) {
    bool kept = true;
    for (const int row : rows) {
        kept = kept && g_join.written[row] == typed;
    }
    if (kept) {
        return;
    }
    for (const int row : rows) {
        g_join.written[row] = typed;
    }
    nlohmann::json root = nlohmann::json::object();
    for (int r = 0; r < static_cast<int>(std::size(kKeys)); ++r) {
        const std::string value = std::find(rows.begin(), rows.end(), r) != rows.end() ? typed : KeptRead(r);
        if (!value.empty()) {
            root[kKeys[r]] = value;
        }
    }
    small_files::Write(KeptPath(), root.dump(2) + "\n", [key = kKeys[*rows.begin()]](bool written, long long) {
        SessionLine(written ? std::string("join: the last ") + key + " kept" : "coop_join.json was not written");
    });
}

} // namespace

void AskJoin(session::JoinBy by, const std::string &typed, bool keep) {
    JoinNow &now = g_join.now;
    now = JoinNow{};
    now.by = by;
    now.typed = typed;
    now.keep = keep;
    if (keep) {
        g_join.last[Row(by)] = typed;
    }
    now.game = typed;
    now.stage = JoinStage::kAsking;
    now.words = "Joining " + typed + ".";
}

void JoinSteam(const std::string &name) {
    JoinNow &now = g_join.now;
    now = JoinNow{};
    now.by = session::JoinBy::kCode;
    now.keep = false;
    now.steam = true;
    now.game = name + "'s game";
    now.stage = JoinStage::kFinding;
    now.words = "Joining " + now.game + "...";
}

void JoinSteamCode(const std::string &code) {
    if (g_join.now.stage == JoinStage::kFinding) {
        g_join.now.typed = code;
        g_join.now.stage = JoinStage::kAsking;
    }
}

void JoinSteamRefused(const std::string &words) {
    g_join.now.stage = JoinStage::kRefused;
    g_join.now.words = words;
    SessionLine("join: refused through Steam");
}

void EndJoin() {
    g_join.now = JoinNow{};
}

const JoinNow &Join() {
    return g_join.now;
}

std::string LastTyped(session::JoinBy by) {
    const int row = Row(by);
    if (!g_join.last[row].empty()) {
        return g_join.last[row];
    }
    if (std::string kept = KeptRead(row); !kept.empty()) {
        return kept;
    }
    return by == session::JoinBy::kAddress ? g_join.here : std::string();
}

std::string KeptFriendCode() {
    return KeptRead(kFriendRow);
}

void KeepFriendCode(const std::string &code) {
    g_join.last[kCodeRow] = code;
    KeptWrite({kFriendRow, kCodeRow}, code);
}

bool KeptAddressShown() {
    if (!g_join.shown) { // (asked every frame the panel draws: the file is read once)
        g_join.shown = KeptRead(kShownRow) == "yes";
    }
    return *g_join.shown;
}

void KeepAddressShown(bool shown) {
    g_join.shown = shown;
    KeptWrite({kShownRow}, shown ? "yes" : "no");
}

std::uint64_t KeptWho() {
    if (g_join.who == 0) {
        const std::string kept = KeptRead(kWhoRow);
        g_join.who = kept.size() == 16 ? std::strtoull(kept.c_str(), nullptr, 16) : 0;
    }
    if (g_join.who == 0) {
        std::random_device random;
        g_join.who = static_cast<std::uint64_t>(random()) << 32 | random();
        g_join.who = g_join.who != 0 ? g_join.who : 1;
        char text[17];
        std::snprintf(text, sizeof text, "%016llx", static_cast<unsigned long long>(g_join.who));
        KeptWrite({kWhoRow}, text);
    }
    return g_join.who;
}

void JoinHere(const std::string &address) {
    const std::size_t colon = address.find(':');
    const std::string ip = address.substr(0, colon);
    const std::size_t dot = ip.rfind('.');
    g_join.here = dot == std::string::npos || ip.rfind("127.", 0) == 0 ? std::string() : ip.substr(0, dot + 1);
}

std::optional<JoinAsk> JoinAsking() {
    JoinNow &now = g_join.now;
    if (now.stage != JoinStage::kAsking) {
        return std::nullopt;
    }
    if (!now.answered) {
        ++now.frames;
    }
    if (now.steam) {
        if (now.frames > kSteamDirectFrames) {
            now.stage = JoinStage::kNoAnswer;
            now.words = "No direct link to the host in 15 s.\nTry Code, or IP address with the\nhost's port forwarded.";
            return std::nullopt;
        }
    } else if (now.by == session::JoinBy::kCode) {
        if (now.frames == kCodeNoteFrames) {
            now.words = SteamOffered() ? "No answer yet. If this keeps up, use Steam." : "No answer yet."; // (over this copy's code for the host; a strict NAT is the log's: transport socket.cpp)
        }
    } else if (now.frames > kNoAnswerFrames) {
        now.stage = JoinStage::kNoAnswer;
        now.words = "No answer from " + now.typed + ".";
        return std::nullopt;
    }
    return JoinAsk{now.by, now.typed};
}

void JoinHostThere() {
    JoinNow &now = g_join.now;
    if (now.stage != JoinStage::kAsking) {
        return;
    }
    now.frames = 0;
    now.words = "Joining " + now.typed + "."; // (over a code's "No answer yet.")
}

void JoinUnread() {
    // What one looks like (DC1 netplay_title.cpp: "A code is 8 or 10 characters, 0-9 and letters but B, I, L, O, S, Z";
    // "four numbers with dots, like 192.168.1.23"), in the message window's short lines
    JoinNow &now = g_join.now;
    now.stage = JoinStage::kUnread;
    now.words = now.by == session::JoinBy::kCode ? "That is not a code.\nA code is 8 or 10 characters: 0-9 and\nletters but B, I, L, O, S and Z."
                                                 : "That is not an address.\nAn address is four numbers with dots,\nlike 192.168.1.23.";
}

void JoinNoPort() {
    g_join.now.stage = JoinStage::kNoPort;
    g_join.now.words = "No network port opens on this PC.\nClose other copies of the game or\nrestart this PC, then join again.";
}

void JoinAsked(const std::string &host, long asks, bool answered) {
    g_join.now.host = host;
    g_join.now.answered = answered;
    g_join.now.asks = asks;
    if (!g_join.now.keep) {
        return;
    }
    KeptWrite({Row(g_join.now.by)}, g_join.now.typed); // (read as an address or a code: kept for the next run)
}

void JoinWaits() {
    if (g_join.now.stage == JoinStage::kSame) {
        g_join.now.words = "The host is busy.\nYou get a seat as soon as it is free.";
    }
}

void JoinOver(const std::string &words) {
    JoinNow &now = g_join.now;
    if (now.stage != JoinStage::kSame) {
        return; // (out of the lobby already: its own Circle)
    }
    now.stage = JoinStage::kOver;
    now.words = words;
}

void JoinAnswered(JoinStage stage, const std::string &words) {
    JoinNow &now = g_join.now;
    if (now.stage != JoinStage::kAsking) {
        return;
    }
    now.stage = stage;
    now.words = words;
}

void JoinNoSeat(const std::string &words) {
    JoinNow &now = g_join.now;
    if (now.stage != JoinStage::kSame) {
        return;
    }
    now.stage = JoinStage::kNoSeat;
    now.words = words;
}

void JoinGivenUp(const std::string &words) {
    g_join.now.stage = JoinStage::kGivenUp;
    g_join.now.words = words;
    SessionLine("join given up: " + words);
}

} // namespace coop::lobby
