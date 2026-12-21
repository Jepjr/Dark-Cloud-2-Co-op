// kept_file.cpp: see kept_file.hpp. Jep, 2026-12-23.
#include "coop/players/kept_file.hpp"

#include <chrono>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <thread>

#include "coop/core/log_line.hpp"
#include "coop/core/switches.hpp"
#include "coop/players/file_move.hpp"
#include "coop/players/game_api.hpp"

namespace coop::kept {
namespace {

enum class Why { kNotRead, kAnother };
// LOCAL, lifetime: process. The files a write must not go over: those whose last load left them out though they were there, and those of another
// save (this PC's own disk; never read by play).
std::map<std::filesystem::path, Why> g_not_read;

std::filesystem::path Key(const std::filesystem::path &path) {
    return path.lexically_normal();
}
std::string NameOf(const std::filesystem::path &path) {
    return path.filename().string();
}

Found TryRead(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience) {
    do {
        bytes.clear();
        std::error_code error;
        if (std::filesystem::status(path, error).type() == std::filesystem::file_type::not_found) {
            return Found::kNone;
        }
        const auto size = std::filesystem::file_size(path, error);
        if (error) {
            continue;
        }
        if (size > most) {
            return Found::kUnread;
        }
        bytes.resize(static_cast<std::size_t>(size));
        std::ifstream file(path, std::ios::binary);
        if (file && (bytes.empty() || file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())))) {
            return Found::kRead;
        }
    } while (patience.Nap());
    bytes.clear();
    return Found::kUnread;
}

std::filesystem::path MadeName(const std::filesystem::path &path) {
    std::filesystem::path made = path;
    made.replace_extension(".coop-new"); // (in place of ".coop-bags" or ".coop-towns"; one file of a save is written at a time)
    return made;
}

// To the first free name of the path's: "<path><ending>", then "<path><ending>.1", ...
std::optional<std::filesystem::path> ToFree(const std::filesystem::path &from, const std::filesystem::path &path, const std::string &ending, Patience &patience) {
    for (int number = 0;;) {
        std::filesystem::path aside = path;
        aside += number == 0 ? ending : ending + "." + std::to_string(number);
        const Moved moved = MoveToFree(from, aside);
        if (moved == Moved::kYes) {
            return aside;
        }
        if (moved == Moved::kTaken) {
            ++number;
        } else if (!patience.Nap()) {
            return std::nullopt;
        }
    }
}

// A file with those bytes beside the one that is there, which stays: whole and on the disk before it has its name.
std::optional<std::filesystem::path> Copy(const std::filesystem::path &path, const std::vector<unsigned char> &bytes, Patience &patience) {
    const std::filesystem::path made = MadeName(path);
    if (FilesWrite(made, bytes.data(), bytes.size(), true) != FilesResult::kWritten) {
        return std::nullopt;
    }
    std::optional<std::filesystem::path> copy = ToFree(made, path, ".other", patience);
    if (!copy) {
        std::error_code error;
        std::filesystem::remove(made, error); // (our own of a moment ago)
    }
    return copy;
}

// The bytes in the file's place, or the file gone. The new file is written once, beside it ("<save>.coop-new", by the game's own writer: whole and
// on the disk before it has its name), and only its move over the old one is tried again. That name is no longer than "<save>.coop-bags":
// the room a folder of saves is given (lobby seat_saves.cpp FileRoom) is counted from that one.
bool Put(const std::filesystem::path &path, const std::vector<unsigned char> &bytes, Patience &patience) {
    std::error_code       error;
    const std::filesystem::path made = MadeName(path);
    if (!bytes.empty() && FilesWrite(made, bytes.data(), bytes.size(), true) != FilesResult::kWritten) {
        return false;
    }
    do {
        if (!bytes.empty() ? MoveOver(made, path) : (std::filesystem::remove(path, error), !error)) {
            return true;
        }
    } while (patience.Nap());
    if (!bytes.empty()) {
        std::filesystem::remove(made, error); // (our own of a moment ago)
    }
    return false;
}

} // namespace

bool Patience::Nap() {
    if (naps_ == 0) {
        return false;
    }
    --naps_;
    std::this_thread::sleep_for(std::chrono::milliseconds(ms_));
    return true;
}

Found Read(const std::filesystem::path &path, std::uintmax_t most, std::vector<unsigned char> &bytes, Patience &patience) {
    g_not_read.erase(Key(path));
    const Found found = TryRead(path, most, bytes, patience);
    if (found == Found::kUnread) {
        NotRead(path);
    }
    return found;
}

void NotRead(const std::filesystem::path &path) {
    if (g_not_read.emplace(Key(path), Why::kNotRead).second) {
        coop::LogLine("players: %s is there and was not read whole (cut short, a newer build's, another save's, or in use): this game goes on without what is left out, and the file is put aside before the next save there\n",
                      NameOf(path).c_str());
    }
}

void Another(const std::filesystem::path &path) {
    g_not_read.emplace(Key(path), Why::kAnother);
}

bool Write(const std::filesystem::path &path, std::uintmax_t most, bool (*whole)(const std::vector<unsigned char> &bytes),
           const std::vector<unsigned char> &bytes, Patience &patience) {
    std::vector<unsigned char>           there;
    std::optional<std::filesystem::path> aside, copy;
    const auto                           marked = g_not_read.find(Key(path));
    if (!SwitchOn(TestSwitch::kUnreadWrittenOver)) { // (the twin: written over, as before)
        const Found found = TryRead(path, most, there, patience);
        const bool  another = marked != g_not_read.end() && marked->second == Why::kAnother && !(found == Found::kRead && !whole(there));
        const bool  unread = found == Found::kUnread || (found == Found::kRead && (marked != g_not_read.end() || !whole(there)));
        if (another && found != Found::kNone) { // (a good file: it stays in its place until the new one is there in one step, so a cut leaves one of the two)
            copy = found == Found::kRead ? Copy(path, there, patience) : std::nullopt;
        } else if (unread) {
            aside = ToFree(path, path, ".unread", patience);
        }
        if ((another || unread) && found != Found::kNone) {
            if (!aside && !copy) {
                coop::LogLine("players: %s %s and cannot be kept beside now (in use, or a full disk?): left as it is, nothing is written there; the next save tries again\n",
                              NameOf(path).c_str(), another ? "is another save's" : "was not read");
                return false;
            }
            coop::LogLine("players: %s %s: kept as %s\n", NameOf(path).c_str(), another ? "was another save's" : "was not read", NameOf(copy ? *copy : *aside).c_str());
        }
    }
    if (Put(path, bytes, patience)) {
        g_not_read.erase(Key(path));
        return true;
    }
    if (aside && MoveToFree(*aside, path) == Moved::kYes) { // (back under its own name: a load finds it there, and the next save puts it aside again)
        coop::LogLine("players: %s is back under its own name\n", NameOf(path).c_str());
        g_not_read.emplace(Key(path), Why::kNotRead);
    }
    if (copy) { // (what it is of is in its place still, and marked: the next save makes the copy again)
        std::error_code error;
        std::filesystem::remove(*copy, error); // (our own of a moment ago)
    }
    coop::LogLine("players: %s cannot be %s now (in use, or a full disk?): what is there is not this save's; the next save tries again\n", NameOf(path).c_str(),
                  bytes.empty() ? "removed" : "written");
    return false;
}

} // namespace coop::kept
